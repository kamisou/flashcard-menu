// ARM7: input, clock, sound and handing control over to Pico Loader.
#include <nds.h>

static volatile bool launch_requested = false;

static void on_vblank(void)
{
    inputGetAndSend();
}

static void on_receive(u32 value, void *data)
{
    (void)data;
    if (value == 1)
        launch_requested = true;
}

int main(void)
{
    readUserSettings();
    ledBlink(PM_LED_ON);
    touchInit();
    irqInit();
    fifoInit();
    enableSound();
    installSoundFIFO();
    installSystemFIFO();
    initClockIRQTimer(0);
    fifoSetValue32Handler(FIFO_USER_01, on_receive, NULL);
    irqSet(IRQ_VBLANK, on_vblank);
    irqEnable(IRQ_VBLANK);

    while (!launch_requested)
        swiWaitForVBlank();

    REG_IME = 0;
    REG_IE = 0;
    REG_IF = ~0;
    for (int i = 0; i < 16; i++)     // the samples are in RAM the loader reuses
        SCHANNEL_CR(i) = 0;
    REG_SOUNDCNT = 0;
    for (int i = 0; i < 4; i++)
        TIMER_CR(i) = 0;
    // The ARM9 already put picoLoader7 in VRAM C/D, visible here at 0x06000000.
    // The first word is the entry point.
    (*(void (**)(void))0x06000000)();
    while (1);
}
