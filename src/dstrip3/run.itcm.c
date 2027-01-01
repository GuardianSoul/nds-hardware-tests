// dstrip3, the timed code: in ITCM, so that the CPU's own instructions need no bus; interrupts are off, every wait is bounded.
#include "d3.h"
#define DMA(ch) ((vu32*)(0x040000B0 + 12 * (ch)))

u32 dma_time(int ch, u32 sad, u32 dad, u32 cnt)
{
	vu32* d = DMA(ch);
	ArmIrqState st = armIrqLockByPsr();
	d[2] = 0; d[0] = sad; d[1] = dad;
	u32 i = 0, t0 = now32();
	d[2] = cnt | 1u << 31;
	while ((d[2] >> 31) && ++i < 1000000) {}
	u32 t = now32() - t0;
	if (i >= 1000000) { d[2] = 0; t = ~0u; }
	armIrqUnlockByPsr(st);
	return t;
}
// The timer at the start of `line`: the earliest of eight polls in the eight lines before it, so that the polling loop's own period drops out.
// Returns during the line before.
static bool line_start(int line, u16* tm0)
{
	u16 best = 0;
	for (int k = 0; k < 8; k++) {
		int l = (line + 263 - 8 + k) % 263, prev = l ? l - 1 : 262;
		u32 i = 0;
		while (R_VCOUNT != prev) if (++i > 4000000) return false;
		i = 0;
		while (R_VCOUNT == prev) if (++i > 100000) return false;
		u16 t = (u16)(R_TM0 + (8 - k) * LINE_CYC);
		if (!k || (s16)(u16)(t - best) < 0) best = t;
	}
	*tm0 = best;
	return true;
}
static bool until(u16 when)
{
	for (u32 i = 0; (s16)((u16)R_TM0 - when) < 0;) if (++i > 20000) return false;
	return true;
}
bool dma_in_line(int line, int tick, u32 sad, u32 dad, u32 cnt, s32* a, s32* b)
{
	vu32* d = DMA(3);
	u16 t0 = 0, s = 0, e = 0;
	ArmIrqState st = armIrqLockByPsr();
	d[2] = 0; d[0] = sad; d[1] = dad;
	bool ok = line_start(line, &t0) && until((u16)(t0 + tick));
	if (ok) {
		s = R_TM0;
		d[2] = cnt | 1u << 31;
		u32 i = 0;
		while ((d[2] >> 31) && ++i < 20000) {}
		e = R_TM0;
		ok = i < 20000;
	}
	d[2] = 0;
	armIrqUnlockByPsr(st);
	*a = (s16)(u16)(s - t0); *b = *a + (u16)(e - s);
	return ok;
}
// From 1500 on, before the HBlank, only NOPs in ITCM until the store: a read of the timer would wait for the DMA too.
#define SLED 640                                        // NOPs of one CPU clock each, two a system cycle: 320 cycles
void hb_try(int line, u32 sad, u32 dad, u32 cnt, int tick, u32 val, Hb* r)
{
	vu32* d = DMA(0);
	u16 t0;
	u32 a, b, c, n;
	ArmIrqState st = armIrqLockByPsr();
	d[2] = 0; d[0] = sad; d[1] = dad;
	r->ok = line_start(line, &t0) && until((u16)(t0 + 200));
	if (r->ok) {
		u32 at = (u16)(t0 + tick);
		d[2] = 1u << 31 | 2u << 27 | cnt;                // the next HBlank, once
		until((u16)(t0 + 1500));
		u32 l0 = now32();
		asm volatile(
			"ldrh %0, [%4]\n"
			"sub %3, %5, %0\n"
			"mov %3, %3, lsl #17\n"                      // cycles left * 2, modulo 65,536 cycles
			"mov %3, %3, asr #16\n"
			"cmp %3, #0\n movlt %3, #0\n"
			"cmp %3, %8\n movgt %3, %8\n"
			"rsb %3, %3, %8\n"
			"add pc, pc, %3, lsl #2\n"
			"mov r0, r0\n"
			".rept 640\n mov r0, r0\n .endr\n"
			"str %6, [%7, #8]\n"
			"ldrh %1, [%4]\n"
			"ldr %2, [%7, #8]\n"
			: "=&r"(a), "=&r"(b), "=&r"(c), "=&r"(n) : "r"(0x04000100), "r"(at), "r"(val), "r"(d), "r"(SLED) : "memory", "cc");
		r->len = now32() - l0;
		r->a = (s16)(u16)(a - t0); r->b = (s16)(u16)(b - t0); r->cnt = c;
		for (u32 i = 0; (d[2] >> 31) && ++i < 20000;) {}    // still waiting or running (it starts and ends within two lines)
	}
	d[2] = 0;
	armIrqUnlockByPsr(st);
}
