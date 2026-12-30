// busorder, the ARM9's timed part (run.itcm.c).
#pragma once
#include "../common/hwref.h"
#include "busorder.h"
extern u32 g_off, g_err;                   // the ARM7's timer minus the ARM9's; commands the ARM7 did not answer
extern bool g_dead;                        // it stopped answering: nothing more is asked
bool bo_calibrate(Page* g, u32* info);     // info[8]: rough offset, both edges, lines, clean marks, the offset
bool bo_pair(Page* g, u32 op9, u32 op7, s32 k, u32 dma9, u32 dma7, u32 dst, Shot* a, Shot* b);
bool bo_rate(Page* g, u32 op9, u32 op7, u32 len, const u32* adr, Rate* a, Rate* b);
bool bo_sound(Page* g, u32 on, u32 src);
bool bo_evdma(Page* g, const EvDma* e9, const EvDma* e7, u32* r9, u32* r7);
bool bo_evirq(Page* g, const EvIrq* e9, const EvIrq* e7, IrqLog* l9, IrqLog* l7);
bool bo_flag(Page* g, s32 k, u32 reg, u32* v9, u32* v7);
void bo_exit(Page* g);
