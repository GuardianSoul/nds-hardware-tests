// busorder: what both CPUs' programs share (main.c has the probe's description).
#pragma once
#define BO_CH PxiChannel_User0
#define BO_MAGIC 0x4F425553u
#define LINE_CYC 2130u
#define FRAME_CYC (263u * LINE_CYC)

// commands to the ARM7, one at a time through the page: the ARM9 raises seq, the ARM7 does it and copies seq to ack
enum { C_TIME, C_EDGE, C_SHOT, C_RATE, C_SOUND, C_EVDMA, C_EVIRQ, C_FLAG, C_EXIT };
// one access (shots). FILL: a cached load, the ARM9 only. DMA: channel 3, main to main, DMA_SHOT words
enum { OP_NONE, OP_LDR, OP_STR, OP_SWP, OP_LDM, OP_STM, OP_FILL, OP_DMA };
#define DMA_SHOT 16u
#define QUIET 1500u                // so long after its time each CPU stays out of main RAM: the other one's access may still run
#define QUIET_RATE 10000u
// loads that run for a while (rate). MIX: a DMA of 64 words, then 16 loads. VRAM: the ARM9's DMA to VRAM, the ARM7's to its WRAM
enum { R_NONE, R_LDR, R_STR, R_LDM, R_STM, R_CODE, R_DMA, R_DMAV, R_MIX, R_N };   // CODE: the ARM7's code in main RAM; the ARM9: line fills
#define DMA_RATE 256u

typedef struct { u32 mask, src, dst, step, cnt, up, bg, bgw, bgsrc, bgdst; } EvDma;   // channels at VBlank, and one running over it (bg: 0-3, or 4)
typedef struct { u32 vcm, dma, src, dst; } EvIrq;
typedef volatile struct {
	u32 magic, seq, ack, cmd;
	u32 t;                       // when to begin, in the ARM7's own timer
	u32 op, len, p, val, sad, dad;
	EvDma ed; EvIrq ei;
	u32 r[40];                   // the ARM7's answer
	u32 line[8] __attribute__((aligned(32)));    // the words both go for
	u32 own9[8], own7[8];        // a word group for each alone (rate)
	u16 st[2][4][8];             // the DMAs' stamps: CPU, channel
	u32 land, id7, pad[6];
} Page;                          // in main RAM, uncached on the ARM9

typedef struct { u32 before, after, late, res; u32 v[8]; } Shot;       // TM0 (16 bits) around the access
typedef struct { u32 n, t, max, first; } Rate;                         // accesses, cycles, the longest block and the first one
typedef struct { u32 n; u32 e[8][2]; } IrqLog;                         // IF, TM0 at each handler entry
