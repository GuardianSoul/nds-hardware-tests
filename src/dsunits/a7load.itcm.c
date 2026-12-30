// dsunits, a7load.c's timed part: in ITCM with its data in DTCM, so that the ARM9 uses main RAM only for the kernel itself.
#include "dsunits.h"
#include "a7.h"
#include "a7load.h"

#pragma GCC optimize("Os")                                // (pocketops.nds: its ITCM is full)
static u32 kernel(int kind, u32 sad, u32 dad, u32 cnt)
{
	if (kind == LK_DMA) return bus_dma(3, sad, dad, cnt);
	u32 t0 = now32();
	if (kind == LK_MISS) for (u32 i = 0; i < 512; i++) (void)*(vu32*)(sad + 32 * i);   // 16 KiB in a 4 KiB cache: always a miss
	else while (now32() - t0 < 2000) {}
	return now32() - t0;
}
// Waits for the ARM7's ready word (its own cache line), then repeats the kernel until the ARM7's traffic is over by the clock.
void a7ld_run(int kind, vu32* ready, u32 len, u32 sad, u32 dad, u32 cnt, A7LdRes* o)
{
	ArmIrqState st = armIrqLockByPsr();
	u32 t0 = now32();
	for (;;) {
		asm volatile("mcr p15, 0, %0, c7, c6, 1" :: "r"(ready) : "memory");
		if (*ready) { o->ready = true; break; }
		if (now32() - t0 > 4 * FRAME_CYC) break;          // the ARM7 looks for commands once a frame
	}
	t0 = now32();                                         // a little after the ARM7's own start: the window ends 500 early
	const u32 stop = A7LD_LEAD + len - 500;
	while (o->ready && now32() - t0 < A7LD_LEAD + 2000) {}
	while (o->ready && now32() - t0 < stop) {
		u32 t = kernel(kind, sad, dad, cnt), end = now32() - t0;
		if (!o->first) o->first = t;                        // also when the ARM7 keeps it out to the end
		if (t == ~0u) { o->bad = true; break; }
#ifdef A7LD_CHECK                                          // a development build: the ARM7's mark, 1 while its traffic runs
		asm volatile("mcr p15, 0, %0, c7, c6, 1" :: "r"(ready) : "memory");
		if (now32() - t0 < stop) o->marks[ready[1] & 3]++;
		else o->after = ready[1];
#endif
		if (end > stop) break;
		if (t < o->min) o->min = t;
		if (t > o->max) o->max = t;
		o->sum += t; o->reps++;
	}
	armIrqUnlockByPsr(st);
}
