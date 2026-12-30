// dsunits, a7load.c and its ITCM part.
#pragma once
enum { LK_NONE, LK_DMA, LK_MISS };                          // the ARM9 waits in ITCM; one DMA3; 512 loads, each a line fill
typedef struct { u32 reps, min, max, sum, first; bool ready, bad;
#ifdef A7LD_CHECK
	u32 marks[4], after;
#endif
} A7LdRes;   // reps: those that lie wholly inside the ARM7's traffic
void a7ld_run(int kind, vu32* ready, u32 len, u32 sad, u32 dad, u32 cnt, A7LdRes* o);
