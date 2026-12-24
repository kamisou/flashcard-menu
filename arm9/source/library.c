// Finds the games on the card and reads the title and icon of each one.
#include "menu.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define INDEX_FILE    DIR_MENU "/library.bin"
#define FAVORITES_FILE DIR_MENU "/favorites.txt"
#define LAST_FILE    DIR_MENU "/last.txt"
#define MAGIC        0x31424C4D  // "MLB1"
#define MAX_DEPTH     5

Game **games;
int n_games;
static Game **old_games;
static int n_old;

int utf8_to_utf16(const char *s, u16 *d, int max)
{
    int n = 0;
    const u8 *p = (const u8 *)s;
    while (*p && n < max - 1) {
        u32 c = *p++;
        int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        if (extra) c &= 0x3F >> extra;
        while (extra-- && (*p & 0xC0) == 0x80) c = (c << 6) | (*p++ & 0x3F);
        d[n++] = c > 0xFFFF ? '?' : c;
    }
    d[n] = 0;
    return n;
}

u32 hash_string(const char *s)
{
    u32 h = 2166136261u;
    for (; *s; s++) h = (h ^ (u8)*s) * 16777619u;
    return h;
}

// Base lowercase letter, to sort ignoring accents.
static u16 base(u16 c)
{
    static const char accents[] = "aaaaaaaceeeeiiiidnooooo*ouuuuypsaaaaaaaceeeeiiiidnooooo*ouuuuypy";
    if (c >= 'A' && c <= 'Z') return c + 32;
    if (c >= 0xC0 && c <= 0xFF) return accents[c - 0xC0];
    return c;
}

// Initial-letter group: 'a'..'z', or 0xFFFF for everything else (digits, symbols, other scripts).
// The sort goes by group first, so each one is a contiguous run in the list.
int library_initial(const Game *j)
{
    if (j->system) return 0xFFFF; // after the DS games, outside the alphabet
    u16 c = base(j->title[0]);
    return c >= 'a' && c <= 'z' ? c : 0xFFFF;
}

static int compare(const void *a, const void *b)
{
    const Game *x = *(Game **)a, *y = *(Game **)b;
    if (x->system != y->system) return x->system - y->system;
    if (!x->system && library_initial(x) != library_initial(y))
        return library_initial(x) - library_initial(y);
    // emulators of one console share the title: the name is in maker
    const u16 *p = x->system ? x->maker : x->title, *q = y->system ? y->maker : y->title;
    while (*p && base(*p) == base(*q)) p++, q++;
    int d = (int)base(*p) - (int)base(*q);
    return d ? d : strcasecmp(x->path, y->path);
}

static void trim(u16 *s)
{
    int n = 0;
    while (s[n]) n++;
    while (n && s[n - 1] <= ' ') s[--n] = 0;
}

static void title_from_filename(Game *j)
{
    char name[128];
    const char *b = strrchr(j->path, '/');
    snprintf(name, sizeof name, "%s", b ? b + 1 : j->path);
    char *p = strrchr(name, '.');
    if (p) *p = 0;
    // drop tags like "(USA)" or "[!]" at the end
    for (p = name + 1; *p; p++)
        if ((*p == '(' || *p == '[') && p[-1] == ' ') { p[-1] = 0; break; }
    utf8_to_utf16(name, j->title, 64);
}

static bool read_rom(Game *j)
{
    static u8 header[512] ALIGN(32);
    static u8 banner[0x840] ALIGN(32);
    FILE *f = fopen(j->path, "rb");
    if (!f) return false;
    setvbuf(f, NULL, _IONBF, 0);
    bool ok = fread(header, 1, sizeof header, f) == sizeof header;
    if (ok) {
        memcpy(j->code, header + 0x0C, 4);
        for (int i = 0; i < 4; i++)
            if (j->code[i] < '0' || j->code[i] > 'Z') j->code[0] = 0;
        u32 pos = *(u32 *)(header + 0x68);
        if (pos >= 0x200 && fseek(f, pos, SEEK_SET) == 0 &&
            fread(banner, 1, sizeof banner, f) >= 0x440 && banner[0] >= 1 && banner[0] <= 3) {
            memcpy(j->icon, banner + 0x20, 512);
            memcpy(j->palette, banner + 0x220, 32);
            for (int i = 0; i < 512; i++) if (j->icon[i]) { j->has_icon = true; break; }
            // English title; the last line is the maker
            u16 rows[3][64] = {0};
            const u16 *t = (const u16 *)(banner + 0x340);
            int l = 0, c = 0;
            for (int i = 0; i < 128 && t[i]; i++) {
                if (t[i] == '\n') { if (l == 2) break; l++; c = 0; continue; }
                if (t[i] == '\r') continue;
                if (c < 63) rows[l][c++] = t[i];
            }
            while (l && !rows[l][0]) l--;
            int n = 0;
            for (int k = 0; k < (l ? l : 1); k++) {
                trim(rows[k]);
                if (k && n < 62) j->title[n++] = ' ';
                for (u16 *p = rows[k]; *p && n < 63; p++) j->title[n++] = *p;
            }
            j->title[n] = 0;
            trim(j->title);
            if (l) {
                trim(rows[l]);
                memcpy(j->maker, rows[l], 39 * 2);
                if (!font_covers(&font_small, j->maker)) j->maker[0] = 0;
            }
        }
    }
    fclose(f);
    if (!j->title[0] || !font_covers(&font_medium, j->title)) title_from_filename(j);
    return ok;
}

// The console becomes the title, and what was the title names the emulator.
static void set_system(Game *j, int system)
{
    static const char *const consoles[SYSTEMS] = {"", "NES", "Game Boy", "Game Boy Advance"};
    j->system = system;
    memset(j->maker, 0, sizeof j->maker);
    memcpy(j->maker, j->title, sizeof j->maker - 2);
    if (!font_covers(&font_small, j->maker)) {
        title_from_filename(j);
        memcpy(j->maker, j->title, sizeof j->maker - 2);
    }
    utf8_to_utf16(consoles[system], j->title, 64);
}

static Game *take_from_index(const char *path)
{
    for (int i = 0; i < n_old; i++)
        if (old_games[i] && !strcmp(old_games[i]->path, path)) {
            Game *j = old_games[i];
            old_games[i] = NULL;
            return j;
        }
    return NULL;
}

static bool folder_ignored(const char *n)
{
    static const char *const skipped[] = {"covers", "emu", "ttmenu", "moonshl2", "system", "System Volume Information"};
    if (n[0] == '_' || n[0] == '.' || n[0] == '$') return true;
    for (unsigned i = 0; i < sizeof skipped / sizeof *skipped; i++)
        if (!strcasecmp(n, skipped[i])) return true;
    return false;
}

static bool changed;

static void scan_folder(const char *folder, int depth, int system, void (*progress)(int))
{
    DIR *d = opendir(folder[0] ? folder : "/");
    if (!d) return;
    struct dirent *e;
    char *full_path = malloc(512);
    while (full_path && n_games < MAX_GAMES && (e = readdir(d))) {
        if (snprintf(full_path, 512, "%s/%s", folder, e->d_name) >= 512) continue;
        if (e->d_type == DT_DIR) {
            if (depth < MAX_DEPTH && !folder_ignored(e->d_name)) scan_folder(full_path, depth + 1, system, progress);
            continue;
        }
        const char *ext = strrchr(e->d_name, '.');
        if (!ext || strcasecmp(ext, ".nds") || e->d_name[0] == '.' || e->d_name[0] == '_') continue;
        if (!depth && !strcasecmp(e->d_name, "BOOT.NDS")) continue;
        Game *j = take_from_index(full_path);
        if (!j) {
            j = calloc(1, sizeof *j);
            if (!j) break;
            j->path = strdup(full_path);
            if (!j->path || !read_rom(j)) { free(j->path); free(j); continue; }
            if (system) set_system(j, system);
            changed = true;
        }
        games[n_games++] = j;
        progress(n_games);
    }
    free(full_path);
    closedir(d);
}

static void read_index(void)
{
    FILE *f = fopen(INDEX_FILE, "rb");
    if (!f) return;
    u32 header[3];
    if (fread(header, 4, 3, f) == 3 && header[0] == MAGIC && header[1] <= MAX_GAMES && header[2] == sizeof(Game))
        for (u32 i = 0; i < header[1]; i++) {
            u16 size;
            Game *j = malloc(sizeof *j);
            if (!j) break;
            if (fread(j, sizeof *j, 1, f) != 1 || fread(&size, 2, 1, f) != 1 || size >= 512 ||
                !(j->path = malloc(size + 1))) { free(j); break; }
            if (fread(j->path, 1, size, f) != size) { free(j->path); free(j); break; }
            j->path[size] = 0;
            j->favorite = false;
            old_games[n_old++] = j;
        }
    fclose(f);
}

static void save_index(void)
{
    FILE *f = fopen(INDEX_FILE, "wb");
    if (!f) return;
    u32 header[3] = {MAGIC, n_games, sizeof(Game)};
    bool ok = fwrite(header, 4, 3, f) == 3;
    for (int i = 0; ok && i < n_games; i++) {
        u16 size = strlen(games[i]->path);
        ok = fwrite(games[i], sizeof(Game), 1, f) == 1 && fwrite(&size, 2, 1, f) == 1 &&
             fwrite(games[i]->path, 1, size, f) == size;
    }
    if (fclose(f) || !ok) remove(INDEX_FILE);
}

static void read_favorites(void)
{
    FILE *f = fopen(FAVORITES_FILE, "r");
    if (!f) return;
    char *l = malloc(520);
    while (l && fgets(l, 520, f)) {
        l[strcspn(l, "\r\n")] = 0;
        for (int i = 0; i < n_games; i++)
            if (!strcmp(games[i]->path, l)) games[i]->favorite = true;
    }
    free(l);
    fclose(f);
}

void library_load(bool rescan, void (*progress)(int))
{
    mkdir(DIR_MENU, 0777);
    mkdir(DIR_CACHE, 0777);
    if (!games) games = malloc(MAX_GAMES * sizeof *games);
    for (int i = 0; i < n_games; i++) { free(games[i]->path); free(games[i]); }
    n_games = 0;
    old_games = calloc(MAX_GAMES, sizeof *old_games);
    n_old = 0;
    if (!games || !old_games) return;
    if (!rescan) read_index();
    changed = rescan;
    // emulators first, so a card full of games does not leave them out
    static const char *const emu[SYSTEMS] = {"", "/emu/nes", "/emu/gb", "/emu/gba"};
    for (int s = 1; s < SYSTEMS; s++) scan_folder(emu[s], MAX_DEPTH, s, progress); // no subfolders
    scan_folder("", 0, SYS_DS, progress);
    for (int i = 0; i < n_old; i++)
        if (old_games[i]) { free(old_games[i]->path); free(old_games[i]); changed = true; }
    free(old_games);
    old_games = NULL;
    qsort(games, n_games, sizeof *games, compare);
    if (changed) save_index();
    read_favorites();
}

void library_save_favorites(void)
{
    FILE *f = fopen(FAVORITES_FILE, "w");
    if (!f) return;
    for (int i = 0; i < n_games; i++)
        if (games[i]->favorite) fprintf(f, "%s\n", games[i]->path);
    fclose(f);
}

void library_save_last(const char *c)
{
    FILE *f = fopen(LAST_FILE, "w");
    if (!f) return;
    fprintf(f, "%s\n", c);
    fclose(f);
}

bool library_read_last(char *d, int size)
{
    FILE *f = fopen(LAST_FILE, "r");
    if (!f) return false;
    bool ok = fgets(d, size, f) != NULL;
    fclose(f);
    if (ok) d[strcspn(d, "\r\n")] = 0;
    return ok;
}
