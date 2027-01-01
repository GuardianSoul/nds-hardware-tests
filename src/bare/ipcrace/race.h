/* ipcrace.nds, both CPUs: does an IPC FIFO interrupt (IRQ 18) ever get lost? For a DS, an emulator or a core.
   Each CPU sends words without a pause and takes the other's in its interrupt handler, acknowledge first and then until the FIFO is
   empty, as the SDK does. Two timers with odd periods put other acknowledges beside the edges; IE, IME and the CPU's own mask go
   off and on, both CPUs halt, and a lock (swp) guards a count they share.
   The rule: with interrupts masked, a FIFO with words in it has IRQ 18 in IF. If not, no handler will ever fetch them.
   The lid closed (a DS's own; on the Pocket every save state closes and opens it): the ARM7 sleeps until IRQ 22 with two words
   unread in its FIFO and the ARM9 waits, as some games do; then everything goes on. */
#include "../common/ds.h"
#include "../common/ipc.h"
#define IF_ R32(0x04000214)
#define IE_ R32(0x04000210)
#define IME_ R32(0x04000208)
#define CNT_ R16(0x04000184)
#define B18 (1u << 18)
enum { LOST, WRONG, WORDS, CALLS, LOOPS, TIMERS, L_IF, L_IE, L_WORDS, L_CNT, L_OP, L_IME, EMPTY, BADLOCK, MINE, NOUT };
#define O9 ((volatile u32 *)0x023F0100)
#define O7 ((volatile u32 *)0x023F0140)
#define OUT (CPU ? O7 : O9)
#define SH_ ((volatile u32 *)0x023F0180)
#define S7 SH_[0]                                             /* the ARM7: 1 the lid is closed, 2 awake again */
#define S9 SH_[1]                                             /* the ARM9: 1 it waits, its two words are sent */
#define LOCK SH_[2]
#define SHARED SH_[3]
#define STOP SH_[4]                                           /* one was lost: both stand still, for the screen */
#define WAKES SH_[5]
#ifndef IRQS
#define IRQS 0u                                               /* more interrupts enabled (wake3d) */
#endif
static volatile u32 want;
static u32 seq, op, seed = 0x1234567 + CPU;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static u32 off(void) { u32 c; __asm__ volatile("mrs %0, cpsr" : "=r"(c)); __asm__ volatile("msr cpsr_c, %0" :: "r"(c | 0x80)); return c; }
static void back(u32 c) { __asm__ volatile("msr cpsr_c, %0" :: "r"(c)); }
static u32 swp(u32 v, volatile u32 *a) { u32 o; __asm__ volatile("swp %0, %1, [%2]" : "=&r"(o) : "r"(v), "r"(a) : "memory"); return o; }
static void wait(u32 n) { for (volatile u32 i = n; i; i--) { } }
static void drain(void)
{
    while (!(CNT_ & 0x100)) { u32 w = R32(0x04100000); if (w != want) { OUT[WRONG]++; want = w; } want++; OUT[WORDS]++; }
}
static void handler(void)
{
    u32 f = IF_ & IE_;
    IF_ = f; OUT[CALLS]++;
    R32(FLAGS) |= f;
    if (!f) OUT[EMPTY]++;                                     /* called for nothing: an acknowledge that came too late, or IE taken away */
    if (f & 0x18) OUT[TIMERS]++;
    if (f & B18) drain();
#ifdef MORE
    MORE(f);                                                  /* (wake3d) */
#endif
}
static void look(void)                                        /* interrupts masked */
{
    for (u32 i = 0; i < 4; i++) if (CNT_ & 0x100 || IF_ & B18) return;
    if (!OUT[LOST]++) { OUT[L_IF] = IF_; OUT[L_IE] = IE_; OUT[L_WORDS] = OUT[WORDS]; OUT[L_CNT] = CNT_; OUT[L_OP] = op; OUT[L_IME] = IME_; }
#ifndef GO_ON
    STOP = 1;
#endif
    drain();
}
static void send(void) { if (!(CNT_ & 2)) R32(0x04000188) = seq++; }
static void step(void)
{
    u32 r = rnd(), c = off(); op = r & 7;
    look();
    for (u32 k = (r >> 4 & 15) == 0 ? 4 : r >> 4 & 1; k; k--) send();      /* mostly one word: an edge each time */
    back(c);
    if (op == 1) { IE_ &= ~B18; wait(r >> 8 & 15); IE_ |= B18; }
    if (op == 2) { IME_ = 0; wait(r >> 8 & 15); IME_ = 1; }
    if (op == 3) HALT();
    if (op == 4 && !swp(1, &LOCK))
    {
        if (SHARED != O9[MINE] + O7[MINE]) OUT[BADLOCK]++;
        SHARED++; OUT[MINE]++; (void)swp(0, &LOCK);
    }
    if (op == 5) { u32 e = IE_; IME_ = 0; IE_ = 0; IE_ = e; IME_ = 1; }
    wait(r >> 12 & (CPU ? 31 : 63));
    c = off(); look(); back(c);
    OUT[LOOPS]++;
}
static void start(void)
{
    for (u32 i = 0; i < NOUT; i++) OUT[i] = 0;
    R32(VECTOR) = (u32)handler; IME_ = 0; IE_ = B18 | 0x18 | IRQS; IF_ = ~0u;
    CNT_ = 0xC408;
}
static void go(void)
{
    R32(0x04000100) = 0xC00000 | (0x10000 - (CPU ? 2309 : 2557)); R32(0x04000104) = 0xC00000 | (0x10000 - (CPU ? 3291 : 3657));
    IME_ = 1; back(0x1F);
}
