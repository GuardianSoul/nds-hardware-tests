// dstrip3: what the parts share (main.c has the description).
#pragma once
#include "../common/hwref.h"
#include "../common/gxplay.h"
#define LINE_CYC 2130u

// The journal. step: false when the step was done, or was started and never finished (it hung). step_end appends and frees the rows, then
// writes "done". header: starts a file of this run.
bool step(const char* key);
void step_end(const char* key, const char* file, Buf* rows);
void header(const char* file, const char* cols);

void part_oam(void);
void part_cnt(void);
void part_mrd(void);
void part_void7(void);
void part_void9(void);
void part_voidsnd(void);

// ---- run.itcm.c: interrupts off inside, every wait bounded ----
// DMA3 at once, `tick` cycles into `line`. a, b: the timer before its start and after its enable bit was seen off, from the line's start
bool dma_in_line(int line, int tick, u32 sad, u32 dad, u32 cnt, s32* a, s32* b);
u32 mrd_time(int k, u32 p, u32 rounds);                // mrd.itcm.c: `rounds` times 32 reads, system cycles
u32 dma_time(int ch, u32 sad, u32 dad, u32 cnt);        // an immediate DMA: from its start to its enable bit off, system cycles; ~0: it did not end
// DMA0 waits for the HBlank of `line`; `val` goes to its CNT `tick` cycles into the line. b: the timer after the store, from the line's start
typedef struct { bool ok; s32 a, b; u32 len, cnt; } Hb;  // a: the timer before the NOPs; len: cycles the store and the read behind it took; cnt: CNT read back
void hb_try(int line, u32 sad, u32 dad, u32 cnt, int tick, u32 val, Hb* r);
