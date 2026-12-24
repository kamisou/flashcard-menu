// Acha, decodifica e reduz as capas. O resultado pronto fica em /_menu/cache.
#include "menu.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "pngle.h"
#include "png.h"

static void linha_jpeg(int y, int l, int a, const u8 *rgb);
#define STBI_LINHA(y, l, a, rgb) linha_jpeg(y, l, a, rgb)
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

#define MAGICA 0x32504143 // "CAP2"
typedef struct { u32 magica, tam, data; u16 larg, alt; u8 matiz, satur, livre[2]; } CabCache;
typedef struct { char *nome; u32 exato, folgado; } ArqCapa;

static ArqCapa *arqs;
static int n_arqs, cap_arqs;

static u32 hash_minusculo(const char *s, int n)
{
    u32 h = 2166136261u;
    for (int i = 0; i < n; i++) {
        u8 c = s[i];
        if (c >= 'A' && c <= 'Z') c += 32;
        h = (h ^ c) * 16777619u;
    }
    return h;
}

// Ignora "(USA)", "[!]", espacos e pontuacao. Devolve 0 se nao sobrar nada.
static u32 hash_folgado(const char *s, int n)
{
    u32 h = 2166136261u;
    int usados = 0, dentro = 0;
    for (int i = 0; i < n; i++) {
        u8 c = s[i];
        if (c == '(' || c == '[') { dentro++; continue; }
        if (c == ')' || c == ']') { if (dentro) dentro--; continue; }
        if (dentro) continue;
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c < 0x80 && !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))) continue;
        h = (h ^ c) * 16777619u;
        usados++;
    }
    return usados ? h : 0;
}

static int sem_extensao(const char *n)
{
    const char *p = strrchr(n, '.');
    return p ? p - n : (int)strlen(n);
}

void capas_indexar(void)
{
    for (int i = 0; i < n_arqs; i++) free(arqs[i].nome);
    n_arqs = 0;
    mkdir(PASTA_CAPAS, 0777);
    DIR *d = opendir(PASTA_CAPAS);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        const char *x = strrchr(e->d_name, '.');
        if (e->d_type == DT_DIR || e->d_name[0] == '.' || !x) continue;
        if (strcasecmp(x, ".png") && strcasecmp(x, ".jpg") && strcasecmp(x, ".jpeg") && strcasecmp(x, ".bmp")) continue;
        if (n_arqs == cap_arqs) {
            ArqCapa *novo = realloc(arqs, (cap_arqs + 64) * sizeof *arqs);
            if (!novo) break;
            arqs = novo;
            cap_arqs += 64;
        }
        int n = sem_extensao(e->d_name);
        ArqCapa a = {strdup(e->d_name), hash_minusculo(e->d_name, n), hash_folgado(e->d_name, n)};
        if (!a.nome) break;
        arqs[n_arqs++] = a;
    }
    closedir(d);
}

static const char *procurar(const Jogo *j)
{
    const char *b = strrchr(j->caminho, '/');
    b = b ? b + 1 : j->caminho;
    int n = sem_extensao(b);
    u32 nome = hash_minusculo(b, n), nome_ext = hash_minusculo(b, strlen(b));
    u32 cod = j->codigo[0] ? hash_minusculo(j->codigo, 4) : 0;
    u32 folga = hash_folgado(b, n), tit;
    char t[64];
    int k = 0;
    for (; j->titulo[k] && k < 63; k++) t[k] = j->titulo[k] < 0x80 ? j->titulo[k] : ' ';
    tit = hash_folgado(t, k);
    const char *melhor = NULL;
    int nota = 0;
    for (int i = 0; i < n_arqs; i++) {
        int v = arqs[i].exato == nome || arqs[i].exato == nome_ext ? 4
              : cod && arqs[i].exato == cod ? 3
              : folga && arqs[i].folgado == folga ? 2
              : tit && arqs[i].folgado == tit ? 1 : 0;
        if (v > nota) { nota = v; melhor = arqs[i].nome; }
    }
    return melhor;
}

// Cor predominante: histograma de matizes com peso pela vivacidade.
static void achar_cor(const u16 *px, int l, int a, InfoCapa *info)
{
    u32 peso[24] = {0}, soma[24] = {0}, total = 0;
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
            peso[f] += d; soma[f] += d * h; total += d;
        }
    int m = 0;
    for (int i = 1; i < 24; i++) if (peso[i] > peso[m]) m = i;
    if (!n || total < (u32)n * 2) { info->matiz = 150; info->satur = 50; return; }
    info->matiz = soma[m] / peso[m];
    info->satur = 170;
}

static void arredondar(u16 *px, int l, int a)
{
    static const u8 rec[] = {4, 2, 1, 1};
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < rec[y]; x++) {
            px[y * 128 + x] = 0;
            px[y * 128 + l - 1 - x] = 0;
            px[(a - 1 - y) * 128 + x] = 0;
            px[(a - 1 - y) * 128 + l - 1 - x] = 0;
        }
}

// Reducao por media de area, alimentada linha a linha: a imagem inteira nunca
// precisa caber na memoria.
typedef struct { u32 r, g, b, n; } Soma;
static Soma *grade;
static int g_larg, g_alt;    // grade: no maximo o tamanho final
static u16 *coluna;          // coluna da grade para cada x da imagem
static int img_l, img_a;

static bool grade_iniciar(int l, int a)
{
    if (grade) return l == img_l && a == img_a;
    if (l < 1 || a < 1 || l > 3000 || a > 3000) return false;
    img_l = l; img_a = a;
    g_larg = l < CAPA_L ? l : CAPA_L;
    g_alt = a < CAPA_A ? a : CAPA_A;
    grade = calloc(g_larg * g_alt, sizeof *grade);
    coluna = malloc(l * sizeof *coluna);
    if (!grade || !coluna) return false;
    for (int x = 0; x < l; x++) coluna[x] = x * g_larg / l;
    return true;
}

static void grade_liberar(void)
{
    free(grade); free(coluna);
    grade = NULL; coluna = NULL;
}

static inline void somar(Soma *s, int r, int g, int b) { s->r += r; s->g += g; s->b += b; s->n++; }

ARM_CODE static void linha_rgb(int y, const u8 *p)
{
    Soma *g = grade + (y * g_alt / img_a) * g_larg;
    for (int x = 0; x < img_l; x++, p += 3) somar(g + coluna[x], p[0], p[1], p[2]);
}

static void linha_jpeg(int y, int l, int a, const u8 *rgb)
{
    if (grade_iniciar(l, a)) linha_rgb(y, rgb);
}

static void png_inicio(pngle_t *p, u32 l, u32 a)
{
    if (l <= 3000 && a <= 3000) grade_iniciar(l, a);
}

static void png_ponto(pngle_t *p, u32 x, u32 y, u32 w, u32 h, const u8 c[4])
{
    if (!grade || !coluna || x >= (u32)img_l || y >= (u32)img_a) return;
    int f = c[3], v = 255 - f; // transparencia sobre branco
    Soma *s = grade + (y * g_alt / img_a) * g_larg + coluna[x];
    if (f == 255) somar(s, c[0], c[1], c[2]);
    else somar(s, (c[0] * f + 255 * v) >> 8, (c[1] * f + 255 * v) >> 8, (c[2] * f + 255 * v) >> 8);
}

static bool png_pronto;
static void png_fim(pngle_t *p) { png_pronto = true; }

static bool ler_png(FILE *f)
{
    enum { BLOCO = 4096 };
    pngle_t *p = pngle_new();
    u8 *buf = malloc(BLOCO);
    size_t resto = 0, n;
    png_pronto = false;
    if (p && buf) {
        pngle_set_init_callback(p, png_inicio);
        pngle_set_draw_callback(p, png_ponto);
        pngle_set_done_callback(p, png_fim);
        while (!png_pronto && (n = fread(buf + resto, 1, BLOCO - resto, f)) > 0) {
            int usados = pngle_feed(p, buf, resto + n);
            if (usados < 0 || !grade || !coluna) { if (usados < 0 || resto + n > 64) break; }
            resto = resto + n - usados;
            memmove(buf, buf + usados, resto);
            if (resto == BLOCO) break;
        }
    }
    free(buf);
    if (p) pngle_destroy(p);
    return png_pronto && grade && coluna;
}

static bool decodificar(const char *arq, u16 *px, InfoCapa *info)
{
    FILE *f = fopen(arq, "rb");
    if (!f) return false;
    u8 marca[4] = {0};
    fread(marca, 1, 4, f);
    rewind(f);
    bool ok = false;
    if (marca[0] == 0x89 && marca[1] == 'P') {
        ResultadoPng r = png_ler(f, grade_iniciar, linha_rgb);
        ok = r == PNG_LIDO;
        if (r == PNG_OUTRO_TIPO) { rewind(f); ok = ler_png(f); }
    }
    else {
        int l, a, c;
        u8 *img = stbi_load_from_file(f, &l, &a, &c, 3);
        if (img) {
            if (marca[0] == 'B' && grade_iniciar(l, a)) // o JPEG ja chegou por linha_jpeg
                for (int y = 0; y < a; y++) linha_rgb(y, img + y * l * 3);
            stbi_image_free(img);
            ok = grade && coluna;
        }
    }
    fclose(f);
    if (!ok) { grade_liberar(); return false; }

    int dl = CAPA_L, da = img_a * CAPA_L / img_l;
    if (da > CAPA_A) { da = CAPA_A; dl = img_l * CAPA_A / img_a; }
    if (dl < 16) dl = 16;
    if (da < 16) da = 16;
    static const u8 trama[16] = {0, 4, 1, 5, 6, 2, 7, 3, 1, 5, 0, 4, 7, 3, 6, 2};
    memset(px, 0, 128 * 128 * 2);
    for (int y = 0; y < da; y++)
        for (int x = 0; x < dl; x++) {
            const Soma *s = &grade[(y * g_alt / da) * g_larg + x * g_larg / dl];
            if (!s->n) { px[y * 128 + x] = 0xFFFF; continue; }
            int t = trama[(y & 3) * 4 + (x & 3)];
            u32 r = s->r / s->n + t, g = s->g / s->n + t, b = s->b / s->n + t;
            if (r > 255) r = 255;
            if (g > 255) g = 255;
            if (b > 255) b = 255;
            px[y * 128 + x] = RGB15(r >> 3, g >> 3, b >> 3) | BIT(15);
        }
    grade_liberar();
    info->larg = dl;
    info->alt = da;
    achar_cor(px, dl, da, info);
    arredondar(px, dl, da);
    return true;
}

static void provisoria(const Jogo *j, u16 *px, InfoCapa *info, const char *aviso)
{
    info->larg = CAPA_L;
    info->alt = CAPA_A;
    memset(px, 0, 128 * 128 * 2);
    Tela mini = {px, 128, 128, 128};
    icone(&mini, 0, 0, 1, j);
    achar_cor(px, 32, 32, info);
    memset(px, 0, 128 * 128 * 2);
    retangulo(&mini, 0, 0, CAPA_L, CAPA_A, hsv(info->matiz, info->satur / 3, 245));
    retangulo(&mini, 0, 80, CAPA_L, CAPA_A - 80, hsv(info->matiz, info->satur, 190));
    icone(&mini, 32, 9, 2, j);
    u16 branco = 0xFFFF, corte[64];
    cortar_texto(&fonte_pequena, j->titulo, 116, corte, 64);
    int y = aviso ? 82 : 89;
    texto(&mini, &fonte_pequena, (128 - largura_texto(&fonte_pequena, corte)) / 2, y, corte, 0, branco);
    if (aviso) texto8(&mini, &fonte_pequena, (128 - largura8(&fonte_pequena, aviso)) / 2, 96, aviso, branco);
    arredondar(px, CAPA_L, CAPA_A);
}

void capa_carregar(const Jogo *j, u16 *px, InfoCapa *info)
{
    const char *nome = procurar(j);
    if (!nome) {
        info->estado = CAPA_AUSENTE;
        provisoria(j, px, info, NULL);
        return;
    }
    char *arq = malloc(600), cache[48];
    struct stat st = {0};
    if (!arq) { info->estado = CAPA_RUIM; provisoria(j, px, info, NULL); return; }
    snprintf(arq, 600, PASTA_CAPAS "/%s", nome);
    snprintf(cache, sizeof cache, PASTA_CACHE "/%08lx.cap", (unsigned long)hash_texto(nome));
    stat(arq, &st);
    CabCache c;
    bool ok = false;
    FILE *f = fopen(cache, "rb");
    if (f) {
        setvbuf(f, NULL, _IONBF, 0);
        ok = fread(&c, sizeof c, 1, f) == 1 && c.magica == MAGICA && c.tam == (u32)st.st_size &&
             c.data == (u32)st.st_mtime && c.larg <= 128 && c.alt <= 128 &&
             fread(px, 1, 128 * 128 * 2, f) == 128 * 128 * 2;
        fclose(f);
        if (ok) { info->larg = c.larg; info->alt = c.alt; info->matiz = c.matiz; info->satur = c.satur; }
    }
    if (!ok && (ok = decodificar(arq, px, info)) && (f = fopen(cache, "wb"))) {
        c = (CabCache){MAGICA, st.st_size, st.st_mtime, info->larg, info->alt, info->matiz, info->satur, {0}};
        bool gravou = fwrite(&c, sizeof c, 1, f) == 1 && fwrite(px, 1, 128 * 128 * 2, f) == 128 * 128 * 2;
        if (fclose(f) || !gravou) remove(cache);
    }
    free(arq);
    info->estado = ok ? CAPA_OK : CAPA_RUIM;
    if (!ok) provisoria(j, px, info, "Capa não abriu");
}

// Converte de uma vez as capas que ainda nao estao no cache.
void capas_preparar(bool (*progresso)(int feitas, int total))
{
    u32 *prontos = malloc((MAX_JOGOS + 1) * 4);
    int *faltam = malloc(MAX_JOGOS * sizeof *faltam), np = 0, nf = 0;
    u16 *px = malloc(128 * 128 * 2);
    if (prontos && faltam && px) {
        DIR *d = opendir(PASTA_CACHE);
        struct dirent *e;
        while (d && np < MAX_JOGOS && (e = readdir(d)))
            if (strlen(e->d_name) == 12) prontos[np++] = strtoul(e->d_name, NULL, 16);
        if (d) closedir(d);
        for (int i = 0; i < n_jogos; i++) {
            const char *nome = procurar(jogos[i]);
            if (!nome) continue;
            u32 h = hash_texto(nome);
            bool tem = false;
            for (int k = 0; k < np && !tem; k++) tem = prontos[k] == h;
            if (!tem) faltam[nf++] = i;
        }
        InfoCapa info;
        for (int i = 0; i < nf && progresso(i, nf); i++) capa_carregar(jogos[faltam[i]], px, &info);
    }
    free(prontos); free(faltam); free(px);
}
