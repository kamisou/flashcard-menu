// Finds, decodes and scales the covers. The results are packed in one file,
// /_menu/cache/covers.bin, and the last ones used are also kept in memory.
#include "menu.h"
#include <dirent.h>
#include <fat.h>
#include <fcntl.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "pngle.h"
#include "png.h"

static void jpeg_row(int y, int l, int a, const u8 *rgb);
#define STBI_ROW(y, l, a, rgb) jpeg_row(y, l, a, rgb)
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_NO_SIMD
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_THREAD_LOCALS
#define STBI_MAX_DIMENSIONS 3000
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_image.h"
#pragma GCC diagnostic pop

// The pack is a table of 32 KB followed by one 32 KB record per cover, so
// cover number n starts at n * 32 KB. Entry 0 of the table holds the magic.
#define PACK_FILE DIR_CACHE "/covers.bin"
#define MAGIC 0x33504143 // "CAP3"
#define RECORD (128 * 128 * 2)
#define ENTRIES (RECORD / 32)
#define RECENT 24        // covers kept in memory (32 KB each)
typedef struct { u32 key, size, cluster, date; u16 width, alt; u8 hue, sat, unused[10]; } Entry;
typedef struct { char *name; u32 exact, loose, key, size, cluster; } CoverFile;
typedef struct { u32 key, used; CoverInfo info; u16 *px; } Recent;

static Entry table[ENTRIES] ALIGN(32);
static int pack = -1;
static bool pack_writable;
static Recent recent[RECENT];
static u32 use_count;

static CoverFile *cover_files;
static int n_files, cap_files;

static u32 hash_lower(const char *s, int n)
{
    u32 h = 2166136261u;
    for (int i = 0; i < n; i++) {
        u8 c = s[i];
        if (c >= 'A' && c <= 'Z') c += 32;
        h = (h ^ c) * 16777619u;
    }
    return h;
}

// Ignores "(USA)", "[!]", spaces and punctuation. Returns 0 if nothing is left.
static u32 hash_loose(const char *s, int n)
{
    u32 h = 2166136261u;
    int used_count = 0, inside = 0;
    for (int i = 0; i < n; i++) {
        u8 c = s[i];
        if (c == '(' || c == '[') { inside++; continue; }
        if (c == ')' || c == ']') { if (inside) inside--; continue; }
        if (inside) continue;
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c < 0x80 && !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) continue;
        h = (h ^ c) * 16777619u;
        used_count++;
    }
    return used_count ? h : 0;
}

static int strip_extension(const char *n)
{
    const char *p = strrchr(n, '.');
    return p ? p - n : (int)strlen(n);
}

static bool write_at(u32 offset, const void *data, u32 bytes)
{
    return lseek(pack, offset, SEEK_SET) == (off_t)offset && write(pack, data, bytes) == (ssize_t)bytes;
}

static void pack_open(void)
{
    if (pack >= 0) close(pack);
    pack_writable = true;
    pack = open(PACK_FILE, O_RDWR | O_CREAT, 0666);
    memset(table, 0, sizeof table);
    if (pack < 0) return;
    if (read(pack, table, sizeof table) == sizeof table && table[0].key == MAGIC) return;
    memset(table, 0, sizeof table);
    table[0].key = MAGIC;
    if (!write_at(0, table, sizeof table) || fsync(pack)) { close(pack); pack = -1; }
}

// Read only from here on: allows the lookup cache, which makes seeking cheap.
static void pack_seal(void)
{
    if (pack < 0) return;
    close(pack);
    pack_writable = false;
    pack = open(PACK_FILE, O_RDONLY);
    if (pack >= 0) fatInitLookupCache(pack, 8192); // optional, failure only costs speed
}

void covers_index(void)
{
    for (int i = 0; i < n_files; i++) free(cover_files[i].name);
    n_files = 0;
    for (int i = 0; i < RECENT; i++) recent[i].key = 0;
    mkdir(DIR_COVERS, 0777);
    pack_open();
    DIR *d = opendir(DIR_COVERS);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        const char *x = strrchr(e->d_name, '.');
        if (e->d_type == DT_DIR || e->d_name[0] == '.' || !x) continue;
        if (strcasecmp(x, ".png") && strcasecmp(x, ".jpg") && strcasecmp(x, ".jpeg") && strcasecmp(x, ".bmp")) continue;
        if (n_files == cap_files) {
            CoverFile *down = realloc(cover_files, (cap_files + 64) * sizeof *cover_files);
            if (!down) break;
            cover_files = down;
            cap_files += 64;
        }
        int n = strip_extension(e->d_name);
        // readdir already knows size and first cluster: no stat() needed later
        CoverFile a = {strdup(e->d_name), hash_lower(e->d_name, n), hash_loose(e->d_name, n),
                       hash_string(e->d_name), ((struct libnds_dirent *)e)->file_size, e->d_ino};
        if (!a.name) break;
        if (!a.key) a.key = 1; // 0 marks a free slot
        cover_files[n_files++] = a;
    }
    closedir(d);
}

static const CoverFile *find_cover(const Game *j)
{
    const char *b = strrchr(j->path, '/');
    b = b ? b + 1 : j->path;
    int n = strip_extension(b);
    u32 name = hash_lower(b, n), ext_name = hash_lower(b, strlen(b));
    u32 code = j->code[0] ? hash_lower(j->code, 4) : 0;
    u32 slack = hash_loose(b, n), title;
    char t[64];
    int k = 0;
    for (; j->title[k] && k < 63; k++) t[k] = j->title[k] < 0x80 ? j->title[k] : ' ';
    title = hash_loose(t, k);
    const CoverFile *best = NULL;
    int score = 0;
    for (int i = 0; i < n_files; i++) {
        int v = cover_files[i].exact == name || cover_files[i].exact == ext_name ? 4
              : code && cover_files[i].exact == code ? 3
              : slack && cover_files[i].loose == slack ? 2
              : title && cover_files[i].loose == title ? 1 : 0;
        if (v > score) { score = v; best = &cover_files[i]; }
    }
    return best;
}

// Dominant color: hue histogram weighted by vividness.
static void find_color(const u16 *px, int l, int a, CoverInfo *info)
{
    u32 weight[24] = {0}, sums[24] = {0}, total = 0;
    int n = 0;
    for (int y = 0; y < a; y += 3)
        for (int x = 0; x < l; x += 3) {
            u16 c = px[y * 128 + x];
            if (!(c & BIT(15))) continue;
            int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
            int mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
            int mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
            int d = mx - mn, h;
            n++;
            if (d < 5) continue;
            if (mx == r) h = (g - b) * 43 / d;
            else if (mx == g) h = 85 + (b - r) * 43 / d;
            else h = 171 + (r - g) * 43 / d;
            h &= 255;
            int f = h * 24 / 256;
            weight[f] += d; sums[f] += d * h; total += d;
        }
    int m = 0;
    for (int i = 1; i < 24; i++) if (weight[i] > weight[m]) m = i;
    if (!n || total < (u32)n * 2) { info->hue = 150; info->sat = 50; return; }
    info->hue = sums[m] / weight[m];
    info->sat = 170;
}

static void round_corners(u16 *px, int l, int a)
{
    static const u8 rect[] = {4, 2, 1, 1};
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < rect[y]; x++) {
            px[y * 128 + x] = 0;
            px[y * 128 + l - 1 - x] = 0;
            px[(a - 1 - y) * 128 + x] = 0;
            px[(a - 1 - y) * 128 + l - 1 - x] = 0;
        }
}

// Area average downscaling, fed row by row: the whole image never
// needs to fit in memory.
typedef struct { u32 r, g, b, n; } Sum;
static Sum *grid;
static int grid_w, grid_h;    // grid: at most the final size
static u16 *column;          // grid column for each x of the image
static int img_l, img_a;

static bool grid_init(int l, int a)
{
    if (grid) return l == img_l && a == img_a;
    if (l < 1 || a < 1 || l > 3000 || a > 3000) return false;
    img_l = l; img_a = a;
    grid_w = l < COVER_W ? l : COVER_W;
    grid_h = a < COVER_H ? a : COVER_H;
    grid = calloc(grid_w * grid_h, sizeof *grid);
    column = malloc(l * sizeof *column);
    if (!grid || !column) return false;
    for (int x = 0; x < l; x++) column[x] = x * grid_w / l;
    return true;
}

static void grid_free(void)
{
    free(grid); free(column);
    grid = NULL; column = NULL;
}

static inline void accumulate(Sum *s, int r, int g, int b) { s->r += r; s->g += g; s->b += b; s->n++; }

ARM_CODE static void rgb_row(int y, const u8 *p)
{
    Sum *g = grid + (y * grid_h / img_a) * grid_w;
    for (int x = 0; x < img_l; x++, p += 3) accumulate(g + column[x], p[0], p[1], p[2]);
}

static void jpeg_row(int y, int l, int a, const u8 *rgb)
{
    if (grid_init(l, a)) rgb_row(y, rgb);
}

static void png_begin(pngle_t *p, u32 l, u32 a)
{
    if (l <= 3000 && a <= 3000) grid_init(l, a);
}

static void png_pixel(pngle_t *p, u32 x, u32 y, u32 w, u32 h, const u8 c[4])
{
    if (!grid || !column || x >= (u32)img_l || y >= (u32)img_a) return;
    int f = c[3], v = 255 - f; // transparency over white
    Sum *s = grid + (y * grid_h / img_a) * grid_w + column[x];
    if (f == 255) accumulate(s, c[0], c[1], c[2]);
    else accumulate(s, (c[0] * f + 255 * v) >> 8, (c[1] * f + 255 * v) >> 8, (c[2] * f + 255 * v) >> 8);
}

static bool png_ready;
static void png_end(pngle_t *p) { png_ready = true; }

static bool read_png(FILE *f)
{
    enum { CHUNK = 4096 };
    pngle_t *p = pngle_new();
    u8 *buf = malloc(CHUNK);
    size_t remainder = 0, n;
    png_ready = false;
    if (p && buf) {
        pngle_set_init_callback(p, png_begin);
        pngle_set_draw_callback(p, png_pixel);
        pngle_set_done_callback(p, png_end);
        while (!png_ready && (n = fread(buf + remainder, 1, CHUNK - remainder, f)) > 0) {
            int used_count = pngle_feed(p, buf, remainder + n);
            if (used_count < 0 || !grid || !column) { if (used_count < 0 || remainder + n > 64) break; }
            remainder = remainder + n - used_count;
            memmove(buf, buf + used_count, remainder);
            if (remainder == CHUNK) break;
        }
    }
    free(buf);
    if (p) pngle_destroy(p);
    return png_ready && grid && column;
}

static bool decode(const char *file_path, u16 *px, CoverInfo *info)
{
    FILE *f = fopen(file_path, "rb");
    if (!f) return false;
    u8 mark[4] = {0};
    fread(mark, 1, 4, f);
    rewind(f);
    bool ok = false;
    if (mark[0] == 0x89 && mark[1] == 'P') {
        PngResult r = png_read(f, grid_init, rgb_row);
        ok = r == PNG_DONE;
        if (r == PNG_UNSUPPORTED) { rewind(f); ok = read_png(f); }
    }
    else {
        int l, a, c;
        u8 *img = stbi_load_from_file(f, &l, &a, &c, 3);
        if (img) {
            if (mark[0] == 'B' && grid_init(l, a)) // the JPEG already arrived through jpeg_row
                for (int y = 0; y < a; y++) rgb_row(y, img + y * l * 3);
            stbi_image_free(img);
            ok = grid && column;
        }
    }
    fclose(f);
    if (!ok) { grid_free(); return false; }

    int dl = COVER_W, da = img_a * COVER_W / img_l;
    if (da > COVER_H) { da = COVER_H; dl = img_l * COVER_H / img_a; }
    if (dl < 16) dl = 16;
    if (da < 16) da = 16;
    static const u8 pattern[16] = {0, 4, 1, 5, 6, 2, 7, 3, 1, 5, 0, 4, 7, 3, 6, 2};
    memset(px, 0, 128 * 128 * 2);
    for (int y = 0; y < da; y++)
        for (int x = 0; x < dl; x++) {
            const Sum *s = &grid[(y * grid_h / da) * grid_w + x * grid_w / dl];
            if (!s->n) { px[y * 128 + x] = 0xFFFF; continue; }
            int t = pattern[(y & 3) * 4 + (x & 3)];
            u32 r = s->r / s->n + t, g = s->g / s->n + t, b = s->b / s->n + t;
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;
            px[y * 128 + x] = RGB15(r >> 3, g >> 3, b >> 3) | BIT(15);
        }
    grid_free();
    info->width = dl;
    info->alt = da;
    find_color(px, dl, da, info);
    round_corners(px, dl, da);
    return true;
}

static void placeholder(const Game *j, u16 *px, CoverInfo *info, const char *notice)
{
    info->width = COVER_W;
    info->alt = COVER_H;
    memset(px, 0, 128 * 128 * 2);
    Surface mini = {px, 128, 128, 128};
    icon(&mini, 0, 0, 1, j);
    find_color(px, 32, 32, info);
    memset(px, 0, 128 * 128 * 2);
    fill_rect(&mini, 0, 0, COVER_W, COVER_H, hsv(info->hue, info->sat / 3, 245));
    fill_rect(&mini, 0, 80, COVER_W, COVER_H - 80, hsv(info->hue, info->sat, 190));
    icon(&mini, 32, 9, 2, j);
    u16 white = 0xFFFF, cut[64];
    truncate_text(&font_small, j->title, 116, cut, 64);
    int y = notice ? 82 : 89;
    draw_text(&mini, &font_small, (128 - text_width(&font_small, cut)) / 2, y, cut, 0, white);
    if (notice) draw_text8(&mini, &font_small, (128 - text_width8(&font_small, notice)) / 2, 96, notice, white);
    round_corners(px, COVER_W, COVER_H);
}

static void cover_path(const CoverFile *c, char *path, int size)
{
    snprintf(path, size, DIR_COVERS "/%s", c->name);
}

static u32 cover_date(const CoverFile *c)
{
    char path[300];
    struct stat st = {0};
    cover_path(c, path, sizeof path);
    stat(path, &st); // walks the folder: far too slow to do while browsing
    return st.st_mtime;
}

static int find_entry(u32 key)
{
    for (int i = 1; i <= MAX_GAMES; i++)
        if (table[i].key == key) return i;
    return 0;
}

static bool up_to_date(int n, const CoverFile *c)
{
    return n && table[n].size == c->size && table[n].cluster == c->cluster;
}

static bool pack_read(const CoverFile *c, u16 *px, CoverInfo *info)
{
    int n = find_entry(c->key);
    if (pack < 0 || !up_to_date(n, c)) return false;
    off_t at = (off_t)n * RECORD;
    if (lseek(pack, at, SEEK_SET) != at || read(pack, px, RECORD) != RECORD) return false;
    info->width = table[n].width;
    info->alt = table[n].alt;
    info->hue = table[n].hue;
    info->sat = table[n].sat;
    return true;
}

// Decodes the cover and stores it in the pack.
static bool convert(const CoverFile *c, u16 *px, CoverInfo *info)
{
    char path[300];
    cover_path(c, path, sizeof path);
    if (!decode(path, px, info)) return false;
    if (pack < 0 || !pack_writable) return true;
    int n = find_entry(c->key);
    if (!n) n = find_entry(0);
    if (!n || !write_at((u32)n * RECORD, px, RECORD)) return true;
    table[n] = (Entry){c->key, c->size, c->cluster, cover_date(c), info->width, info->alt, info->hue, info->sat, {0}};
    write_at(n * sizeof *table, &table[n], sizeof *table);
    fsync(pack);
    return true;
}

static void remember(u32 key, const u16 *px, const CoverInfo *info)
{
    Recent *r = &recent[0];
    for (int i = 1; i < RECENT && r->key; i++)
        if (!recent[i].key || recent[i].used < r->used) r = &recent[i];
    if (!r->px) r->px = memalign(32, RECORD);
    if (!r->px) return;
    memcpy(r->px, px, RECORD);
    r->key = key;
    r->used = ++use_count;
    r->info = *info;
}

bool cover_load(const Game *j, u16 *px, CoverInfo *info, bool may_read)
{
    const CoverFile *c = find_cover(j);
    if (!c) {
        info->state = COVER_MISSING;
        placeholder(j, px, info, NULL);
        return true;
    }
    for (int i = 0; i < RECENT; i++)
        if (recent[i].key == c->key) {
            memcpy(px, recent[i].px, RECORD);
            *info = recent[i].info;
            recent[i].used = ++use_count;
            return true;
        }
    if (!may_read) return false;
    if (pack_read(c, px, info) || convert(c, px, info)) {
        info->state = COVER_OK;
        remember(c->key, px, info);
    } else {
        info->state = COVER_BAD;
        placeholder(j, px, info, S_COVER_BAD);
    }
    return true;
}

// Converts at once the covers that are not in the pack yet.
void covers_prepare(bool (*progress)(int done, int total), bool verify)
{
    // free the slots of covers that were removed from the card
    for (int n = 1; n <= MAX_GAMES; n++) {
        bool found = !table[n].key;
        for (int i = 0; i < n_files && !found; i++) found = cover_files[i].key == table[n].key;
        if (!found) {
            table[n].key = 0;
            if (pack >= 0) write_at(n * sizeof *table, &table[n], sizeof *table);
        }
    }
    int *missing = malloc(MAX_GAMES * sizeof *missing), nf = 0;
    u16 *px = memalign(32, RECORD);
    bool stopped = !missing || !px;
    for (int i = 0; !stopped && i < n_games; i++) {
        const CoverFile *c = find_cover(games[i]);
        if (!c) continue;
        int n = find_entry(c->key);
        if (up_to_date(n, c)) {
            if (!verify) continue;
            if (!progress(i, n_games)) { stopped = true; break; }
            if (table[n].date == cover_date(c)) continue;
            table[n].size = 0; // replaced in place: convert again
        }
        missing[nf++] = i;
    }
    CoverInfo info;
    for (int i = 0; !stopped && i < nf; i++) {
        if (!progress(i, nf)) { stopped = true; break; }
        const CoverFile *c = find_cover(games[missing[i]]);
        if (!up_to_date(find_entry(c->key), c)) convert(c, px, &info); // games may share a cover
    }
    free(missing); free(px);
    if (!stopped) pack_seal(); // otherwise stays writable, to convert while browsing
}
