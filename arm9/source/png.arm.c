// Fast path for 8 bit non interlaced PNG, the case of almost every cover.
// Reads and inflates in pieces: uses about 50 KB plus two image rows.
#include "png.h"
#include "miniz.h"
#include <stdlib.h>
#include <string.h>

#define INPUT_SIZE 4096

static u32 be32(const u8 *p) { return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static void unfilter(int type, u8 *l, const u8 *above, int n, int bpp)
{
    int i;
    switch (type) {
        case 1: for (i = bpp; i < n; i++) l[i] += l[i - bpp]; break;
        case 2: for (i = 0; i < n; i++) l[i] += above[i]; break;
        case 3:
            for (i = 0; i < bpp; i++) l[i] += above[i] >> 1;
            for (; i < n; i++) l[i] += (l[i - bpp] + above[i]) >> 1;
            break;
        case 4:
            for (i = 0; i < bpp; i++) l[i] += above[i];
            for (; i < n; i++) {
                int a = l[i - bpp], b = above[i], c = above[i - bpp];
                int pa = b - c, pb = a - c, pc = pa + pb;
                if (pa < 0) pa = -pa;
                if (pb < 0) pb = -pb;
                if (pc < 0) pc = -pc;
                l[i] += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
            }
            break;
    }
}

static inline u8 over_white(int c, int f) { return (c * f + 255 * (255 - f) + 127) / 255; }

PngResult png_read(FILE *f, bool (*start)(int, int), void (*row)(int, const u8 *))
{
    u8 header[33];
    if (fread(header, 1, 33, f) != 33 || memcmp(header, "\x89PNG\r\n\x1a\n", 8)) return PNG_BAD;
    int width = be32(header + 16), alt = be32(header + 20), type = header[25];
    static const u8 channels_of[7] = {1, 0, 3, 1, 2, 0, 4};
    if (header[24] != 8 || header[28] || type > 6 || !channels_of[type]) return PNG_UNSUPPORTED;
    if (width < 1 || alt < 1 || !start(width, alt)) return PNG_BAD;
    int bpp = channels_of[type], n = width * bpp;

    u8 *entry = malloc(INPUT_SIZE), *dict = malloc(TINFL_LZ_DICT_SIZE), *rgb = malloc(width * 3);
    u8 *current = malloc(n + 1), *above = calloc(1, n + 1), (*pal)[4] = malloc(256 * 4);
    tinfl_decompressor *inf = malloc(sizeof *inf);
    PngResult result = PNG_BAD;
    if (!entry || !dict || !rgb || !current || !above || !pal || !inf) goto end;
    memset(pal, 255, 256 * 4);
    tinfl_init(inf);

    u32 dict_pos = 0, in_chunk = 0;
    int full = 0, y = 0;
    size_t shown = 0;
    const u8 *p = entry;
    bool finished = false;
    while (y < alt) {
        if (!shown && !finished) {
            while (!in_chunk) {           // advance to the next IDAT
                u8 c[8];
                if (fread(c, 1, 8, f) != 8) { finished = true; break; }
                u32 size = be32(c);
                if (!memcmp(c + 4, "IDAT", 4)) { in_chunk = size; if (!size) fseek(f, 4, SEEK_CUR); continue; }
                if (!memcmp(c + 4, "IEND", 4) || size > 0x7FFFFFF) { finished = true; break; }
                u32 used = 0;
                if (!memcmp(c + 4, "PLTE", 4) && size <= 768) {
                    for (; used + 3 <= size; used += 3) fread(pal[used / 3], 1, 3, f);
                } else if (!memcmp(c + 4, "tRNS", 4) && type == 3 && size <= 256) {
                    for (; used < size; used++) pal[used][3] = fgetc(f);
                }
                fseek(f, size - used + 4, SEEK_CUR);
            }
            if (in_chunk) {
                shown = fread(entry, 1, in_chunk < INPUT_SIZE ? in_chunk : INPUT_SIZE, f);
                if (!shown) finished = true;
                in_chunk -= shown;
                if (!in_chunk) fseek(f, 4, SEEK_CUR); // CRC
                p = entry;
            }
        }
        size_t entered = shown, emitted = TINFL_LZ_DICT_SIZE - dict_pos;
        tinfl_status st = tinfl_decompress(inf, p, &entered, dict, dict + dict_pos, &emitted,
                                           TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_HAS_MORE_INPUT);
        p += entered; shown -= entered;
        const u8 *s = dict + dict_pos;
        dict_pos = (dict_pos + emitted) & (TINFL_LZ_DICT_SIZE - 1);
        size_t left_to_read = emitted;
        while (left_to_read && y < alt) {
            size_t k = n + 1 - full;
            if (k > left_to_read) k = left_to_read;
            memcpy(current + full, s, k);
            full += k; s += k; left_to_read -= k;
            if (full <= n) break;
            full = 0;
            unfilter(current[0], current + 1, above + 1, n, bpp);
            const u8 *o = current + 1;
            u8 *d = rgb;
            if (type == 2) d = (u8 *)o;
            else for (int x = 0; x < width; x++, o += bpp, d += 3) {
                const u8 *c = type == 3 ? pal[*o] : o;
                int alpha = type == 3 ? c[3] : type == 4 ? o[1] : type == 6 ? o[3] : 255;
                bool gray = !(type & 2);
                d[0] = c[0]; d[1] = gray ? c[0] : c[1]; d[2] = gray ? c[0] : c[2];
                if (alpha != 255) for (int i = 0; i < 3; i++) d[i] = over_white(d[i], alpha);
            }
            row(y++, type == 2 ? current + 1 : rgb);
            u8 *t = current; current = above; above = t;
        }
        if (st < 0 || (st == TINFL_STATUS_DONE && y < alt) || (finished && !shown && !emitted)) break;
    }
    if (y == alt) result = PNG_DONE;
end:
    free(entry); free(dict); free(rgb); free(current); free(above); free(pal); free(inf);
    return result;
}
