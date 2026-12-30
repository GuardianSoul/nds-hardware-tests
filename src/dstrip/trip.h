// dstrip: what the trip's own parts share (main.c has the description).
#pragma once
#include "../common/hwref.h"
#include "../common/gxplay.h"
#define SEC 33513982u
#define ITCM_DATA __attribute__((section(".itcm")))

// The trip's journal. step: false when the step was done, or was started and never finished (it hung). step_end appends and frees the
// rows, then writes "done". header: starts a file of this run.
bool step(const char* key);
void step_end(const char* key, const char* file, Buf* rows);
void header(const char* file, const char* cols);

void part_gx(void);
void part_zedge(void);
void part_code(void);
void part_ime(void);
void part_sleep(void);

// ---- run.itcm.c: interrupts off inside, every wait bounded ----
typedef struct { u32 a, v; } Wr;                        // one write to a geometry port
#define GX_WMAX 240
extern Wr g_w[GX_WMAX];
#define GX_PHASES 16
// The first n writes of g_w at once; t: system cycles from the timer read before the first to the engine's busy bit off, to one cycle (the
// earliest of 16 tries whose polling starts one cycle later each time); fill: to the last write's end. false: it stayed busy
bool gx_time(u32 n, u32* t, u32* fill);
u32 code_time(void (*fn)(void), int mode);              // system cycles of fn(); 0: I-cache off, 1: on and empty, 2: on and warm
// ime.  One try: timer 2 set to overflow, k NOPs, a store of val to reg, 40 NOPs. Returns where the interrupt came: 0 = the store had not
// run yet, 1 = right behind it, 1 + i = i instructions behind it, IME_NONE. dma: DMA3 of 64 words runs meanwhile
#define IME_NONE -1000
#define IME_K 128
s32 ime_try(u32 k, u32 reg, u32 val, bool dma, u32* after);
