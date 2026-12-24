// Top screen: cover carousel drawn by the 3D hardware.
#include "menu.h"
#include <stdlib.h>
#include <string.h>

#define SLOTS 9
#define REACH 3            // covers visible on each side
#define CX 128
#define CY 78                // cover center and vanishing point
#define P(v) ((v) * 64)      // 1 pixel = 64 units (4.12)

typedef struct {
    int game;                // index into games[], -1 if empty
    int tex;
    CoverInfo info;
} Slot;

static Slot slots[SLOTS];
static const int *order;
static int n_order;
static int t_frame, t_shadow, t_dots, t_disc, t_heart, t_title;
static u16 *px_cover;         // cover ready, waiting for vblank
static Slot *pending_upload;
static u8 *px_title;
static bool title_changed;
static int color_h = 150 << 8, color_s = 60 << 8, target_h = 150, target_s = 60;
static int clock;
static int last_center, last_move;
#define SETTLE 8             // frames without moving before reading the card

static int make_texture(GL_TEXTURE_TYPE_ENUM type, int l, int a, int params_flags, const void *px, int colors, const u16 *pal)
{
    int t;
    glGenTextures(1, &t);
    glBindTexture(0, t);
    glTexImage2D(0, 0, type, l, a, 0, TEXGEN_TEXCOORD | params_flags, px);
    if (colors) glColorTableEXT(0, 0, colors, 0, 0, pal);
    return t;
}

void carousel_init(void)
{
    videoSetMode(MODE_0_3D);
    vramSetBankA(VRAM_A_TEXTURE);
    vramSetBankB(VRAM_B_TEXTURE);
    vramSetBankD(VRAM_D_TEXTURE);
    vramSetBankE(VRAM_E_TEX_PALETTE);
    glInit();
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glEnable(GL_ANTIALIAS);
    glClearColor(31, 31, 31, 31);
    glClearPolyID(63);
    glClearDepth(0x7FFF);
    glViewport(0, 0, 255, 191);

    u16 white[32];
    for (int i = 0; i < 32; i++) white[i] = 0xFFFF;
    px_cover = memalign(32, 128 * 128 * 2);
    px_title = memalign(32, 256 * 64);
    memset(px_cover, 0, 128 * 128 * 2);
    memset(px_title, 0, 256 * 64);
    for (int i = 0; i < SLOTS; i++) {
        slots[i].game = -1;
        slots[i].tex = make_texture(GL_RGBA, 128, 128, 0, px_cover, 0, NULL);
    }
    t_frame = make_texture(GL_RGB4, 128, 128, GL_TEXTURE_COLOR0_TRANSPARENT, tex_frame, 4, white);
    t_shadow = make_texture(GL_RGB8_A5, 64, 64, 0, tex_shadow, 8, white);
    t_dots = make_texture(GL_RGB8_A5, 32, 32, GL_TEXTURE_WRAP_S | GL_TEXTURE_WRAP_T, tex_dots, 8, white);
    t_disc = make_texture(GL_RGB8_A5, 32, 32, 0, tex_disc, 8, white);
    t_heart = make_texture(GL_RGB8_A5, 32, 32, 0, tex_heart, 8, white);
    t_title = make_texture(GL_RGB32_A3, 256, 64, 0, px_title, 32, white);
}

void carousel_list(const int *o, int n)
{
    order = o;
    n_order = n;
    if (!o) for (int i = 0; i < SLOTS; i++) slots[i].game = -1; // library is about to be rescanned
}

void carousel_color(int *h, int *s) { *h = (color_h >> 8) & 255; *s = color_s >> 8; }

// Text with 3 alpha bits: color comes from the vertex, mask from the font.
static void draw_string(const Font *f, int y, const u16 *s)
{
    u16 c[80];
    truncate_text(f, s, 240, c, 80);
    int x = (256 - text_width(f, c)) / 2;
    for (const u16 *p = c; *p; p++) {
        const Glyph *g = find_glyph(f, *p);
        if (!g) g = find_glyph(f, '?');
        for (int j = 0; j < g->h; j++)
            for (int i = 0; i < g->w; i++) {
                int a = f->px[g->off + j * g->w + i] * 7 / 32, px = x + g->x + i, py = y + g->y + j;
                if (a && (unsigned)px < 256 && (unsigned)py < 64 && (px_title[py * 256 + px] >> 5) < a)
                    px_title[py * 256 + px] = a << 5;
            }
        x += g->av;
    }
}

void carousel_title(const Game *j)
{
    memset(px_title, 0, 256 * 64);
    if (j && text_width(&font_large, j->title) > 240 && text_width(&font_medium, j->title) > 240) {
        // long title: two lines, breaking at the last space that fits
        u16 line1[64];
        int cut = 0, width = 0;
        for (int i = 0; j->title[i]; i++) {
            const Glyph *g = find_glyph(&font_medium, j->title[i]);
            width += g ? g->av : 8;
            if (width > 240) break;
            if (j->title[i] == ' ') cut = i;
        }
        memcpy(line1, j->title, cut * 2);
        line1[cut] = 0;
        if (cut) draw_string(&font_medium, 1, line1);
        draw_string(&font_medium, cut ? 18 : 8, j->title + (cut ? cut + 1 : 0));
    } else if (j) {
        bool fits = text_width(&font_large, j->title) <= 240;
        draw_string(fits ? &font_large : &font_medium, fits ? 0 : 3, j->title);
        if (j->maker[0]) draw_string(&font_small, 21, j->maker);
    }
    DC_FlushRange(px_title, 256 * 64);
    title_changed = true;
}

static Slot *find_slot(int game)
{
    for (int i = 0; i < SLOTS; i++) if (slots[i].game == game) return &slots[i];
    return NULL;
}

// Loads at most one cover per frame, nearest first.
static void request(int center, bool may_read)
{
    if (pending_upload) return;
    for (int k = 0; k <= REACH * 2; k++) {
        int i = center + ((k & 1) ? (k + 1) / 2 : -(k / 2));
        if (i < 0 || i >= n_order || find_slot(order[i])) continue;
        Slot *unused = NULL;
        for (int v = 0; v < SLOTS && !unused; v++) {
            bool used_slot = false;
            for (int m = center - REACH; m <= center + REACH; m++)
                if (m >= 0 && m < n_order && slots[v].game == order[m]) used_slot = true;
            if (!used_slot) unused = &slots[v];
        }
        if (!unused) return;
        if (!cover_load(games[order[i]], px_cover, &unused->info, may_read)) continue;
        DC_FlushRange(px_cover, 128 * 128 * 2);
        unused->game = order[i];
        pending_upload = unused;
        return;
    }
}

static void upload(int tex, const void *px, u32 bytes)
{
    u32 a = VRAM_A_CR, b = VRAM_B_CR, d = VRAM_D_CR;
    glBindTexture(0, tex);
    void *dest = glGetTexturePointer(tex);
    VRAM_A_CR = VRAM_ENABLE; VRAM_B_CR = VRAM_ENABLE; VRAM_D_CR = VRAM_ENABLE;
    dmaCopyWords(3, px, dest, bytes);
    VRAM_A_CR = a; VRAM_B_CR = b; VRAM_D_CR = d;
}

void carousel_vblank(void)
{
    if (pending_upload) {
        upload(pending_upload->tex, px_cover, 128 * 128 * 2);
        pending_upload = NULL;
    } else if (title_changed) {
        upload(t_title, px_title, 256 * 64);
        title_changed = false;
    }
}

static void vert(int x, int y, int z, int u, int v)
{
    GFX_TEX_COORD = TEXTURE_PACK(u, v);
    glVertex3v16(P(x), P(y), P(z));
}

static void quad2d(int x0, int y0, int x1, int y1, int z, int u0, int v0, int u1, int v1)
{
    // screen coordinates, z in raw units
    #define V2(x, y, u, v) do { GFX_TEX_COORD = TEXTURE_PACK((u) << 4, (v) << 4); \
        glVertex3v16(P((x) - 128), P(96 - (y)), z); } while (0)
    glBegin(GL_QUADS);
    V2(x0, y0, u0, v0); V2(x0, y1, u0, v1); V2(x1, y1, u1, v1); V2(x1, y0, u1, v0);
    glEnd();
}

static void flat(void)
{
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrthof32(P(-128), P(128), P(-96), P(96), P(-100), P(100));
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

static void perspective(void)
{
    // camera 256 px from the z = 0 plane; near plane at 1/4 of the distance
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustumf32(P(-32), P(32), -P(192 - CY) / 4, P(CY) / 4, P(64), P(700));
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTranslatef32(0, 0, P(-256));
}

// Card rotated around the vertical axis. dx/dy shift, dz moves back.
static void card_quad(int cx, int cy, int cz, int mx, int my, int angle, int dz, int u, int v)
{
    int c = cosLerp(angle), s = sinLerp(angle);
    int vx = (mx * c) >> 12, vz = (mx * s) >> 12;
    glBegin(GL_QUADS);
    vert(cx - vx, cy + my, cz + vz - dz, 0, 0);
    vert(cx - vx, cy - my, cz + vz - dz, 0, v << 4);
    vert(cx + vx, cy - my, cz - vz - dz, u << 4, v << 4);
    vert(cx + vx, cy + my, cz - vz - dz, u << 4, 0);
    glEnd();
}

static int clamp(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

void carousel_frame(int pos, bool still, int exit_step)
{
    int center = (pos + 128) >> 8;
    clock++;
    if (center != last_center) { last_center = center; last_move = clock; }
    // while scrolling fast, only covers already in memory are shown
    if (n_order && !exit_step && still) request(center, clock - last_move >= SETTLE);

    Slot *focus = n_order ? find_slot(order[clamp(center, 0, n_order - 1)]) : NULL;
    if (focus) { target_h = focus->info.hue; target_s = focus->info.sat; }
    int diff = ((target_h << 8) - color_h) & 0xFFFF;  // shortest way around the color wheel
    if (diff > 0x8000) diff -= 0x10000;
    color_h = (color_h + diff / 8) & 0xFFFF;
    color_s += ((target_s << 8) - color_s) / 8;
    int h = (color_h >> 8) & 255, s = color_s >> 8;

    // gradient background
    flat();
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(1));
    glBindTexture(0, 0);
    glBegin(GL_QUADS);
    glColor(hsv(h, s / 7, 255));
    glVertex3v16(P(-128), P(96), P(-99)); 
    glColor(hsv(h, s * 5 / 8, 250));
    glVertex3v16(P(-128), P(-96), P(-99)); glVertex3v16(P(128), P(-96), P(-99));
    glColor(hsv(h, s / 7, 255));
    glVertex3v16(P(128), P(96), P(-99));
    glEnd();
    // drifting dots
    glPolyFmt(POLY_ALPHA(9) | POLY_CULL_NONE | POLY_ID(2));
    glBindTexture(0, t_dots);
    glColor(0x7FFF);
    int d = (clock / 4) & 31;
    quad2d(0, 0, 256, 192, P(-98), d, 32 - d, 256 + d, 224 - d);

    if (n_order) {
        perspective();
        for (int k = REACH; k >= -REACH; k--) {
            int i = center + k;
            if (i < 0 || i >= n_order) continue;
            Slot *v = find_slot(order[i]);
            // until the cover arrives, show a blank card
            bool ready = v && v != pending_upload;
            int width = ready ? v->info.width : COVER_W, alt = ready ? v->info.alt : COVER_H;
            int dist = (i << 8) - pos, a = clamp(dist, -256, 256), r = dist - a;
            int abs_a = abs(a), abs_r = abs(r);
            int cx = (a * 104 + r * 46) >> 8, cz = -((abs_a * 70 + abs_r * 26) >> 8);
            int angle = (a * degreesToAngle(48)) >> 8;
            int cy = 0;
            if (exit_step) {
                if (i == center) cz += exit_step * exit_step / 6;
                else { cx += (a > 0 ? 1 : -1) * exit_step * 8; }
            }
            int ml = width / 2, ma = alt / 2;
            bool far_away = abs(cx) > 250;
            if (far_away) continue;
            int id = 10 + (k + REACH) * 3;
            // shadow
            glPolyFmt(POLY_ALPHA(11 - (abs_a >> 6)) | POLY_CULL_NONE | POLY_ID(id));
            glBindTexture(0, t_shadow);
            glColor(hsv(h, 200, 70));
            card_quad(cx, cy - 6, cz, ml * 88 / 64 + 4, ma * 88 / 64 + 4, angle, 6, 64, 64);
            // white frame and cover
            glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(id + 1));
            glBindTexture(0, t_frame);
            int light = 31 - ((abs_a * 3 + abs_r * 2) >> 8);
            glColor3b(light * 8, light * 8, light * 8);
            card_quad(cx, cy, cz, ml + 4, ma + 4, angle, 3, 128, 128);
            if (!ready) continue;
            glBindTexture(0, v->tex);
            card_quad(cx, cy, cz, ml, ma, angle, 0, width, alt);
        }
        flat();
        // favorite heart on the corner of the center cover
        int near = clamp(256 - abs(pos - (center << 8)) * 4, 0, 256);
        if (focus && games[focus->game]->favorite && near > 32 && !exit_step) {
            int m = 13 * near >> 8, x = 128 + focus->info.width / 2 - 2, y = CY - focus->info.alt / 2 + 3;
            glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(50));
            glColor(0x7FFF);
            glBindTexture(0, t_disc);
            quad2d(x - m, y - m, x + m, y + m, P(90), 0, 0, 32, 32);
            glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(51));
            glColor(RGB15(29, 8, 11));
            glBindTexture(0, t_heart);
            m = m * 3 / 4;
            quad2d(x - m, y - m, x + m, y + m, P(91), 0, 0, 32, 32);
        }
    }
    flat();
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(52));
    glColor(hsv(h, 170, 75));
    glBindTexture(0, t_title);
    quad2d(0, 150, 256, 192, P(92), 0, 0, 256, 42);
    glFlush(GL_TRANS_MANUALSORT);
}
