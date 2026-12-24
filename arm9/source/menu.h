#pragma once
#include <nds.h>
#include <stdbool.h>
#include "assets.h"

#define DIR_MENU   "/_menu"
#define DIR_CACHE  "/_menu/cache"
#define DIR_COVERS  "/covers"
#define DIR_PICO   "/_pico"
#define MAX_GAMES    600

// Emulators live in /emu/<folder>/; 0 is a DS game.
enum { SYS_DS, SYS_NES, SYS_GB, SYS_GBA, SYSTEMS };

// ---------- library.c ----------
typedef struct {
    char *path;        // UTF-8, from the card root
    u16  title[64];      // UTF-16, one line
    u16  maker[40];
    char code[5];
    bool favorite, has_icon;
    u8   system;         // SYS_*; an emulator has the console as title and itself as maker
    u16  palette[16];
    u8   icon[512];      // 32x32, 4 bpp, 8x8 blocks
} Game;

extern Game **games;      // DS games by title, then emulators by console
extern int n_games;
void library_load(bool rescan, void (*progress)(int found));
void library_save_favorites(void);
void library_save_last(const char *path);
int library_initial(const Game *j);
bool library_read_last(char *dest, int size);
int  utf8_to_utf16(const char *s, u16 *d, int max);
u32  hash_string(const char *s);

// ---------- covers.c ----------
#define COVER_W 128
#define COVER_H 115
typedef enum { COVER_OK, COVER_MISSING, COVER_BAD } CoverState;
typedef struct { u16 width, alt; u8 hue, sat; CoverState state; } CoverInfo;
void covers_index(void);
// verify: also compare the date of every cover (slow, used on rescan).
void covers_prepare(bool (*progress)(int done, int total), bool verify);
// Fills px (128x128 RGB555 + alpha bit). Draws a placeholder if there is no cover.
// Without may_read, returns false instead of reading a cover from the card.
bool cover_load(const Game *j, u16 *px, CoverInfo *info, bool may_read);

// ---------- draw.arm.c (screens in memory, RGB555) ----------
typedef struct { u16 *px; int width, alt, stride; } Surface;
u16  blend(u16 a, u16 b, int f);                 // f from 0 (a) to 32 (b)
u16  hsv(int hue, int s, int v);                 // 0..255 each
void fill_rect(Surface *t, int x, int y, int l, int a, u16 color);
void fill_round_rect(Surface *t, int x, int y, int l, int a, int radius, u16 color);
void draw_mask(Surface *t, int x, int y, int l, int a, const u8 *m, u16 color);
void icon(Surface *t, int x, int y, int scale, const Game *j);
int  text_width(const Font *f, const u16 *s);
int  draw_text(Surface *t, const Font *f, int x, int y, const u16 *s, int max, u16 color);
int  draw_text8(Surface *t, const Font *f, int x, int y, const char *s, u16 color);
int  text_width8(const Font *f, const char *s);
const Glyph *find_glyph(const Font *f, u16 c);
bool font_covers(const Font *f, const u16 *s);
int  truncate_text(const Font *f, const u16 *s, int max, u16 *d, int maxd);

// ---------- carousel.c (top screen, 3D) ----------
void carousel_init(void);
void carousel_list(const int *order, int n);
void carousel_frame(int pos, bool still, int exit_step); // pos: index * 256
void carousel_vblank(void);
void carousel_title(const Game *j);
void carousel_color(int *hue, int *sat);

// ---------- screenshot.c ----------
// bottom: what the bottom screen is showing; vram_bottom: where it is shown from.
bool screenshot_save(const u16 *bottom, u16 *vram_bottom);

// ---------- launch.c ----------
typedef enum { LAUNCH_OK, LOADER_MISSING, ENCRYPTED, UNREADABLE, PATH_TOO_LONG } LaunchError;
LaunchError launch_check(const Game *j);
LaunchError launch_prepare(const Game *j);            // loads the loader into memory
void launch_run(void) __attribute__((noreturn));
