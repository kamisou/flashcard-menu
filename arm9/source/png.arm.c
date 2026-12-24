// Caminho rapido para PNG de 8 bits sem entrelacamento, o caso de quase toda capa.
// Le e descomprime aos poucos: usa cerca de 50 KB mais duas linhas da imagem.
#include "png.h"
#include "miniz.h"
#include <stdlib.h>
#include <string.h>

#define ENTRADA 4096

static u32 be32(const u8 *p) { return p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static void desfazer_filtro(int tipo, u8 *l, const u8 *cima, int n, int bpp)
{
    int i;
    switch (tipo) {
        case 1: for (i = bpp; i < n; i++) l[i] += l[i - bpp]; break;
        case 2: for (i = 0; i < n; i++) l[i] += cima[i]; break;
        case 3:
            for (i = 0; i < bpp; i++) l[i] += cima[i] >> 1;
            for (; i < n; i++) l[i] += (l[i - bpp] + cima[i]) >> 1;
            break;
        case 4:
            for (i = 0; i < bpp; i++) l[i] += cima[i];
            for (; i < n; i++) {
                int a = l[i - bpp], b = cima[i], c = cima[i - bpp];
                int pa = b - c, pb = a - c, pc = pa + pb;
                if (pa < 0) pa = -pa;
                if (pb < 0) pb = -pb;
                if (pc < 0) pc = -pc;
                l[i] += pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
            }
            break;
    }
}

static inline u8 sobre_branco(int c, int f) { return (c * f + 255 * (255 - f) + 127) / 255; }

ResultadoPng png_ler(FILE *f, bool (*inicio)(int, int), void (*linha)(int, const u8 *))
{
    u8 cab[33];
    if (fread(cab, 1, 33, f) != 33 || memcmp(cab, "\x89PNG\r\n\x1a\n", 8)) return PNG_RUIM;
    int larg = be32(cab + 16), alt = be32(cab + 20), tipo = cab[25];
    static const u8 canais_de[7] = {1, 0, 3, 1, 2, 0, 4};
    if (cab[24] != 8 || cab[28] || tipo > 6 || !canais_de[tipo]) return PNG_OUTRO_TIPO;
    if (larg < 1 || alt < 1 || !inicio(larg, alt)) return PNG_RUIM;
    int bpp = canais_de[tipo], n = larg * bpp;

    u8 *ent = malloc(ENTRADA), *dic = malloc(TINFL_LZ_DICT_SIZE), *rgb = malloc(larg * 3);
    u8 *atual = malloc(n + 1), *cima = calloc(1, n + 1), (*pal)[4] = malloc(256 * 4);
    tinfl_decompressor *inf = malloc(sizeof *inf);
    ResultadoPng res = PNG_RUIM;
    if (!ent || !dic || !rgb || !atual || !cima || !pal || !inf) goto fim;
    memset(pal, 255, 256 * 4);
    tinfl_init(inf);

    u32 pos_dic = 0, no_pedaco = 0;
    int cheio = 0, y = 0;
    size_t disp = 0;
    const u8 *p = ent;
    bool acabou = false;
    while (y < alt) {
        if (!disp && !acabou) {
            while (!no_pedaco) {           // anda ate o proximo IDAT
                u8 c[8];
                if (fread(c, 1, 8, f) != 8) { acabou = true; break; }
                u32 tam = be32(c);
                if (!memcmp(c + 4, "IDAT", 4)) { no_pedaco = tam; if (!tam) fseek(f, 4, SEEK_CUR); continue; }
                if (!memcmp(c + 4, "IEND", 4) || tam > 0x7FFFFFF) { acabou = true; break; }
                u32 usado = 0;
                if (!memcmp(c + 4, "PLTE", 4) && tam <= 768) {
                    for (; usado + 3 <= tam; usado += 3) fread(pal[usado / 3], 1, 3, f);
                } else if (!memcmp(c + 4, "tRNS", 4) && tipo == 3 && tam <= 256) {
                    for (; usado < tam; usado++) pal[usado][3] = fgetc(f);
                }
                fseek(f, tam - usado + 4, SEEK_CUR);
            }
            if (no_pedaco) {
                disp = fread(ent, 1, no_pedaco < ENTRADA ? no_pedaco : ENTRADA, f);
                if (!disp) acabou = true;
                no_pedaco -= disp;
                if (!no_pedaco) fseek(f, 4, SEEK_CUR); // CRC
                p = ent;
            }
        }
        size_t entrou = disp, saiu = TINFL_LZ_DICT_SIZE - pos_dic;
        tinfl_status st = tinfl_decompress(inf, p, &entrou, dic, dic + pos_dic, &saiu,
                                           TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_HAS_MORE_INPUT);
        p += entrou; disp -= entrou;
        const u8 *s = dic + pos_dic;
        pos_dic = (pos_dic + saiu) & (TINFL_LZ_DICT_SIZE - 1);
        size_t falta_ler = saiu;
        while (falta_ler && y < alt) {
            size_t k = n + 1 - cheio;
            if (k > falta_ler) k = falta_ler;
            memcpy(atual + cheio, s, k);
            cheio += k; s += k; falta_ler -= k;
            if (cheio <= n) break;
            cheio = 0;
            desfazer_filtro(atual[0], atual + 1, cima + 1, n, bpp);
            const u8 *o = atual + 1;
            u8 *d = rgb;
            if (tipo == 2) d = (u8 *)o;
            else for (int x = 0; x < larg; x++, o += bpp, d += 3) {
                const u8 *c = tipo == 3 ? pal[*o] : o;
                int alfa = tipo == 3 ? c[3] : tipo == 4 ? o[1] : tipo == 6 ? o[3] : 255;
                bool cinza = !(tipo & 2);
                d[0] = c[0]; d[1] = cinza ? c[0] : c[1]; d[2] = cinza ? c[0] : c[2];
                if (alfa != 255) for (int i = 0; i < 3; i++) d[i] = sobre_branco(d[i], alfa);
            }
            linha(y++, tipo == 2 ? atual + 1 : rgb);
            u8 *t = atual; atual = cima; cima = t;
        }
        if (st < 0 || (st == TINFL_STATUS_DONE && y < alt) || (acabou && !disp && !saiu)) break;
    }
    if (y == alt) res = PNG_LIDO;
fim:
    free(ent); free(dic); free(rgb); free(atual); free(cima); free(pal); free(inf);
    return res;
}
