// Cover art game menu. Bottom screen: touch list; top screen: carousel.
#include "menu.h"
#include "sounds.h"
#include "music_left_bin.h"
#include "music_right_bin.h"
#include <fat.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define HEADER_H    26     // header height
#define FOOTER_H  24
#define ROW_H   36
#define AREA    (192 - HEADER_H - FOOTER_H)

// Touch scrolling, in 1/16 of a pixel per frame.
#define FLING_MIN  32    // a slower release does not keep scrolling
#define FLING_MAX  160
#define BUMP       96    // D-pad pressed against an end of the list

static u16 *px_screen;
static Surface screen, area;            // scrollable clip of the list
static u16 *vram_bottom;
static bool upload_bottom;

static int *order, n_order;        // indices into games[] for the current filter
static int sel, pos, scroll;      // pos in 1/256 of a game, scroll in 1/16 of a pixel
static int vel;                    // scroll speed left after the finger is lifted
static bool snap;                  // jump to the selection without animating
enum { TAB_ALL, TAB_FAVORITES, TAB_EMULATORS, TABS };
static int tab;                    // which list is shown
static bool follow_selection = true;
static const char *notice[4];       // message box open if notice[0]
static bool notice_can_continue;
static int tab_x[TABS + 1];       // x where each tab starts, and where the last one ends

// Input is read in vblank so no tap is lost while a cover loads.
static volatile u32 e_down, e_repeat, e_up, e_held;
static volatile int touch_px, touch_py;
static volatile int touch_vel;     // how fast the finger moves the list
static volatile u32 frames;

static void on_vblank(void)
{
    static int trail[4], n_trail;  // last heights of the finger
    frames++;
    scanKeys();
    e_down |= keysDown();
    e_repeat |= keysDownRepeat();
    e_up |= keysUp();
    e_held = keysHeld();
    if (e_held & KEY_TOUCH) {
        touchPosition t;
        touchRead(&t);
        if (keysDown() & KEY_TOUCH) n_trail = 0;
        if (t.px || t.py) {
            touch_px = t.px; touch_py = t.py;
            if (n_trail == 4) memmove(trail, trail + 1, --n_trail * sizeof *trail);
            trail[n_trail++] = t.py;
            touch_vel = n_trail > 1 ? (trail[0] - t.py) * 16 / (n_trail - 1) : 0;
        }
    }
}

static void play_sound(int id)
{
    soundPlaySample(sounds[id].data, SoundFormat_16Bit, sounds[id].bytes, SOUND_RATE, 127, 64, false, 0);
}

#define MUSIC_RATE 22050    // same as tools/gen_music.py
#define MUSIC_VOLUME 100     // out of 127; the sound effects stay on top

static int music[2];

// IMA ADPCM looped by the hardware, one channel per speaker. The loop starts
// right after the 4 byte header (loop point 1, in words), and the length given
// does not include it.
static void start_music(void)
{
    music[0] = soundPlaySample(music_left_bin, SoundFormat_ADPCM, music_left_bin_size - 4,
                               MUSIC_RATE, MUSIC_VOLUME, 0, true, 1);
    music[1] = soundPlaySample(music_right_bin, SoundFormat_ADPCM, music_right_bin_size - 4,
                               MUSIC_RATE, MUSIC_VOLUME, 127, true, 1);
}

static void stop_music(void)
{
    for (int i = 0; i < 2; i++) soundKill(music[i]);
}

static void read_input(u32 *down, u32 *rep, u32 *released, u32 *held)
{
    int ime = enterCriticalSection();
    *down = e_down; *rep = e_repeat; *released = e_up; *held = e_held;
    e_down = e_repeat = e_up = 0;
    leaveCriticalSection(ime);
}

static void present(void)          // end of frame
{
    if (upload_bottom) DC_FlushRange(px_screen, 256 * 192 * 2);
    swiWaitForVBlank();
    carousel_vblank();
    if (upload_bottom) dmaCopyWords(3, px_screen, vram_bottom, 256 * 192 * 2);
    upload_bottom = false;
}

// Colors of the bottom screen. They follow the carousel in steps (see main),
// because every step means drawing the rows again.
static int th_h = 150, th_s = 60, th_gen = 1;
static u16 paper(void) { return hsv(th_h, th_s / 11, 255); }
static u16 ink(void) { return hsv(th_h, th_s, 65); }
static u16 soft(void) { return hsv(th_h, th_s * 2 / 3, 130); }
static u16 strong(void)              // darken until white text is readable
{
    int h = th_h, s = th_s, v = 200;
    for (;; v -= 8) {
        u16 c = hsv(h, s * 9 / 8, v);
        int light = (c & 31) * 3 + ((c >> 5) & 31) * 6 + ((c >> 10) & 31);
        if (light < 135 || v < 90) return c;
    }
}
#define WHITE 0xFFFF
#define PINK   (RGB15(29, 8, 11) | BIT(15))

static void center_text8(const Font *f, int y, const char *s, u16 color)
{
    draw_text8(&screen, f, (256 - text_width8(f, s)) / 2, y, s, color);
}

static void message_screen(const char *t, const char *line1, const char *line2, const char *line3)
{
    fill_rect(&screen, 0, 0, 256, 192, paper());
    center_text8(&font_large, 52, t, ink());
    if (line1) center_text8(&font_small, 86, line1, soft());
    if (line2) center_text8(&font_small, 101, line2, soft());
    if (line3) center_text8(&font_small, 116, line3, soft());
    upload_bottom = true;
}

static void progress(int found)
{
    static int last = -100;
    if (found && found - last < 5 && found > last) return;
    last = found;
    char s[40];
    if (found == 1) strcpy(s, S_ONE_GAME);
    else sprintf(s, S_N_GAMES, found);
    message_screen(S_READING, s, NULL, NULL);
    carousel_frame(0, false, 0);
    present();
}

static bool covers_progress(int done, int total)
{
    u32 down, r, s, p;
    read_input(&down, &r, &s, &p);
    if (down & KEY_B) return false;
    char t[40];
    sprintf(t, S_COVERS_COUNT, done + 1, total);
    message_screen(S_COVERS, t, NULL, S_COVERS_HINT);
    fill_round_rect(&screen, 48, 106, 160, 8, 4, blend(paper(), soft(), 8));
    fill_round_rect(&screen, 48, 106, 8 + 152 * done / total, 8, 4, strong());
    carousel_frame(0, false, 0);
    present();
    return true;
}

// A-Z strip: only the letters the list has, centered beside the rows. It is off for the emulators: they are not alphabetical.
#define LETTERS 27      // 'a'..'z', then '*' for all that is not a latin letter
#define STRIP_X 244
#define STRIP_W 12
#define CELL    7                  // height of each letter
static int letter_key[LETTERS];    // letters in the list, in order
static int letter_start[LETTERS];  // first entry of each one
static int n_letters;              // 0: no strip
static bool strip_changed;

static int letter_of(const Game *j)
{
    int k = library_initial(j);
    return k == 0xFFFF ? LETTERS - 1 : k - 'a';
}

static void build_letters(void)
{
    strip_changed = true;
    n_letters = 0;
    if (tab == TAB_EMULATORS) return;
    for (int i = 0; i < n_order; i++) {
        int k = letter_of(games[order[i]]);
        if (!n_letters || letter_key[n_letters - 1] != k) {
            letter_key[n_letters] = k;
            letter_start[n_letters++] = i;
        }
    }
    if (n_letters < 2) n_letters = 0;
}

// Height the letters take in the list area: a fixed spacing while they fit,
// squeezed after that.
static int letters_height(void) { return n_letters * CELL < AREA ? n_letters * CELL : AREA; }

static void apply_filter(int keep)     // keep: index into games[] to stay selected
{
    n_order = 0;
    sel = 0;
    for (int i = 0; i < n_games; i++) {
        if (tab == TAB_FAVORITES && !games[i]->favorite) continue;
        if (tab == TAB_ALL && games[i]->system) continue;
        if (tab == TAB_EMULATORS && !games[i]->system) continue;
        order[n_order++] = i;
    }
    for (int i = 0; i < n_order; i++) if (order[i] == keep) sel = i;
    build_letters();
    pos = sel << 8;
    follow_selection = true;
    carousel_list(order, n_order);
    carousel_title(n_order ? games[order[sel]] : NULL);
}

static int draw_button(int x, const char *key, const char *name, bool measure_only)
{
    int lt = 15, ln = text_width8(&font_small, name);
    if (!measure_only) {
        fill_round_rect(&screen, x, 192 - 19, lt, 15, 7, soft());
        draw_text8(&screen, &font_small, x + (lt - text_width8(&font_small, key)) / 2, 192 - 20, key, WHITE);
        draw_text8(&screen, &font_small, x + lt + 4, 192 - 20, name, ink());
    }
    return lt + 4 + ln;
}

static bool emulator_selected(void) { return n_order && games[order[sel]]->system; }

static void draw_footer(void)
{
    const char *const labels[2] = {emulator_selected() ? S_OPEN : S_PLAY, S_FAVORITE};
    static const char *const keys[2] = {"A", "Y"};
    fill_rect(&screen, 0, 192 - FOOTER_H, 256, FOOTER_H, paper());
    int total = 0;
    for (int i = 0; i < 2; i++) total += draw_button(0, keys[i], labels[i], true);
    int gap = (256 - total) / 3, x = gap;
    for (int i = 0; i < 2; i++) x += draw_button(x, keys[i], labels[i], false) + gap;
    char s[16];
    time_t t = time(NULL);
    struct tm *h = localtime(&t);
    sprintf(s, "%02d:%02d", h->tm_hour, h->tm_min);
    draw_text8(&screen, &font_small, 6, 192 - 20, s, ink());
}

static int draw_tab(int x, const char *name, bool active)
{
    int l = text_width8(&font_small, name) + 12;
    if (active) fill_round_rect(&screen, x, 5, l, 17, 8, strong());
    draw_text8(&screen, &font_small, x + 6, 5, name, active ? WHITE : soft());
    return l;
}

static void draw_header(void)
{
    fill_rect(&screen, 0, 0, 256, HEADER_H, paper());
    static const char *const names[TABS] = {S_ALL, S_FAVORITES, S_EMULATORS};
    char s[16];
    int x = 4;
    for (int i = 0; i < TABS; i++) {
        tab_x[i] = x;
        x += draw_tab(x, names[i], i == tab);
    }
    tab_x[TABS] = x;
    if (n_order) {
        sprintf(s, "%d/%d", sel + 1, n_order);
        draw_text8(&screen, &font_small, 248 - text_width8(&font_small, s), 5, s, soft());
    }
}

// Each visible row is drawn once into its own buffer and then only copied,
// so scrolling does not draw text and icons again.
#define ROWS 6      // more than fit on the screen, so i % ROWS never collides
typedef struct { int game, theme; bool selected, favorite; u16 *px; } Row;
static Row rows[ROWS];
static bool redraw_all = true;   // the buffers or the screen are out of date
static bool stale;               // something still shows the previous colors
static int restyle;              // how many parts may change color this frame

static void draw_row(Surface *t, const Game *j, bool s)
{
    fill_rect(t, 0, 0, 256, ROW_H, paper());
    if (s) fill_round_rect(t, 6, 1, 238, ROW_H - 2, 9, strong());
    icon(t, 11, 2, 1, j);
    int width = j->favorite ? 170 : 188;
    if (j->maker[0]) {
        draw_text(t, &font_medium, 50, 1, j->title, width, s ? WHITE : ink());
        draw_text(t, &font_small, 50, 17, j->maker, width, s ? paper() : soft());
    } else
        draw_text(t, &font_medium, 50, 9, j->title, width, s ? WHITE : ink());
    if (j->favorite) {
        if (s) fill_round_rect(t, 222, 10, 17, 17, 8, WHITE);
        draw_mask(t, 225, 13, 12, 12, px_heart, PINK);
    }
}

// True if a part drawn with colors `theme` has to be drawn again now. A change
// of colors alone is spread over several frames.
static bool recolor(int theme)
{
    if (theme == th_gen) return false;
    if (restyle > 0) { restyle--; return true; }
    stale = true;
    return false;
}

// 3x5 pixel letters, one octal digit per row: A to Z, then '*'.
static const u16 tiny[LETTERS] = {
    025755, 065656, 034443, 065556, 074647, 074644, 034553, 055755, 072227, 011152, 055655, 044447, 057755, 065555,
    025552, 065644, 025573, 065655, 034216, 072222, 055557, 055552, 055775, 055255, 055222, 071247, 052725};

static void draw_strip(void)
{
    static u16 px[STRIP_W * AREA];
    static int s_theme, s_cur;
    int cur = n_order ? letter_of(games[order[sel]]) : -1;
    Surface t = {px, STRIP_W, AREA, STRIP_W};
    if (strip_changed || s_theme != th_gen || s_cur != cur) {
        strip_changed = false; s_theme = th_gen; s_cur = cur;
        fill_rect(&t, 0, 0, STRIP_W, AREA, paper());
        int h = letters_height(), top = (AREA - h) / 2;
        bool skip = n_letters * CELL > AREA;   // too tight for every letter: label every other one
        for (int i = 0; i < n_letters; i++) {
            int cy = top + (2 * i + 1) * h / (2 * n_letters), k = letter_key[i];
            bool on = k == cur;
            if (on) fill_round_rect(&t, 0, cy - 3, STRIP_W, CELL, 3, strong());
            if (skip && (i & 1) && !on) { fill_rect(&t, 5, cy, 2, 1, soft()); continue; }
            u16 color = on ? WHITE : soft();
            for (int r = 0; r < 5; r++)
                for (int c = 0; c < 3; c++)
                    if ((tiny[k] >> (3 * (4 - r) + (2 - c))) & 1) fill_rect(&t, 4 + c, cy - 2 + r, 1, 1, color);
        }
    }
    for (int y = 0; y < AREA; y++) memcpy(area.px + y * 256 + STRIP_X, px + y * STRIP_W, STRIP_W * 2);
}

static void draw_list(void)
{
    int r = scroll >> 4, bottom = 0;    // r < 0: pulled down past the first game
    if (r < 0) fill_rect(&area, 0, 0, 256, -r, paper());
    for (int i = r > 0 ? r / ROW_H : 0; i < n_order; i++) {
        int y = i * ROW_H - r;
        if (y >= AREA) break;
        Row *row = &rows[i % ROWS];
        const Game *j = games[order[i]];
        bool s = i == sel;
        if (redraw_all || row->game != order[i] || row->selected != s || row->favorite != j->favorite ||
            recolor(row->theme)) {
            Surface t = {row->px, 256, ROW_H, 256};
            draw_row(&t, j, s);
            row->game = order[i]; row->selected = s; row->favorite = j->favorite; row->theme = th_gen;
        }
        int from = y < 0 ? -y : 0, to = y + ROW_H > AREA ? AREA - y : ROW_H;
        memcpy(area.px + (y + from) * 256, row->px + from * 256, (to - from) * 256 * 2);
        bottom = y + to;
    }
    if (bottom < AREA) fill_rect(&area, 0, bottom, 256, AREA - bottom, paper());
    if (n_letters) draw_strip();
    else if (n_order * ROW_H > AREA) {
        int total = n_order * ROW_H, alt = AREA * AREA / total;
        if (alt < 14) alt = 14;
        int y = r * (AREA - alt) / (total - AREA);
        y = y < 0 ? 0 : y > AREA - alt ? AREA - alt : y;
        fill_round_rect(&area, 249, y, 4, alt, 2, soft());
    }
    if (!n_order) {
        static const char *const empty[TABS] = {S_NO_GAMES, S_NO_FAVORITES, S_NO_EMULATORS};
        static const char *const hints[TABS] = {S_NO_GAMES_HINT, S_NO_FAVORITES_HINT, S_NO_EMULATORS_HINT};
        center_text8(&font_medium, HEADER_H + 46, empty[tab], ink());
        center_text8(&font_small, HEADER_H + 66, hints[tab], soft());
    }
}

// Header and footer are only drawn when what they show changes.
static void draw_menu(int minute)
{
    static int h_sel, h_n, f_minute, h_theme, f_theme;
    static int h_tab, f_emulator;
    stale = false;
    restyle = 1;
    draw_list();
    if (redraw_all || h_sel != sel || h_n != n_order || h_tab != tab || recolor(h_theme)) {
        draw_header();
        h_sel = sel; h_n = n_order; h_tab = tab; h_theme = th_gen;
    }
    if (redraw_all || f_emulator != emulator_selected() || f_minute != minute || recolor(f_theme)) {
        draw_footer(); f_theme = th_gen; f_emulator = emulator_selected(); f_minute = minute;
    }
    redraw_all = false;
}

static void draw_notice(void)
{
    u16 *p = px_screen;
    for (int i = 0; i < 256 * 192; i++) p[i] = blend(p[i], ink(), 16);
    fill_round_rect(&screen, 14, 34, 228, 124, 12, WHITE);
    center_text8(&font_medium, 42, notice[0], ink());
    for (int i = 1; i < 4; i++)
        if (notice[i]) center_text8(&font_small, 48 + i * 16, notice[i], soft());
    const char *b = notice_can_continue ? S_BUTTONS_CONTINUE : S_BUTTON_OK;
    int l = text_width8(&font_small, b) + 24;
    fill_round_rect(&screen, (256 - l) / 2, 130, l, 19, 9, strong());
    center_text8(&font_small, 131, b, WHITE);
}

static void show_notice(const char *t, const char *a, const char *b, const char *c, bool continua)
{
    notice[0] = t; notice[1] = a; notice[2] = b; notice[3] = c;
    notice_can_continue = continua;
}

static void show_launch_error(LaunchError e)
{
    switch (e) {
        case LOADER_MISSING:
            show_notice(S_LOADER_T, S_LOADER_1, S_LOADER_2, NULL, false);
            break;
        case ENCRYPTED:
            show_notice(S_ENCRYPTED_T, S_ENCRYPTED_1, S_ENCRYPTED_2, S_ENCRYPTED_3, true);
            break;
        case PATH_TOO_LONG:
            show_notice(S_NAME_T, S_NAME_1, S_NAME_2, NULL, false);
            break;
        default:
            show_notice(S_READ_T, S_READ_1, S_READ_2, NULL, false);
    }
}

static bool launch(bool force)      // only returns if the game cannot be launched
{
    const Game *j = games[order[sel]];
    LaunchError e = launch_check(j);
    if (e == LAUNCH_OK || (e == ENCRYPTED && force)) e = launch_prepare(j);
    if (e != LAUNCH_OK) { show_launch_error(e); return false; }
    library_save_last(j->path);
    stop_music();
    play_sound(SFX_LAUNCH);
    for (int i = 1; i <= 32; i++) {
        carousel_frame(sel << 8, true, i);
        present();
        setBrightness(3, i / 2);    // fade both screens to white
    }
    launch_run();
}

// One frame of the list moving with no finger on it.
static void coast(int max)
{
    int edge = scroll < 0 ? 0 : scroll > max ? max : scroll;
    if (scroll == edge) {
        scroll += vel;
        if ((scroll < 0 || scroll > max) && abs(vel) >= FLING_MIN) play_sound(SFX_BUMP);
        vel = vel * 15 / 16;                 // friction
        if (abs(vel) < 8) vel = 0;
        return;
    }
    // past an end: the spring brakes what is left of the movement and pulls back
    vel = vel * 5 / 8;
    if ((edge > scroll) == (vel > 0)) vel = 0;
    scroll += vel;
    int d = edge - scroll;
    scroll += d / 6 + (d > 0 ? 1 : -1);
}

static void reload(bool rescan)
{
    char *last = malloc(520);
    last[0] = 0;
    if (rescan && n_order) strcpy(last, games[order[sel]]->path);
    else library_read_last(last, 520);
    n_order = 0;
    carousel_list(NULL, 0);
    carousel_title(NULL);
    redraw_all = true;
    progress(0);
    library_load(rescan, progress);
    covers_index();
    covers_prepare(covers_progress, rescan);
    int m = -1;
    for (int i = 0; i < n_games; i++) if (!strcmp(games[i]->path, last)) m = i;
    free(last);
    tab = m >= 0 && games[m]->system ? TAB_EMULATORS : TAB_ALL;
    apply_filter(m);
    snap = true;
}

int main(void)
{
    defaultExceptionHandler();
    lcdMainOnTop();
    carousel_init();
    keysSetRepeat(18, 5);
    irqSet(IRQ_VBLANK, on_vblank);
    videoSetModeSub(MODE_5_2D);
    vramSetBankC(VRAM_C_SUB_BG_0x06200000);
    vram_bottom = bgGetGfxPtr(bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0));
    px_screen = memalign(32, 256 * 192 * 2);
    order = malloc(MAX_GAMES * sizeof *order);
    for (int i = 0; i < ROWS; i++) rows[i].px = memalign(32, 256 * ROW_H * 2);
    screen = (Surface){px_screen, 256, 192, 256};
    area = (Surface){px_screen + HEADER_H * 256, 256, AREA, 256};

    if (!fatInitDefault()) {
        message_screen(S_SD_T, S_SD_1, S_SD_2, NULL);
        while (1) { carousel_frame(0, false, 0); present(); }
    }
    reload(false);
    start_music();

    bool dirty = true, dragging = false, touched_list = false, on_strip = false, caught = false;
    u32 last_frame = 0, last_tick = 0;
    int touch_y0 = 0, touch_scroll0 = 0, touch_x = 0, touch_y = 0, minute = -1, theme_wait = 0;

    while (1) {
        u32 down, rep, released, held;
        read_input(&down, &rep, &released, &held);
        int sel_antes = sel, scroll_max = n_order * ROW_H > AREA ? (n_order * ROW_H - AREA) << 4 : 0;
        bool play = false, fav_pressed = false, shot = false;
        int new_tab = -1;

        if (down & KEY_TOUCH) {
            touch_x = touch_px; touch_y = touch_y0 = touch_py;
            touched_list = !notice[0] && touch_y >= HEADER_H && touch_y < 192 - FOOTER_H;
            on_strip = touched_list && n_letters && touch_x >= STRIP_X - 6;
            if (on_strip) touched_list = false;
            caught = touched_list && vel;      // this touch only stops the list
            vel = 0;
            // undo the resistance, in case the list is caught past an end
            touch_scroll0 = scroll < 0 ? scroll * 3 : scroll > scroll_max ? scroll_max + (scroll - scroll_max) * 3 : scroll;
            dragging = false;
        } else if (held & KEY_TOUCH) {
            touch_x = touch_px; touch_y = touch_py;
            if (touched_list && abs(touch_y - touch_y0) > 5) dragging = true;
            if (dragging) {
                follow_selection = false;
                int to = touch_scroll0 + (touch_y0 - touch_y) * 16;
                // past an end the list follows only a third of the finger
                scroll = to < 0 ? to / 3 : to > scroll_max ? scroll_max + (to - scroll_max) / 3 : to;
                dirty = true;
            }
        }
        bool tap = (released & KEY_TOUCH) && !dragging;
        if ((released & KEY_TOUCH) && dragging) {
            int v = touch_vel;
            vel = abs(v) < FLING_MIN ? 0 : v > FLING_MAX ? FLING_MAX : v < -FLING_MAX ? -FLING_MAX : v;
        }

        if (notice[0]) {
            bool go_back = (down & KEY_B) || (!notice_can_continue && (down & KEY_A)) ||
                         (tap && (!notice_can_continue || touch_x < 100));
            bool proceed = notice_can_continue && ((down & KEY_A) || (tap && touch_x >= 100));
            if (go_back || proceed) { notice[0] = NULL; dirty = true; }
            if (proceed) launch(true);
        } else if (!n_games) {
            if (down & (KEY_A | KEY_SELECT)) reload(true);
        } else {
            if (n_order) {
                if (rep & KEY_DOWN) sel++;
                if (rep & KEY_UP) sel--;
                if (on_strip && (held & KEY_TOUCH)) {   // slide on the A-Z strip
                    int h = letters_height(), l = (touch_y - HEADER_H - (AREA - h) / 2) * n_letters / h;
                    sel = letter_start[l < 0 ? 0 : l >= n_letters ? n_letters - 1 : l];
                }
                if (tab == TAB_EMULATORS) {     // no letters here: one by one
                    if (rep & KEY_RIGHT) sel++;
                    if (rep & KEY_LEFT) sel--;
                } else if (down & (KEY_LEFT | KEY_RIGHT)) {   // jump to the previous/next initial letter
                    int g = library_initial(games[order[sel]]);
                    if (down & KEY_RIGHT) {
                        while (sel < n_order - 1 && library_initial(games[order[sel]]) == g) sel++;
                    } else {
                        while (sel > 0 && library_initial(games[order[sel]]) == g) sel--;
                        // land on the first game of that previous group
                        int g2 = library_initial(games[order[sel]]);
                        while (sel > 0 && library_initial(games[order[sel - 1]]) == g2) sel--;
                    }
                }
                if (sel < 0) sel = 0;
                if (sel >= n_order) sel = n_order - 1;
                // pressed against an end: bump into it, or bring the view back to it
                int push = (down & (KEY_UP | KEY_LEFT)) && sel_antes == 0 ? -1 :
                           (down & (KEY_DOWN | KEY_RIGHT)) && sel_antes == n_order - 1 ? 1 : 0;
                if (push) {
                    follow_selection = scroll != (push < 0 ? 0 : scroll_max);
                    if (!follow_selection) vel = push * BUMP;
                }
                if (tap && touched_list && !caught) {
                    int y = (scroll >> 4) + touch_y - HEADER_H, i = y / ROW_H;
                    if (y >= 0 && i < n_order) { if (i == sel) play = true; else sel = i; }
                }
            }
            if (tap && touch_y0 < HEADER_H && touch_x >= tab_x[0] && touch_x < tab_x[TABS])
                for (int i = 0; i < TABS; i++)
                    if (touch_x >= tab_x[i] && touch_x < tab_x[i + 1] && i != tab) { new_tab = i; break; }
            if (tap && touch_y0 >= 192 - FOOTER_H) {
                if (touch_x >= 128) fav_pressed = true;
                else if (touch_x >= 40) play = true;
                else shot = true;                        // the clock
            }
            if (down & KEY_A) play = true;
            if (down & KEY_Y) fav_pressed = true;
            if (down & KEY_L) new_tab = (tab + TABS - 1) % TABS;
            if (down & KEY_R) new_tab = (tab + 1) % TABS;
            if (down & KEY_SELECT) { reload(true); dirty = true; continue; }
            if ((down & KEY_START) && n_order > 1) {   // random game from the current list
                static bool seeded;
                if (!seeded) { srand(time(NULL) ^ (touch_x << 8) ^ sel); seeded = true; }
                int r = rand() % (n_order - 1);
                sel = r >= sel ? r + 1 : r;            // never the one already selected
            }
            if (new_tab >= 0) {
                int m = n_order ? order[sel] : -1;
                tab = new_tab;
                apply_filter(m);
                sel_antes = sel;
                play_sound(SFX_TAB);
                dirty = true;
            } else if (fav_pressed && n_order) {
                Game *j = games[order[sel]];
                j->favorite = !j->favorite;
                play_sound(j->favorite ? SFX_FAV_ON : SFX_FAV_OFF);
                library_save_favorites();
                if (tab == TAB_FAVORITES) {
                    int neighbor = sel + 1 < n_order ? order[sel + 1] : sel ? order[sel - 1] : -1;
                    apply_filter(neighbor);
                    sel_antes = sel;
                }
                dirty = true;
            } else if (play && n_order) {
                launch(false);
                dirty = true;
            }
        }
        if (sel != sel_antes) {
            follow_selection = true;
            if (frames - last_tick >= 5) {   // fast scrolling does not turn into a buzz
                play_sound(SFX_MOVE);
                last_tick = frames;
            }
            carousel_title(games[order[sel]]);
            dirty = true;
        }

        // animations
        int remaining = (sel << 8) - pos;
        if (abs(remaining) > 6 * 256) pos = (sel << 8) - (remaining > 0 ? 6 : -6) * 256, remaining = (sel << 8) - pos;
        if (abs(remaining) < 6) pos = sel << 8; else pos += remaining / 5 + (remaining > 0 ? 1 : -1);
        scroll_max = n_order * ROW_H > AREA ? (n_order * ROW_H - AREA) << 4 : 0;
        int elapsed = frames - last_frame;   // same speed if a frame runs late
        last_frame += elapsed;
        if (follow_selection) {
            vel = 0;
            int target = (sel * ROW_H + ROW_H / 2 - AREA / 2) << 4;
            if (target > scroll_max) target = scroll_max;
            if (target < 0) target = 0;
            int d = target - scroll;
            if (snap || abs(d) < 8) { if (d) dirty = true; scroll = target; }
            else { scroll += d / 4 + (d > 0 ? 1 : -1); dirty = true; }
            snap = false;
        } else if (!((held & KEY_TOUCH) && touched_list)) {
            for (int i = 0; i < elapsed && i < 4 && (vel || scroll < 0 || scroll > scroll_max); i++) {
                coast(scroll_max);
                dirty = true;
            }
        }

        carousel_frame(pos, abs(remaining) < 420, 0);

        int h, s;
        carousel_color(&h, &s);
        if (theme_wait) theme_wait--;
        else if (!stale && (h >> 1 != th_h >> 1 || s >> 2 != th_s >> 2)) {
            th_h = h; th_s = s; th_gen++; theme_wait = 8; dirty = true;
        }
        int m = time(NULL) / 60;
        if (m != minute) { minute = m; dirty = true; }
        if (dirty) {
            if (notice[0]) redraw_all = true; // the box darkens what is below it
            if (n_games) draw_menu(minute);
            else message_screen(S_EMPTY_T, S_EMPTY_1, S_EMPTY_2, S_EMPTY_3);
            if (notice[0]) { draw_notice(); redraw_all = true; }
            upload_bottom = true;
            dirty = n_games && stale; // finish changing colors
        }
        present();
        if (shot)     // after present, so both screens are up to date
            play_sound(screenshot_save(px_screen, vram_bottom) ? SFX_FAV_ON : SFX_BUMP);
    }
}
