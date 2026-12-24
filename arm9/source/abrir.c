// Entrega o jogo escolhido ao Pico Loader (https://github.com/LNH-team/pico-loader).
#include "menu.h"
#include "picoLoader7.h"
#include <nds/arm9/dldi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define MOTOR9 PASTA_PICO "/picoLoader9.bin"
#define MOTOR7 PASTA_PICO "/picoLoader7.bin"
#define VRAM9  ((u16 *)0x06800000)
#define VRAM7  ((u16 *)0x06840000)

static u8 *m9, *m7;
static u32 t9, t7;
static pload_params_t params;

static u8 *ler_tudo(const char *arq, u32 *tam)
{
    FILE *f = fopen(arq, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *p = n > 0 && n <= 0x40000 ? calloc(1, (n + 3) & ~3) : NULL;
    if (p && fread(p, 1, n, f) != (size_t)n) { free(p); p = NULL; }
    fclose(f);
    *tam = (n + 1) & ~1;
    return p;
}

// Mesmo teste que o Pico Loader faz antes de decifrar a area segura.
static bool area_segura_cifrada(const char *caminho)
{
    u32 cab[0x20];
    bool cifrada = false;
    FILE *f = fopen(caminho, "rb");
    if (!f) return false;
    if (fread(cab, 1, sizeof cab, f) == sizeof cab) {
        u32 pos = cab[0x20 / 4];
        u16 crc = cab[0x6C / 4] & 0xFFFF;
        bool caseiro = cab[0x0C / 4] == 0x23232323; // "####": homebrew nunca e cifrado
        if (!caseiro && pos >= 0x4000 && pos < 0x8000) {
            u32 n = 0x8000 - pos;
            u32 *p = malloc(n);
            if (p && fseek(f, pos, SEEK_SET) == 0 && fread(p, 1, n, f) == n &&
                !(p[0] == 0xE7FFDEFF && p[1] == 0xE7FFDEFF))
                cifrada = swiCRC16(0xFFFF, p, n) == crc;
            free(p);
        }
    }
    fclose(f);
    return cifrada;
}

ErroAbrir abrir_verificar(const Jogo *j)
{
    if (strlen(j->caminho) >= sizeof params.romPath) return CAMINHO_LONGO;
    if (access(j->caminho, R_OK)) return NAO_LEU;
    if (access(MOTOR9, R_OK) || access(MOTOR7, R_OK) || access(PASTA_PICO "/savelist.bin", R_OK) ||
        access(PASTA_PICO "/aplist.bin", R_OK) || access(PASTA_PICO "/patchlist.bin", R_OK))
        return FALTA_MOTOR;
    if (access(PASTA_PICO "/biosnds7.rom", R_OK) && area_segura_cifrada(j->caminho)) return CRIPTOGRAFADO;
    return ABRIR_OK;
}

ErroAbrir abrir_preparar(const Jogo *j)
{
    free(m9); free(m7);
    m9 = ler_tudo(MOTOR9, &t9);
    m7 = ler_tudo(MOTOR7, &t7);
    if (!m9 || !m7) return FALTA_MOTOR;
    memset(&params, 0, sizeof params);
    strcpy(params.romPath, j->caminho); // sem savePath, o save fica ao lado do jogo como .sav
    return ABRIR_OK;
}

static void copiar16(volatile u16 *d, const void *o, u32 bytes)
{
    const u16 *s = o; // a VRAM nao aceita escrita de 8 bits
    for (u32 i = 0; i < bytes / 2; i++) d[i] = s[i];
}

void abrir_executar(void)
{
    REG_IE = IRQ_FIFO_EMPTY | IRQ_FIFO_NOT_EMPTY;
    REG_DISPCNT = 0;
    REG_DISPCNT_SUB = 0;
    vramSetBankA(VRAM_A_LCD);
    vramSetBankB(VRAM_B_LCD);
    vramSetBankC(VRAM_C_LCD);
    vramSetBankD(VRAM_D_LCD);
    copiar16(VRAM9, m9, t9);
    copiar16(VRAM7, m7, t7);
    for (int i = 0; i < 4; i++) { DMA_CR(i) = 0; TIMER_CR(i) = 0; }

    volatile pload_header7_t *h = (volatile pload_header7_t *)VRAM7;
    h->bootDrive = PLOAD_BOOT_DRIVE_DLDI;
    h->dldiDriver = (void *)io_dldi_data;
    copiar16((volatile u16 *)&h->loadParams, &params, sizeof params);
    if (h->apiVersion >= 2) {
        static const char menu[32] ALIGN(4) = "/BOOT.NDS"; // para onde o homebrew volta ao sair
        copiar16((volatile u16 *)h->v2.launcherPath, menu, sizeof menu);
    }
    if (h->apiVersion >= 3) h->v3.cheats = NULL;

    DC_FlushAll();
    DC_InvalidateAll();
    IC_InvalidateAll();
    sysSetBusOwners(false, false); // o cartao passa para o ARM7
    vramSetBankC(VRAM_C_ARM7_0x06000000);
    vramSetBankD(VRAM_D_ARM7_0x06020000);
    fifoSendValue32(FIFO_USER_01, 1);
    REG_IME = 0;
    ((void (*)(void))VRAM9)();
    while (1);
}
