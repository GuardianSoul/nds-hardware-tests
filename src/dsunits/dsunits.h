// dsunits: shared declarations (main.c has the probe's description).
#pragma once
#include "../common/hwref.h"
#include "../common/gxplay.h"

#define VERSION "dsunits 1"
#define STEPS "dsunits_v1_steps.txt"
#define FRAME_CYC 559240u
#define LINE_CYC 2130u
#define ITCM_DATA __attribute__((section(".itcm")))

// HWREF_QUICK (core sims, minutes a frame): one repetition, no waits for VBlank, and only the cases named here.
#ifdef HWREF_QUICK
#define REPS_OR(n) 1
#else
#define REPS_OR(n) (n)
#endif

// One case: false when it was done, or started before a hang (journal in STEPS).
bool step(const char* key);
void step_end(const char* key, const char* file, Buf* row);   // appends and frees the row, then "done"
u16 crc16(const void* p, u32 n, u16 crc);                     // CCITT, start 0xFFFF
extern u32 g_seed;
u32 rnd(void);                                                // xorshift32 on g_seed
s32 slope_x100(u32 t1, u32 t2, u32 n1, u32 n2);

// itcm part (run.itcm.c): interrupts are off inside; every wait is bounded.
extern u32 g_itcm_timeouts;
u32 bus_str(int port, int nops, int n40);
u32 bus_dma(int ch, u32 sad, u32 dad, u32 cnt);
void bus_dma_stamp(u32 cnt, u32 dst, u16* before);
bool bus_vcount_edge(int line, u16* tm0);
bool bus_line_start(int line, u16* tm0);
u32 math_ready(int sqrt, int k);
bool cap_poll(vu32* word, u32 sentinel, int line, int gap, u16* t_edge, u16* t_seen);   // gap: cycles between reads
bool srcb_sweep(vu16* row0, int x, u16 val, int first, int rows, int d0, int step, u16* t0);

bool store_at(int line, int tick, u32 addr, u32 val, bool w32, int* at);
u32 dma_at(int line, int tick, u32 sad, u32 dad, u32 cnt);
bool dstat_burst(u16 when, int k, u16 v, u16* pre, u16* post);

void part_bus(void);
void part_disp(void);
void part_rand2d(void);
void part_gx(void);
void part_snd(void);
void part_gx_risky(void);
void part_latch(void);
void part_objw(void);
void part_a7(void);
void part_cmo(void);
void part_new(void);
void part_new2(void);
void part_gxstop(void);
void part_swp(void);
void part_a7load(void);
void part_gxbusy(void);   // after part_gx_risky: may leave the engine stuck
