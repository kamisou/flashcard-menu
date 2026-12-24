#include "menu.h"
#include <string.h>

ARM_CODE u16 mistura(u16 a, u16 b, int f)
{
    u32 ea = (a | (a << 16)) & 0x03E07C1F, eb = (b | (b << 16)) & 0x03E07C1F;
    u32 r = (ea + (((eb - ea) * f) >> 5)) & 0x03E07C1F;
    return r | (r >> 16) | BIT(15);
}

u16 hsv(int h, int s, int v)
{
    int reg = h * 6 / 256, resto = h * 6 - reg * 256;
    int p = v * (255 - s) / 255;
    int q = v * (255 - s * resto / 255) / 255;
    int t = v * (255 - s * (255 - resto) / 255) / 255;
    int r, g, b;
    switch (reg) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
    #define C5(x) ((x) < 0 ? 0 : (x) > 255 ? 31 : (x) >> 3)
    return RGB15(C5(r), C5(g), C5(b)) | BIT(15);
}

void retangulo(Tela *t, int x, int y, int l, int a, u16 cor)
{
    if (x < 0) { l += x; x = 0; }
    if (y < 0) { a += y; y = 0; }
    if (x + l > t->larg) l = t->larg - x;
    if (y + a > t->alt) a = t->alt - y;
    if (l <= 0) return;
    for (; a > 0; a--, y++) {
        u16 *p = t->px + y * t->passo + x;
        for (int i = 0; i < l; i++) p[i] = cor;
    }
}

static inline void ponto(Tela *t, int x, int y, u16 cor, int f)
{
    if ((unsigned)x < (unsigned)t->larg && (unsigned)y < (unsigned)t->alt) {
        u16 *p = t->px + y * t->passo + x;
        *p = mistura(*p, cor, f);
    }
}

void retangulo_redondo(Tela *t, int x, int y, int l, int a, int r, u16 cor)
{
    if (r * 2 > a) r = a / 2;
    if (r * 2 > l) r = l / 2;
    retangulo(t, x, y + r, l, a - 2 * r, cor);
    for (int j = 0; j < r; j++) {
        retangulo(t, x + r, y + j, l - 2 * r, 1, cor);
        retangulo(t, x + r, y + a - 1 - j, l - 2 * r, 1, cor);
        for (int i = 0; i < r; i++) {
            // cobertura por 4x4 amostras, em unidades de 1/8 de pixel
            int dentro = 0;
            for (int k = 0; k < 16; k++) {
                int dx = r * 8 - (i * 8 + 1 + (k & 3) * 2);
                int dy = r * 8 - (j * 8 + 1 + (k >> 2) * 2);
                if (dx * dx + dy * dy <= r * r * 64) dentro += 2;
            }
            if (!dentro) continue;
            ponto(t, x + i, y + j, cor, dentro);
            ponto(t, x + l - 1 - i, y + j, cor, dentro);
            ponto(t, x + i, y + a - 1 - j, cor, dentro);
            ponto(t, x + l - 1 - i, y + a - 1 - j, cor, dentro);
        }
    }
}

ARM_CODE void mascara(Tela *t, int x, int y, int l, int a, const u8 *m, u16 cor)
{
    int x0 = x < 0 ? -x : 0, x1 = x + l > t->larg ? t->larg - x : l;
    for (int j = 0; j < a; j++) {
        if ((unsigned)(y + j) >= (unsigned)t->alt) continue;
        u16 *p = t->px + (y + j) * t->passo + x;
        const u8 *q = m + j * l;
        for (int i = x0; i < x1; i++) {
            int f = q[i];
            if (f == 32) p[i] = cor;
            else if (f) p[i] = mistura(p[i], cor, f);
        }
    }
}

void icone(Tela *t, int x, int y, int esc, const Jogo *j)
{
    if (!j->tem_icone) {
        retangulo_redondo(t, x + 2 * esc, y + 2 * esc, 28 * esc, 28 * esc, 5 * esc, RGB15(31, 31, 31) | BIT(15));
        const u16 inter[] = {'N', 'D', 'S', 0};
        int l = largura_texto(&fonte_pequena, inter);
        texto(t, &fonte_pequena, x + (32 * esc - l) / 2, y + (32 * esc - fonte_pequena.altura) / 2, inter, 0, RGB15(12, 12, 14) | BIT(15));
        return;
    }
    for (int py = 0; py < 32 * esc; py++) {
        int dy = y + py, sy = py / esc;
        if ((unsigned)dy >= (unsigned)t->alt) continue;
        u16 *p = t->px + dy * t->passo;
        for (int px = 0; px < 32 * esc; px++) {
            int sx = px / esc;
            int bloco = (sy >> 3) * 4 + (sx >> 3);
            u8 b = j->icone[bloco * 32 + (sy & 7) * 4 + ((sx & 7) >> 1)];
            int c = (sx & 1) ? b >> 4 : b & 15;
            if (c && (unsigned)(x + px) < (unsigned)t->larg) p[x + px] = j->paleta[c] | BIT(15);
        }
    }
}

const Glifo *glifo(const Fonte *f, u16 c)
{
    int a = 0, b = f->n - 1;
    while (a <= b) {
        int m = (a + b) >> 1;
        if (f->g[m].cod == c) return &f->g[m];
        if (f->g[m].cod < c) a = m + 1; else b = m - 1;
    }
    return NULL;
}

bool fonte_cobre(const Fonte *f, const u16 *s)
{
    for (; *s; s++) if (!glifo(f, *s)) return false;
    return true;
}

static const Glifo *glifo_ou_nada(const Fonte *f, u16 c)
{
    const Glifo *g = glifo(f, c);
    return g ? g : glifo(f, '?');
}

int largura_texto(const Fonte *f, const u16 *s)
{
    int l = 0;
    for (; *s; s++) l += glifo_ou_nada(f, *s)->av;
    return l;
}

// Copia s em d, cortando com reticencias se passar de max pixels.
int cortar_texto(const Fonte *f, const u16 *s, int max, u16 *d, int maxd)
{
    bool cabe = largura_texto(f, s) <= max;
    int ret = glifo_ou_nada(f, 0x2026)->av, l = 0, n = 0;
    for (; *s && n < maxd - 2; s++) {
        int av = glifo_ou_nada(f, *s)->av;
        if (!cabe && l + av + ret > max) break;
        d[n++] = *s; l += av;
    }
    if (*s) {
        while (n && d[n - 1] == ' ') n--;
        d[n++] = 0x2026;
    }
    d[n] = 0;
    return n;
}

int texto(Tela *t, const Fonte *f, int x, int y, const u16 *s, int max, u16 cor)
{
    u16 corte[96];
    if (max > 0) { cortar_texto(f, s, max, corte, 96); s = corte; }
    for (; *s; s++) {
        const Glifo *g = glifo_ou_nada(f, *s);
        mascara(t, x + g->x, y + g->y, g->w, g->h, f->px + g->off, cor);
        x += g->av;
    }
    return x;
}

int texto8(Tela *t, const Fonte *f, int x, int y, const char *s, u16 cor)
{
    u16 u[96];
    utf8_para_utf16(s, u, 96);
    return texto(t, f, x, y, u, 0, cor);
}

int largura8(const Fonte *f, const char *s)
{
    u16 u[96];
    utf8_para_utf16(s, u, 96);
    return largura_texto(f, u);
}
