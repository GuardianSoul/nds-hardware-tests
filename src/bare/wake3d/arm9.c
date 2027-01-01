/* wake3d.nds, ARM9 (x.h). Does 3D go on as it should after the DS has slept? In an emulator a picture that
   comes back and then stands still without sound is what one lost end-of-DMA interrupt of channel 1 (IRQ 9) gives, or a geometry engine that stands, in the first 3D frame after
   the wake. So: every frame 40 display lists of 63 to 144 words (textured triangles) by DMA 1 at the geometry FIFO's pace (start mode 7), each one's IRQ 9 awaited;
   the clip matrix after it, the frame's polygons, blocks of VRAM and main RAM compared; the FIFO traffic of ipcrace.nds; SPI and sound on the ARM7.
   The lid closed (on the Pocket every save state): asleep as that game, and after the wake 0 to 300 ms until the 3D starts, another time each wake.
   Each VBlank a 128 x 64 texture as a game sends one: written by the CPU through the data cache, cleaned out of it, by DMA 3 into bank D, and
   read back at the next VBlank; the display lists are written anew through the cache as well.
   Result block at 0x023F0000 for a simulation: DMAs started, their IRQs, KIND, lost9, lost7, wrong words, bad memory words, bad SPI reads. */
#define CPU 0
#define VECTOR 0x0B003FFC
#define FLAGS 0x0B003FF8
#define HALT() __asm__ volatile("mcr p15, 0, %0, c7, c0, 4" :: "r"(0))
#include "../common/ds.h"
#define IRQS 0x201u
static volatile u32 dma_on, frames;
static void more(u32 f);
#define MORE(f) more(f)
#include "x.h"
#include "../common/con.h"
static void more(u32 f) { if (f & 0x200) { X[DMAIRQ]++; dma_on = 0; } if (f & 1) frames++; }
#define SECONDS 45
#define SIM_FRAMES 6
#define GX(c) R32(0x04000400 + 4 * (c))
#define GXSTAT R32(0x04000600)
#define LISTS 40u
#define LIST(i) (0x02100000 + 0x400 * (i) + 0xA000 * set)        /* two sets: one is written while the other is drawn */
#define TEX_M 0x02118000u                                      /* the texture's source, 16 KiB */
#define TEX_V 0x06860000u
#define TEX_N 0x1000u                                          /* words; four places in the bank, one after the other */
#define MEM_M 0x02200000u
#define MEM_V 0x06820000u
#define MEM_N 0x8000u                                          /* words each */
static u32 pat(u32 a) { a = (a >> 2) * 0x9E3779B1; return a ^ a >> 15; }
static u32 woke, polys, verdict_on, set;
static const u8 waits[8] = { 138, 0, 20, 40, 70, 100, 200, 255 };      /* ms; the first is a game's */
static void row(int y, const char *n, u32 a, int bad) { con_printf(BOTTOM, 0, y, bad && a ? PAL_RED : PAL_WHITE, "%s %08X", n, a); }
static void show(void)
{
    con_printf(BOTTOM, 0, 1, PAL_WHITE, "SECONDS %u  WAKES %u   ", frames / 60, WAKES);
    row(3, "IRQ LOST, ARM9     ", O9[LOST], 1); row(4, "IRQ LOST, ARM7     ", O7[LOST], 1);
    row(5, "WORDS WRONG        ", O9[WRONG] + O7[WRONG], 1); row(6, "LOCK BAD           ", O9[BADLOCK] + O7[BADLOCK], 1);
    row(7, "3D BAD             ", X[GXBAD], 1); row(8, "MEMORY BAD         ", X[MEMBAD], 1);
    row(9, "SPI BAD            ", X[SPIBAD], 1); row(10, "SOUND STOPPED      ", X[SNDBAD], 1);
    row(12, "LISTS SENT         ", X[DMAS], 0); row(13, "THEIR INTERRUPTS   ", X[DMAIRQ], 0); row(14, "SPI ROUNDS         ", X[SPIS], 0); row(15, "MEMORY WORDS       ", X[MEMS], 0);
}
static void verdict(int pal, const char *s) { con_puts(BOTTOM, 0, 17, pal, s); }
static void block(int done)
{
    volatile u32 *b = (volatile u32 *)0x023F0000;
    b[4] = X[DMAS]; b[5] = X[DMAIRQ]; b[6] = X[KIND]; b[7] = O9[LOST]; b[8] = O7[LOST]; b[9] = O9[WRONG] + O7[WRONG]; b[10] = X[MEMBAD]; b[11] = X[SPIBAD] + X[GXBAD] + X[SNDBAD];
    b[1] = 8; b[2] = b[6] | b[7] | b[8] | b[9] | b[10] | b[11] ? 0 : 0xFF; b[0] = 0x52545344; b[3] = done;
}
static void __attribute__((noreturn)) stop(u32 kind)
{
    static const char *const n[] = { "", "LIST: NO INTERRUPT      ", "3D ENGINE STANDS STILL  ", "NO VBLANK INTERRUPT     ", "THE ARM7 STANDS STILL   ", "FIFO INTERRUPT LOST     " };
    X[KIND] = kind; X[X_CNT] = DMA_CNT(1); X[X_SAD] = DMA_SAD(1); X[X_GX] = GXSTAT; X[X_IF] = IF_; X[X_IE] = IE_; X[X_POLY] = R32(0x04000604);
    STOP = 1; show(); verdict(PAL_RED, n[kind]);
    con_printf(BOTTOM, 0, 18, PAL_YELLOW, "DMA %08X GX %08X", X[X_CNT], X[X_GX]);
    con_printf(BOTTOM, 0, 19, PAL_YELLOW, "IF  %08X IE %08X", X[X_IF], X[X_IE]);
    con_printf(BOTTOM, 0, 20, PAL_YELLOW, "LIST %u POLY %08X IME %u ", X[X_LIST], X[X_POLY], IME_);
    con_printf(BOTTOM, 0, 21, PAL_YELLOW, "%u FRAMES AFTER WAKE %u  ", frames - woke, WAKES);
    con_printf(BOTTOM, 0, 22, PAL_YELLOW, "ARM7 IF %08X IE %08X", O7[L_IF], O7[L_IE]);
    block(1);
    for (;;) ;
}
/* a wait of at most 4 frames by the line counter, which needs no interrupt */
#define UNTIL(cond, kind) do { for (u32 l_ = 0, v_ = VCOUNT; !(cond);) { u32 w_ = VCOUNT; if (w_ != v_) { v_ = w_; if (++l_ > 1052) stop(kind); } } } while (0)
static void ms(u32 n) { for (u32 l = 0, v = VCOUNT; l < n * 16;) { u32 w = VCOUNT; if (w != v) { l++; v = w; } } }
static u32 list_words(u32 i) { return 9 * (7 + (i * 5 & 7) + (i & 2)); }              /* 63 to 144: over 112 the DMA takes two pieces */
/* out of the data cache, as the SDK's DC_FlushRange */
static void flush(u32 a, u32 n) { for (u32 e = a + n; a < e; a += 32) __asm__ volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(a)); __asm__ volatile("mcr p15, 0, %0, c7, c10, 4" :: "r"(0)); }
static void lists(u32 n)                                        /* (only the colors change: as many polygons every frame) */
{
    u32 s = 0x2468ACE1;
    for (u32 i = 0; i < LISTS; i++)
    {
        volatile u32 *p = (volatile u32 *)LIST(i);
        for (u32 t = list_words(i) / 9; t; t--)
        {
            /* COLOR, then TEXCOORD and VTX_10 three times, in two packed words */
            *p++ = 0x22242220; *p++ = ((s ^ n * 0x421) & 0x7FFF) | 0x4210;
            for (u32 k = 0; k < 3; k++)
            {
                if (k == 2) { p[0] = p[-1]; p[-1] = 0x00242224; p++; }          /* (the second word's place: before the second vertex) */
                s ^= s << 13; s ^= s >> 17; s ^= s << 5;
                *p++ = (s >> 4 & 0x7FF) | (s >> 18 & 0x7FF) << 16; *p++ = ((s & 31) - 16 & 0x3FF) | ((s >> 8 & 15) - 8 & 0x3FF) << 10;
            }
        }
        flush(LIST(i), 4 * list_words(i));
    }
}
static u32 texel(u32 n, u32 i) { return pat(n << 16 | i << 2) | 0x80008000; }
static void bad(u32 a, u32 v, u32 w)
{
    if (!X[MEMBAD]++) { X[M_AT] = a; X[M_GOT] = v; X[M_WANT] = w; con_printf(BOTTOM, 0, 22, PAL_YELLOW, "%08X %08X %08X", a, v, w); }
}
static void texture(u32 n)                                      /* in the VBlank: frame n's sent, a sixteenth of frame n - 1's looked at */
{
    volatile u32 *m = (volatile u32 *)TEX_M;
    for (u32 i = 0; i < TEX_N; i++) m[i] = texel(n, i);
    flush(TEX_M, 4 * TEX_N);
    u32 f = frames; UNTIL(frames != f, 3);
    VRAMCNT(3) = 0x80;
    DMA_SAD(3) = TEX_M; DMA_DAD(3) = TEX_V + (n & 3) * 4 * TEX_N; DMA_CNT(3) = 0x84000000 | TEX_N;
    UNTIL(!(DMA_CNT(3) >> 31), 1);
    for (u32 i = n & 15, a = TEX_V + ((n - 1) & 3) * 4 * TEX_N; n && i < TEX_N; i += 16, X[MEMS]++) { u32 v = R32(a + 4 * i); if (v != texel(n - 1, i)) bad(a + 4 * i, v, texel(n - 1, i)); }
#ifdef TEX_MUT                                                  /* (mutant: one word of one upload wrong, in the sixteenth looked at) */
    if (n == 300) R32(TEX_V + (n & 3) * 4 * TEX_N + 0x100 + 4 * (n + 1 & 15)) ^= 1;
#endif
    VRAMCNT(3) = 0x83;                                          /* before line 214, where the 3D engine begins to draw */
    u32 l = VCOUNT; if (l > X[TEXLINE] || l < 192) X[TEXLINE] = l < 192 ? 999 : l;
}
static void matrix(u32 f)                                       /* the clip matrix must read back what was loaded */
{
    s32 x = (s32)(f * 23 & 0xFFF) - 0x800;
    GX(0x10) = 0; GX(0x15) = 0; GX(0x10) = 1; GX(0x15) = 0;
    GX(0x1C) = x; GX(0x1C) = (u32)-0x900; GX(0x1C) = 0;
    UNTIL(!(GXSTAT & 0x08000000), 2);
    if (R32(0x04000640 + 48) != (u32)x || R32(0x04000640) != 0x1000 || R32(0x04000640 + 52) != (u32)-0x900) X[GXBAD]++;
}
static void memory(u32 n)                                       /* n words of each block a frame, round and round */
{
    static u32 at;
    for (; n; n--, at = (at + 1) % MEM_N)
        for (u32 k = 0; k < 2; k++)
        {
            u32 a = (k ? MEM_V : MEM_M) + 4 * at, v = R32(a); X[MEMS]++;
            if (v != pat(a)) bad(a, v, pat(a));
        }
}
int main(void)
{
    for (u32 i = 0; i < 16; i++) { R32(0x023F0000 + 4 * i) = 0; SH_[i] = 0; }
    for (u32 i = 0; i < 32; i++) X[i] = 0;
    /* both caches on, as in a game: main RAM (region 1) with write-back, its last 64 KiB (region 2, what both CPUs use) and all else without */
    __asm__ volatile("mcr p15, 0, %0, c7, c6, 0\n mcr p15, 0, %0, c7, c5, 0\n mcr p15, 0, %1, c6, c0, 0\n mcr p15, 0, %2, c6, c1, 0\n mcr p15, 0, %3, c6, c2, 0"
                     :: "r"(0), "r"(0x3F), "r"(0x0200002B), "r"(0x023F001F));
    __asm__ volatile("mcr p15, 0, %0, c5, c0, 2\n mcr p15, 0, %0, c5, c0, 3\n mcr p15, 0, %1, c2, c0, 1\n mcr p15, 0, %2, c2, c0, 0\n mcr p15, 0, %2, c3, c0, 0\n"
                     "mrc p15, 0, r12, c1, c0, 0\n orr r12, r12, #0x1000\n orr r12, r12, #5\n mcr p15, 0, r12, c1, c0, 0" :: "r"(0x33333333), "r"(0xFF), "r"(2) : "r12");
    con_init();
    POWCNT1 = 0x820F; VRAMCNT(1) = 0x80;
    BG0CNT_A = 1; R16(0x0400000A) = 1 << 2; DISPCNT_A = 0x00010308;    /* BG0 the 3D, BG1 the text above it */
    con_puts(TOP, 0, 0, PAL_YELLOW, "3D, TEXTURES, CACHE, WAKE");
    con_puts(TOP, 0, 2, PAL_WHITE, "POCKET: AFTER 45 SECONDS MAKE");
    con_puts(TOP, 0, 3, PAL_WHITE, "10 OR MORE SAVE STATES, SOME");
    con_puts(TOP, 0, 4, PAL_WHITE, "SECONDS APART. EACH ONE IS A");
    con_puts(TOP, 0, 5, PAL_WHITE, "SLEEP AND A WAKE.");
    con_puts(TOP, 0, 7, PAL_WHITE, "DS: CLOSE AND OPEN THE LID.");
    con_puts(TOP, 0, 9, PAL_WHITE, "RED OR SECONDS STAND STILL:");
    con_puts(TOP, 0, 10, PAL_WHITE, "TAKE A PICTURE OF BOTH SCREENS");
    for (u32 i = 0; i < MEM_N; i++) { R32(MEM_M + 4 * i) = pat(MEM_M + 4 * i); R32(MEM_V + 4 * i) = pat(MEM_V + 4 * i); }
    /* 2.3 MB that do not pack: the save state as large as that game's (2.4 MB, not 0.37), so a Pocket still reads it out beside the 3D after the wake */
    for (u32 a = 0x02120000; a < 0x02380000; a += 4) if (a < MEM_M || a >= MEM_M + 4 * MEM_N) R32(a) = pat(a);
    R16(0x04000060) = 1; R32(0x04000350) = 0x001F0000 | 0x1C00; R16(0x04000354) = 0x7FFF; R16(0x04000610) = 0x7FFF;
    GXSTAT = 0x8000; GXSTAT = 0x80000000;                       /* (the FIFO's own interrupt as a game has it, never enabled in IE) */
    DISPSTAT = 8;
    verdict(PAL_YELLOW, "RUNNING: 45 SECONDS     ");
    start();
    IPCSYNC = 0;
    while ((IPCSYNC & 15) != A7_READY) ;
    R32(0x04000188) = 0xFFFFFFFF;
    go();
    GX(0x60) = 0xBFFF0000;
    for (u32 n = 0, l7 = 0, t7 = 0, shown = ~0u;; n++)
    {
        set = n & 1; lists(n);
        matrix(n);
        GX(0x29) = 0x001F20C0; GX(0x2A) = 7u << 26 | 3 << 23 | 4 << 20 | 3 << 16 | ((n - 1) & 3) * (TEX_N / 2); GX(0x40) = 0;
        for (u32 i = 0; i < LISTS; i++)
        {
            X[X_LIST] = i; UNTIL(!(DMA_CNT(0) >> 31 | DMA_CNT(1) >> 31 | DMA_CNT(3) >> 31), 1);
            dma_on = 1; X[DMAS]++;
            DMA_SAD(1) = LIST(i); DMA_DAD(1) = 0x04000400; DMA_CNT(1) = 0xFC400000 | list_words(i);
            if (!(i & 7)) step();                                /* FIFO words, IE and IME off and on beside it */
            UNTIL(!dma_on, 1);
            if (STOP) stop(5);
        }
        GX(0x41) = 0;
        UNTIL(!(GXSTAT & 0x08000000), 2);
        u32 p = R32(0x04000604) & 0xFFF;
        if (!polys) polys = p; else if (p != polys) { X[GXBAD]++; X[X_POLY] = p; }
        GX(0x50) = 0;
        memory(n < 2 ? 64 : 600);
        if (S7 == 1)                                            /* the lid: as a game, the two words unread */
        {
            u32 e, c = off(); send(); send(); back(c);
            UNTIL(!(GXSTAT & 0x08000000) || VCOUNT == 191, 2);
            IME_ = 0; e = IE_; IE_ = B18 | 8; IME_ = 1; POWCNT1 = 0x820E; S9 = 1;
            while (S7 == 1) wait(50);
            POWCNT1 = 0x820F; ms(waits[(WAKES - 1) & 7]);
            IME_ = 0; IE_ = e; IME_ = 1; S9 = 0; woke = frames; t7 = frames;
        }
        texture(n);
        if (O7[LOOPS] != l7) { l7 = O7[LOOPS]; t7 = frames; }
        if (frames - t7 > 120) stop(4);
        block(frames >= SIM_FRAMES);
        if (frames / 32 == shown) continue;
        shown = frames / 32; show();
        if (O9[WRONG] | O7[WRONG] | O9[BADLOCK] | O7[BADLOCK] | X[GXBAD] | X[MEMBAD] | X[SPIBAD] | X[SNDBAD]) verdict(PAL_RED, "SOMETHING IS WRONG      ");
        else if (frames >= SECONDS * 60 && !verdict_on++) verdict(PAL_GREEN, "ALL GOOD SO FAR. GOES ON");
    }
}
