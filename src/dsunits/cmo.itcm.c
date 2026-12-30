// dsunits, cache maintenance: the harness, in ITCM with its data in DTCM, so that only the kernel (cmo.c, main RAM) and
// the lines under test are in the caches. Interrupts off, no waits.
#include "dsunits.h"
#include "cmo.h"

#pragma GCC optimize("Os")                                // (pocketops.nds: its ITCM is full)
#define MCR(v, op) asm volatile("mcr p15, 0, %0, " op :: "r"(v) : "memory")
static inline void dc_flush_all(void)                    // clean and invalidate by set/way: 4 ways, 32 sets
{
	for (u32 w = 0; w < 4; w++) for (u32 s = 0; s < 32; s++) MCR(w << 30 | s << 5, "c7, c14, 2");
	MCR(0, "c7, c10, 4");
}
static void prep(int st, u32 p, u32 other)
{
	dc_flush_all();
	u32 lines = st >= CMO_ALL_CLEAN ? 128 : 64;           // 128: every line of the cache
	if (st == CMO_OTHER || st == CMO_OTHER_DIRTY) { p = other; lines = 128; }
	if (st == CMO_I_PRESENT) { for (u32 i = 0; i < 64; i++) ((void (*)(void))(p + 32 * i))(); return; }
	if (st == CMO_ABSENT) return;
	// Set by set: the DS's replacement counter is one for the whole cache (R95), so in address order line i + 32 takes
	// line i's way and only the last 32 lines would stay
	for (u32 s = 0; s < 32; s++) for (u32 i = s; i < lines; i += 32) (void)*(vu32*)(p + 32 * i);
	if (st == CMO_DIRTY1 || st == CMO_DIRTY2 || st == CMO_ALL_DIRTY || st == CMO_OTHER_DIRTY)
		for (u32 i = 0; i < lines; i++) {
			*(vu32*)(p + 32 * i) = i;
			if (st != CMO_DIRTY1) *(vu32*)(p + 32 * i + 16) = i;
		}
	MCR(0, "c7, c10, 4");
}
// System cycles of k(arg, n) with the lines at p in state st; the kernel's own I-cache lines are warm.
u32 cmo_run(CmoFn k, u32 arg, u32 n, int st, u32 p, u32 other)
{
	ArmIrqState irq = armIrqLockByPsr();
	dc_flush_all();
	MCR(0, "c7, c5, 0");
	k(arg, n);
	prep(st, p, other);
	if (st == CMO_I_PRESENT && k != cmo_icall) k(other, n);   // the 64 lines may have taken some of the kernel's
	u32 t0 = now32();
	k(arg, n);
	u32 t = now32() - t0;
	dc_flush_all();
	armIrqUnlockByPsr(irq);
	return t;
}
// A control: calls the first instruction (bx lr) of n lines, 32 bytes apart.
void cmo_icall(u32 p, u32 n) { for (; n; n--, p += 32) ((void (*)(void))p)(); }
