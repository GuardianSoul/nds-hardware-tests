/* ipcrace.nds, ARM9 (race.h): the screens, and a result block at 0x023F0000: the ARM9's lost, wrong, words, handler calls, then the ARM7's */
#define CPU 0
#define VECTOR 0x0B003FFC
#define FLAGS 0x0B003FF8
#define HALT() __asm__ volatile("mcr p15, 0, %0, c7, c0, 4" :: "r"(0))
#include "race.h"
#include "../common/con.h"
#define SECONDS 45
#define SIM_FRAMES 8                                          /* a simulation (+stop_done) ends after so many */
static u32 frames, woke;
static void row(int y, const char *n, int i, int bad)
{
    u32 a = O9[i], b = O7[i];
    con_printf(TOP, 0, y, bad && (a | b) ? PAL_RED : PAL_WHITE, "%s %08X %08X", n, a, b);
}
static void show(void)
{
    con_printf(TOP, 0, 2, PAL_WHITE, "SECONDS %u  WAKES %u   ", frames / 60, WAKES);
    con_puts(TOP, 9, 4, PAL_YELLOW, "ARM9     ARM7");
    row(5, "LOST    ", LOST, 1); row(6, "WRONG   ", WRONG, 1); row(7, "LOCK BAD", BADLOCK, 1);
    row(9, "WORDS   ", WORDS, 0); row(10, "CALLS   ", CALLS, 0); row(11, "NO CAUSE", EMPTY, 0); row(12, "TIMERS  ", TIMERS, 0); row(13, "LOOPS   ", LOOPS, 0);
}
static void verdict(int pal, const char *s) { con_puts(TOP, 0, 16, pal, s); }
static void state(void)
{
    static const char *const n[] = { "IF      ", "IE      ", "AT WORD ", "FIFOCNT ", "BEHIND  ", "IME     " };
    con_puts(TOP, 0, 17, PAL_YELLOW, "AT THE FIRST ONE LOST:");
    for (int i = 0; i < 6; i++) row(18 + i, n[i], L_IF + i, 0);
    con_printf(BOTTOM, 0, 12, PAL_YELLOW, "%u FRAMES AFTER WAKE %u   ", frames - woke, WAKES);
}
static void block(int done)
{
    volatile u32 *b = (volatile u32 *)0x023F0000;
    for (u32 i = 0; i < 4; i++) { b[4 + i] = O9[i]; b[8 + i] = O7[i]; }
    b[1] = 8; b[2] = b[4] | b[5] | b[8] | b[9] ? 0 : 0xFF; b[0] = 0x52545344; b[3] = done;
}
int main(void)
{
    for (u32 i = 0; i < 16; i++) { R32(0x023F0000 + 4 * i) = 0; SH_[i] = 0; }
    /* the instruction cache on, as in a game (data stays uncached: the ARM7 reads the counts) */
    __asm__ volatile("mcr p15, 0, %0, c6, c0, 0\n mcr p15, 0, %1, c5, c0, 2\n mcr p15, 0, %1, c5, c0, 3\n mcr p15, 0, %2, c2, c0, 1\n"
                     "mcr p15, 0, %3, c2, c0, 0\n mcr p15, 0, %3, c3, c0, 0\n mrc p15, 0, r12, c1, c0, 0\n orr r12, r12, #0x1000\n orr r12, r12, #1\n"
                     "mcr p15, 0, r12, c1, c0, 0" :: "r"(0x3F), "r"(0x33333333), "r"(0xFF), "r"(0) : "r12");
    con_init();
    con_puts(TOP, 0, 0, PAL_YELLOW, "IPC FIFO INTERRUPTS, BOTH CPUS");
    verdict(PAL_YELLOW, "RUNNING: 45 SECONDS     ");
    con_puts(BOTTOM, 0, 1, PAL_WHITE, "THE SECONDS STAND STILL: THE");
    con_puts(BOTTOM, 0, 2, PAL_WHITE, "ARM9 HANGS. TAKE A PICTURE.");
    con_puts(BOTTOM, 0, 4, PAL_WHITE, "POCKET: MAKE SAVE STATES WHILE");
    con_puts(BOTTOM, 0, 5, PAL_WHITE, "IT RUNS. EACH ONE IS A SLEEP");
    con_puts(BOTTOM, 0, 6, PAL_WHITE, "AND A WAKE FOR THE GAME.");
    con_puts(BOTTOM, 0, 8, PAL_WHITE, "DS: CLOSE AND OPEN THE LID.");
    start();
    IPCSYNC = 0;
    while ((IPCSYNC & 15) != A7_READY) ;
    R32(0x04000188) = 0xFFFFFFFF;                             /* the ARM7 goes at this word */
    go();
    for (u32 in = 0, l7 = 0, t7 = 0, shown = ~0u;;)
    {
        for (u32 i = 0; i < 16 && !STOP; i++) step();
        if (S7 == 1)                                          /* the lid: the ARM7 has its interrupts masked. Two words, then wait */
        {
            u32 e = IE_, c = off(); send(); send(); back(c);
            IME_ = 0; IE_ = B18 | 8; IME_ = 1;
            con_puts(TOP, 0, 3, PAL_YELLOW, "THE ARM7 SLEEPS   "); S9 = 1;
            while (S7 == 1) wait(50);
            for (u32 l = 0, v = VCOUNT; l < 790;) { u32 w = VCOUNT; if (w != v) { l++; v = w; } }      /* 50 ms, interrupts on */
            IME_ = 0; IE_ = e; IME_ = 1; S9 = 0;
            while (S7) ;
            con_puts(TOP, 0, 3, PAL_YELLOW, "                  "); woke = frames; t7 = frames;
        }
        u32 v = VCOUNT >= 192; if (v && !in) frames++; in = v;
        if (O7[LOOPS] != l7) { l7 = O7[LOOPS]; t7 = frames; }
        block(frames >= SIM_FRAMES || O9[LOST] || O7[LOST]);
        if (STOP) { show(); state(); verdict(PAL_RED, "INTERRUPT LOST. STOPPED."); for (;;) ; }
        if (frames - t7 > 120) { show(); verdict(PAL_RED, "THE ARM7 STANDS STILL.  "); for (;;) ; }
        if (frames / 32 == shown) continue;
        shown = frames / 32; show();
        if (O9[WRONG] | O7[WRONG] | O9[BADLOCK] | O7[BADLOCK]) verdict(PAL_RED, "WRONG WORDS OR LOCK     ");
        else if (frames >= SECONDS * 60) verdict(PAL_GREEN, "ALL GOOD SO FAR. GOES ON");
    }
}
