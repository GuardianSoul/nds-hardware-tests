/* ipcrace.nds, ARM7 (race.h) */
#define CPU 1
#define VECTOR 0x0380FFFC
#define FLAGS 0x0380FFF8
#define HALT() (R8(0x04000301) = 0x80)
#include "race.h"
#define LID (R16(0x04000136) & 0x80)
static void sleep(void)
{
    u32 c = off(), e = IE_;
    S7 = 1; while (!S9) ;                                     /* (the ARM9's two words are in the FIFO by then) */
    IME_ = 0; IE_ = 1u << 22 | 1u << 20; IF_ = 1u << 22; IME_ = 1;
    /* HALTCNT 0xC0 only on the Analogue Pocket core while it makes a save state (its register 0x04000F1C, 0 on a DS): on a DS the clock, and with it the screens, would stop */
    while (LID && !(IF_ & 1u << 22)) R8(0x04000301) = R32(0x04000F1C) & 0x30000 ? 0xC0 : 0x80;
    IF_ = 1u << 22; IME_ = 0; IE_ = e; IME_ = 1;
    WAKES++; S7 = 2;
    back(c);
    while (S9) step();                                        /* (the ARM9's 50 ms: words go on, as a game's touch data) */
    S7 = 0;
}
int main(void)
{
    start();
    IPCSYNC = A7_READY << 8;
    while (CNT_ & 0x100) ;
    (void)R32(0x04100000);
    go();
    for (;;)
    {
        if (!STOP) step();
        if (LID && !STOP) sleep();
    }
}
