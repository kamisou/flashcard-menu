// Hands the chosen game to Pico Loader (https://github.com/LNH-team/pico-loader).
#include "menu.h"
#include "picoLoader7.h"
#include <nds/arm9/dldi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define LOADER9 DIR_PICO "/picoLoader9.bin"
#define LOADER7 DIR_PICO "/picoLoader7.bin"
#define VRAM9  ((u16 *)0x06800000)
#define VRAM7  ((u16 *)0x06840000)

static u8 *m9, *m7;
static u32 t9, t7;
static pload_params_t params;

static u8 *read_all(const char *file_path, u32 *size)
{
    FILE *f = fopen(file_path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *p = n > 0 && n <= 0x40000 ? calloc(1, (n + 3) & ~3) : NULL;
    if (p && fread(p, 1, n, f) != (size_t)n) { free(p); p = NULL; }
    fclose(f);
    *size = (n + 1) & ~1;
    return p;
}

// Same test Pico Loader runs before decrypting the secure area.
static bool secure_area_encrypted(const char *path)
{
    u32 header[0x20];
    bool encrypted = false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    if (fread(header, 1, sizeof header, f) == sizeof header) {
        u32 pos = header[0x20 / 4];
        u16 crc = header[0x6C / 4] & 0xFFFF;
        bool homebrew = header[0x0C / 4] == 0x23232323; // "####": homebrew is never encrypted
        if (!homebrew && pos >= 0x4000 && pos < 0x8000) {
            u32 n = 0x8000 - pos;
            u32 *p = malloc(n);
            if (p && fseek(f, pos, SEEK_SET) == 0 && fread(p, 1, n, f) == n &&
                !(p[0] == 0xE7FFDEFF && p[1] == 0xE7FFDEFF))
                encrypted = swiCRC16(0xFFFF, p, n) == crc;
            free(p);
        }
    }
    fclose(f);
    return encrypted;
}

LaunchError launch_check(const Game *j)
{
    if (strlen(j->path) >= sizeof params.romPath) return PATH_TOO_LONG;
    if (access(j->path, R_OK)) return UNREADABLE;
    if (access(LOADER9, R_OK) || access(LOADER7, R_OK) || access(DIR_PICO "/savelist.bin", R_OK) ||
        access(DIR_PICO "/aplist.bin", R_OK) || access(DIR_PICO "/patchlist.bin", R_OK))
        return LOADER_MISSING;
    if (access(DIR_PICO "/biosnds7.rom", R_OK) && secure_area_encrypted(j->path)) return ENCRYPTED;
    return LAUNCH_OK;
}

LaunchError launch_prepare(const Game *j)
{
    free(m9); free(m7);
    m9 = read_all(LOADER9, &t9);
    m7 = read_all(LOADER7, &t7);
    if (!m9 || !m7) return LOADER_MISSING;
    memset(&params, 0, sizeof params);
    strcpy(params.romPath, j->path); // no savePath: the save goes next to the game as .sav
    return LAUNCH_OK;
}

static void copy16(volatile u16 *d, const void *o, u32 bytes)
{
    const u16 *s = o; // VRAM does not accept 8 bit writes
    for (u32 i = 0; i < bytes / 2; i++) d[i] = s[i];
}

void launch_run(void)
{
    REG_IE = IRQ_FIFO_EMPTY | IRQ_FIFO_NOT_EMPTY;
    REG_DISPCNT = 0;
    REG_DISPCNT_SUB = 0;
    vramSetBankA(VRAM_A_LCD);
    vramSetBankB(VRAM_B_LCD);
    vramSetBankC(VRAM_C_LCD);
    vramSetBankD(VRAM_D_LCD);
    copy16(VRAM9, m9, t9);
    copy16(VRAM7, m7, t7);
    for (int i = 0; i < 4; i++) { DMA_CR(i) = 0; TIMER_CR(i) = 0; }

    volatile pload_header7_t *h = (volatile pload_header7_t *)VRAM7;
    h->bootDrive = PLOAD_BOOT_DRIVE_DLDI;
    h->dldiDriver = (void *)io_dldi_data;
    copy16((volatile u16 *)&h->loadParams, &params, sizeof params);
    if (h->apiVersion >= 2) {
        static const char menu[32] ALIGN(4) = "/BOOT.NDS"; // where homebrew returns to on exit
        copy16((volatile u16 *)h->v2.launcherPath, menu, sizeof menu);
    }
    if (h->apiVersion >= 3) h->v3.cheats = NULL;

    DC_FlushAll();
    DC_InvalidateAll();
    IC_InvalidateAll();
    sysSetBusOwners(false, false); // the card is handed to the ARM7
    vramSetBankC(VRAM_C_ARM7_0x06000000);
    vramSetBankD(VRAM_D_ARM7_0x06020000);
    fifoSendValue32(FIFO_USER_01, 1);
    REG_IME = 0;
    ((void (*)(void))VRAM9)();
    while (1);
}
