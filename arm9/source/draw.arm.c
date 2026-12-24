#include "menu.h"
#include <string.h>

ARM_CODE u16 blend(u16 a, u16 b, int f)
{
    u32 ea = (a | (a << 16)) & 0x03E07C1F, eb = (b | (b << 16)) & 0x03E07C1F;
    u32 r = (ea + (((eb - ea) * f) >> 5)) & 0x03E07C1F;
    return r | (r >> 16) | BIT(15);
}

u16 hsv(int h, int s, int v)
{
    int reg = h * 6 / 256, remainder = h * 6 - reg * 256;
    int p = v * (255 - s) / 255;
    int q = v * (255 - s * remainder / 255) / 255;
    int t = v * (255 - s * (255 - remainder) / 255) / 255;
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

void fill_rect(Surface *t, int x, int y, int l, int a, u16 color)
{
    if (x < 0) { l += x; x = 0; }
    if (y < 0) { a += y; y = 0; }
    if (x + l > t->width) l = t->width - x;
    if (y + a > t->alt) a = t->alt - y;
    if (l <= 0) return;
    for (; a > 0; a--, y++) {
        u16 *p = t->px + y * t->stride + x;
        for (int i = 0; i < l; i++) p[i] = color;
    }
}

static inline void dot(Surface *t, int x, int y, u16 color, int f)
{
    if ((unsigned)x < (unsigned)t->width && (unsigned)y < (unsigned)t->alt) {
        u16 *p = t->px + y * t->stride + x;
        *p = blend(*p, color, f);
    }
}

void fill_round_rect(Surface *t, int x, int y, int l, int a, int r, u16 color)
{
    if (r * 2 > a) r = a / 2;
    if (r * 2 > l) r = l / 2;
    fill_rect(t, x, y + r, l, a - 2 * r, color);
    for (int j = 0; j < r; j++) {
        fill_rect(t, x + r, y + j, l - 2 * r, 1, color);
        fill_rect(t, x + r, y + a - 1 - j, l - 2 * r, 1, color);
        for (int i = 0; i < r; i++) {
            // coverage from 4x4 samples, in 1/8 pixel units
            int inside = 0;
            for (int k = 0; k < 16; k++) {
                int dx = r * 8 - (i * 8 + 1 + (k & 3) * 2);
                int dy = r * 8 - (j * 8 + 1 + (k >> 2) * 2);
                if (dx * dx + dy * dy <= r * r * 64) inside += 2;
            }
            if (!inside) continue;
            dot(t, x + i, y + j, color, inside);
            dot(t, x + l - 1 - i, y + j, color, inside);
            dot(t, x + i, y + a - 1 - j, color, inside);
            dot(t, x + l - 1 - i, y + a - 1 - j, color, inside);
        }
    }
}

ARM_CODE void draw_mask(Surface *t, int x, int y, int l, int a, const u8 *m, u16 color)
{
    int x0 = x < 0 ? -x : 0, x1 = x + l > t->width ? t->width - x : l;
    for (int j = 0; j < a; j++) {
        if ((unsigned)(y + j) >= (unsigned)t->alt) continue;
        u16 *p = t->px + (y + j) * t->stride + x;
        const u8 *q = m + j * l;
        for (int i = x0; i < x1; i++) {
            int f = q[i];
            if (f == 32) p[i] = color;
            else if (f) p[i] = blend(p[i], color, f);
        }
    }
}

void icon(Surface *t, int x, int y, int scale, const Game *j)
{
    if (!j->has_icon) {
        fill_round_rect(t, x + 2 * scale, y + 2 * scale, 28 * scale, 28 * scale, 5 * scale, RGB15(31, 31, 31) | BIT(15));
        const u16 interlaced[] = {'N', 'D', 'S', 0};
        int l = text_width(&font_small, interlaced);
        draw_text(t, &font_small, x + (32 * scale - l) / 2, y + (32 * scale - font_small.height) / 2, interlaced, 0, RGB15(12, 12, 14) | BIT(15));
        return;
    }
    for (int py = 0; py < 32 * scale; py++) {
        int dy = y + py, sy = py / scale;
        if ((unsigned)dy >= (unsigned)t->alt) continue;
        u16 *p = t->px + dy * t->stride;
        for (int px = 0; px < 32 * scale; px++) {
            int sx = px / scale;
            int block = (sy >> 3) * 4 + (sx >> 3);
            u8 b = j->icon[block * 32 + (sy & 7) * 4 + ((sx & 7) >> 1)];
            int c = (sx & 1) ? b >> 4 : b & 15;
            if (c && (unsigned)(x + px) < (unsigned)t->width) p[x + px] = j->palette[c] | BIT(15);
        }
    }
}

const Glyph *find_glyph(const Font *f, u16 c)
{
    int a = 0, b = f->n - 1;
    while (a <= b) {
        int m = (a + b) >> 1;
        if (f->g[m].code == c) return &f->g[m];
        if (f->g[m].code < c) a = m + 1; else b = m - 1;
    }
    return NULL;
}

bool font_covers(const Font *f, const u16 *s)
{
    for (; *s; s++) if (!find_glyph(f, *s)) return false;
    return true;
}

static const Glyph *glyph_or_null(const Font *f, u16 c)
{
    const Glyph *g = find_glyph(f, c);
    return g ? g : find_glyph(f, '?');
}

int text_width(const Font *f, const u16 *s)
{
    int l = 0;
    for (; *s; s++) l += glyph_or_null(f, *s)->av;
    return l;
}

// Copies s into d, adding an ellipsis if it exceeds max pixels.
int truncate_text(const Font *f, const u16 *s, int max, u16 *d, int maxd)
{
    bool fits = text_width(f, s) <= max;
    int ret = glyph_or_null(f, 0x2026)->av, l = 0, n = 0;
    for (; *s && n < maxd - 2; s++) {
        int av = glyph_or_null(f, *s)->av;
        if (!fits && l + av + ret > max) break;
        d[n++] = *s; l += av;
    }
    if (*s) {
        while (n && d[n - 1] == ' ') n--;
        d[n++] = 0x2026;
    }
    d[n] = 0;
    return n;
}

int draw_text(Surface *t, const Font *f, int x, int y, const u16 *s, int max, u16 color)
{
    u16 cut[96];
    if (max > 0) { truncate_text(f, s, max, cut, 96); s = cut; }
    for (; *s; s++) {
        const Glyph *g = glyph_or_null(f, *s);
        draw_mask(t, x + g->x, y + g->y, g->w, g->h, f->px + g->off, color);
        x += g->av;
    }
    return x;
}

int draw_text8(Surface *t, const Font *f, int x, int y, const char *s, u16 color)
{
    u16 u[96];
    utf8_to_utf16(s, u, 96);
    return draw_text(t, f, x, y, u, 0, color);
}

int text_width8(const Font *f, const char *s)
{
    u16 u[96];
    utf8_to_utf16(s, u, 96);
    return text_width(f, u);
}
