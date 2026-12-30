// dstrip, code in main RAM without the I-cache, and with it empty: ARM and Thumb, straight on and with a taken branch each time. The cost
// of a unit is the difference of two lengths.
// The DS without the cache: 9.00 cycles for every 32-bit fetch, so 9.00 an ARM and 4.50 a Thumb instruction, and a branch waits for its fetches.
#include "trip.h"
#include <stdio.h>
#define K(NAME, T, N, OP) __attribute__((target(T), naked, noinline, aligned(32))) static void NAME##_##N(void) { asm volatile(".rept " #N "\n " OP "\n .endr\n bx lr"); }
#define KK(NAME, T, OP) K(NAME, T, 128, OP) K(NAME, T, 512, OP)
KK(arm_nop, "arm", "mov r0, r0")
KK(thumb_nop, "thumb", "mov r8, r8")
KK(arm_b, "arm", "b 1f\n mov r0, r0\n 1:")              // over one word
KK(thumb_b, "thumb", "b 1f\n mov r8, r8\n 1:")          // over one halfword: the target is in the next word
KK(thumb_b3, "thumb", "b 1f\n mov r8, r8\n mov r8, r8\n 1:")   // the target now and then in a word's upper half
void part_code(void)
{
	static const struct { const char* n; void (*f[2])(void); } k[] = {
		{ "arm_nop", { arm_nop_128, arm_nop_512 } }, { "thumb_nop", { thumb_nop_128, thumb_nop_512 } }, { "arm_branch", { arm_b_128, arm_b_512 } },
		{ "thumb_branch", { thumb_b_128, thumb_b_512 } }, { "thumb_branch3", { thumb_b3_128, thumb_b3_512 } } };
	static const char* const mn[] = { "off", "cold", "warm" };
	header("trip_code.csv", "code,icache,n1,n2,t1min,t1max,t2min,t2max\n");
	if (!step("code")) return;
	Buf b = {0};
	for (int i = 0; i < 5; i++) for (int m = 0; m < 3; m++) {
		u32 lo[2] = { ~0u, ~0u }, hi[2] = { 0, 0 };
		for (int r = 0; r < 5; r++) for (int l = 0; l < 2; l++) {
			u32 t = code_time(k[i].f[l], m);
			if (t < lo[l]) lo[l] = t;
			if (t > hi[l]) hi[l] = t;
		}
		buf_printf(&b, "%s,%s,128,512,%lu,%lu,%lu,%lu\n", k[i].n, mn[m], (unsigned long)lo[0], (unsigned long)hi[0], (unsigned long)lo[1], (unsigned long)hi[1]);
		u32 x = (lo[1] - lo[0]) * 100 / 384;
		if (m < 2) iprintf("%s %s %lu.%02lu\n", k[i].n, mn[m], (unsigned long)(x / 100), (unsigned long)(x % 100));
	}
	step_end("code", "trip_code.csv", &b);
}
