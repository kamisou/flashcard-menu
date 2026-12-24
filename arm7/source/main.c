// ARM7: entrada, relogio e a passagem de controle para o Pico Loader.
#include <nds.h>

static volatile bool abrir_jogo = false;

static void ao_vblank(void)
{
    inputGetAndSend();
}

static void ao_receber(u32 valor, void *dados)
{
    (void)dados;
    if (valor == 1)
        abrir_jogo = true;
}

int main(void)
{
    readUserSettings();
    ledBlink(PM_LED_ON);
    touchInit();
    irqInit();
    fifoInit();
    installSystemFIFO();
    initClockIRQTimer(0);
    fifoSetValue32Handler(FIFO_USER_01, ao_receber, NULL);
    irqSet(IRQ_VBLANK, ao_vblank);
    irqEnable(IRQ_VBLANK);

    while (!abrir_jogo)
        swiWaitForVBlank();

    REG_IME = 0;
    REG_IE = 0;
    REG_IF = ~0;
    REG_SOUNDCNT = 0;
    for (int i = 0; i < 4; i++)
        TIMER_CR(i) = 0;
    // O ARM9 ja colocou o picoLoader7 na VRAM C/D, visivel aqui em 0x06000000.
    // A primeira palavra e o ponto de entrada.
    (*(void (**)(void))0x06000000)();
    while (1);
}
