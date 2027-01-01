// dstrip3, the matrix reads' kernels: 32 times the same body in a loop, in ITCM. n: rounds, p: what is read, q: where an STM goes (the DTCM).
#include "d3.h"
#define K(name, body) __attribute__((target("arm"), noinline, aligned(32))) static void name(u32 n, u32 p, u32 q) { \
	asm volatile("1:\n.rept 32\n" body "\n.endr\n subs %0, %0, #1\n bne 1b\n" : "+r"(n), "+r"(p), "+r"(q) :: "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "cc", "memory"); }
K(k_none, "")
K(k_nop, "mov r3, r3")
K(k_ldr, "ldr r3, [%1]")
K(k_ldm8, "ldmia %1, {r3-r10}")
K(k_ldm8x2, "ldmia %1, {r3-r10}\n stmia %2, {r3-r10}\n ldmia %1, {r3-r10}\n stmia %2, {r3-r10}")
K(k_9, "ldmia %1, {r3-r10}\n ldr r3, [%1, #32]")
K(k_9st, "ldmia %1, {r3-r10}\n stmia %2, {r3-r10}\n ldr r3, [%1, #32]\n str r3, [%2, #32]")
u32 mrd_time(int k, u32 p, u32 rounds)
{
	static void (*const f[])(u32, u32, u32) = { k_none, k_nop, k_ldr, k_ldm8, k_ldm8x2, k_9, k_9st };
	u32 q[10];
	ArmIrqState st = armIrqLockByPsr();
	u32 t = now32();
	f[k](rounds, p, (u32)q);
	t = now32() - t;
	armIrqUnlockByPsr(st);
	return t;
}
