// Saves both screens, one above the other, to a BMP on the card.
#include "menu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define DIR_SHOTS "/screenshots"

// The top screen only exists in the 3D hardware, so it is captured into VRAM.
// The textures fill the other banks: bank C, which holds the bottom screen, is
// borrowed, and that screen blinks like a shutter.
static void capture_top(u16 *dest, const u16 *bottom, u16 *vram_bottom)
{
    swiWaitForVBlank();
    vramSetBankC(VRAM_C_LCD);
    // enable, 256x192, into bank C, from the main screen
    REG_DISPCAPCNT = BIT(31) | (3 << 20) | (2 << 16);
    do swiWaitForVBlank(); while (REG_DISPCAPCNT & BIT(31));
    memcpy(dest, VRAM_C, 256 * 192 * 2);
    swiWaitForVBlank();
    vramSetBankC(VRAM_C_SUB_BG_0x06200000);
    dmaCopyWords(3, bottom, vram_bottom, 256 * 192 * 2);
}

static void put32(u8 *p, u32 v)
{
    for (int i = 0; i < 4; i++) p[i] = v >> (8 * i);
}

// 24 bit rows, from the last one up, as BMP stores them.
static bool write_screen(FILE *f, const u16 *px)
{
    u8 row[256 * 3];
    for (int y = 191; y >= 0; y--) {
        for (int x = 0; x < 256; x++) {
            u16 c = px[y * 256 + x];
            for (int i = 0; i < 3; i++) {                  // blue, green, red
                int v = (c >> (10 - 5 * i)) & 31;
                row[x * 3 + i] = (v << 3) | (v >> 2);
            }
        }
        if (fwrite(row, 1, sizeof row, f) != sizeof row) return false;
    }
    return true;
}

bool screenshot_save(const u16 *bottom, u16 *vram_bottom)
{
    char path[40];
    int n = 0;
    do {
        if (++n > 999) return false;
        sprintf(path, DIR_SHOTS "/shot%03d.bmp", n);
    } while (!access(path, F_OK));                 // never overwrites one

    u16 *top = malloc(256 * 192 * 2);
    if (!top) return false;
    capture_top(top, bottom, vram_bottom);

    mkdir(DIR_SHOTS, 0777);
    FILE *f = fopen(path, "wb");
    bool ok = f != NULL;
    if (ok) {
        u8 header[54] = {'B', 'M'};
        put32(header + 2, sizeof header + 256 * 384 * 3);
        put32(header + 10, sizeof header);
        put32(header + 14, 40);                    // size of the second header
        put32(header + 18, 256);
        put32(header + 22, 384);
        header[26] = 1;                            // planes
        header[28] = 24;                           // bits per pixel
        ok = fwrite(header, 1, sizeof header, f) == sizeof header &&
             write_screen(f, bottom) && write_screen(f, top);   // bottom comes first in a BMP
        if (fclose(f)) ok = false;
        if (!ok) remove(path);
    }
    free(top);
    return ok;
}
