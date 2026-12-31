// dstrip2: what the parts share (main.c has the description).
#pragma once
#include "../common/hwref.h"
#include "../common/gxplay.h"
#define SEC 33513982u
#define LINE_CYC 2130u
#define FRAME_CYC 560190u
#define ITCM_DATA __attribute__((section(".itcm")))

// The journal. step: false when the step was done, or was started and never finished (it hung). step_end appends and frees the rows, then
// writes "done". header: starts a file of this run.
bool step(const char* key);
void step_end(const char* key, const char* file, Buf* rows);
void header(const char* file, const char* cols);

void part_dir(void);
void part_cnt(void);
void part_route(void);
void part_pics(void);

// ---- run.itcm.c: interrupts off inside, every wait bounded ----
u32 dma_time(int ch, u32 sad, u32 dad, u32 cnt);        // an immediate DMA: from its start to its enable bit off, system cycles; ~0: it did not end
// DMA0 waits for the HBlank of `line`; `val` goes to its CNT `tick` cycles into the line. b: the timer after the store, from the line's start
typedef struct { bool ok; s32 a, b; u32 len, cnt; } Hb;  // a: the timer before the NOPs; len: cycles the store and the read behind it took; cnt: CNT read back
void hb_try(int line, u32 sad, u32 dad, u32 cnt, int tick, u32 val, Hb* r);
// Channels 0 and 1 wait for the same VBlank (cnt0 0: channel 0 is off). t0: the timer at the start of line 192
bool vb_pair(const u32 r0[3], const u32 r1[3], u16* t0);
