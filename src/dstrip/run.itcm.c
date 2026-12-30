// dstrip, the timed parts: ITCM code with its data in ITCM and DTCM.
#include "trip.h"

// ---- geometry ----
Wr g_w[GX_WMAX] ITCM_DATA;
__attribute__((naked, noinline, aligned(32))) static u32 shot(const Wr* w, u32 n, u32 nops, u32* fill)   // ~0: still busy
{
	asm volatile("push {r4-r8, lr}\n mov r12, #0x04000000\n add r6, r12, #0x100\n rsb r2, r2, #32\n"
	             "ldrh r7, [r6]\n"
	             "1: ldmia r0!, {r4, r5}\n str r5, [r4]\n subs r1, r1, #1\n bne 1b\n"
	             "ldrh r8, [r6]\n"
	             "add pc, pc, r2, lsl #2\n mov r0, r0\n .rept 32\n mov r0, r0\n .endr\n"
	             "mov lr, #0x10000\n"
	             "2: ldr r4, [r12, #0x600]\n tst r4, #0x08000000\n beq 3f\n subs lr, lr, #1\n bne 2b\n"
	             "3: ldrh r5, [r6]\n"
	             "sub r8, r8, r7\n mov r8, r8, lsl #16\n mov r8, r8, lsr #16\n str r8, [r3]\n"
	             "sub r0, r5, r7\n mov r0, r0, lsl #16\n mov r0, r0, lsr #16\n cmp lr, #0\n mvneq r0, #0\n pop {r4-r8, pc}");
}
bool gx_time(u32 n, u32* t, u32* fill)
{
	u32 best = ~0u, f = 0;
	ArmIrqState st = armIrqLockByPsr();
	for (u32 k = 0; k < GX_PHASES; k++) {
		u32 a, i = 0;
		while ((R_GXSTAT & GXSTAT_BUSY) && ++i < 400000) {}
		if (i >= 400000) { best = ~0u; break; }
		u32 r = shot(g_w, n, 2 * k, &a);
		if (r == ~0u) { best = r; break; }
		if (r < best) best = r;
		if (a > f) f = a;
	}
	armIrqUnlockByPsr(st);
	*t = best; *fill = f;
	return best != ~0u;
}

// ---- instruction fetches ----
static inline u32 ctl_get(void) { u32 v; asm volatile("mrc p15, 0, %0, c1, c0, 0" : "=r"(v)); return v; }
static inline void ctl_set(u32 v) { asm volatile("mcr p15, 0, %0, c1, c0, 0" :: "r"(v) : "memory"); }
u32 code_time(void (*fn)(void), int mode)
{
	ArmIrqState st = armIrqLockByPsr();
	u32 c = ctl_get();
	asm volatile("mcr p15, 0, %0, c7, c5, 0" :: "r"(0) : "memory");
	if (mode == 0) ctl_set(c & ~(1u << 12));
	if (mode == 2) fn();
	asm volatile("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");
	u32 t0 = now32();
	fn();
	u32 t = now32() - t0;
	ctl_set(c);
	armIrqUnlockByPsr(st);
	return t;
}

// ---- interrupts around a store to IME, IE or IF; through the BIOS and its handler word, as in games ----
extern volatile u32 __irq_vector[];
static vu32 s_at ITCM_DATA, s_n ITCM_DATA;
__attribute__((naked, noinline, aligned(32))) static void handler(void)
{
	asm volatile("ldr r0, =s_at\n ldr r1, [sp, #0x14]\n str r1, [r0]\n"          // the BIOS pushed r0-r3, r12, lr
	             "ldr r0, =s_n\n ldr r1, [r0]\n add r1, r1, #1\n str r1, [r0]\n"
	             "mov r0, #0x04000000\n add r0, r0, #0x200\n mov r1, #0\n strh r1, [r0, #-0xF6]\n mov r1, #0x20\n str r1, [r0, #0x14]\n ldr r1, [r0, #0x14]\n bx lr\n .ltorg");
}
extern const u32 ime_store[];
__attribute__((naked, noinline, aligned(32))) static void ime_run(u32 k, u32 reg, u32 val, u32 dmacnt)   // interrupts on, registers only
{
	asm volatile("push {r4-r8, lr}\n mrs r8, cpsr\n mov r12, #0x04000000\n add r5, r12, #0x100\n mov r6, #0x00C00000\n orr r6, r6, #0x0000FF00\n"
	             "orr r6, r6, #0xE0\n mov r4, #0\n rsb r0, r0, #128\n bic r7, r8, #0x80\n msr cpsr_c, r7\n"
	             "str r6, [r5, #8]\n strh r4, [r5, #8]\n"   // timer 2: overflow 32 cycles on, interrupt; the next one 65,536 later
	             "cmp r3, #0\n strne r3, [r12, #0xDC]\n"
	             "add pc, pc, r0, lsl #2\n mov r0, r0\n .rept 128\n mov r0, r0\n .endr\n"
	             ".global ime_store\n ime_store: str r2, [r1]\n .rept 40\n mov r0, r0\n .endr\n"
	             "msr cpsr_c, r8\n mov r6, #0\n str r6, [r5, #8]\n pop {r4-r8, pc}");
}
s32 ime_try(u32 k, u32 reg, u32 val, bool dma, u32* after)
{
	ArmIrqState st = armIrqLockByPsr();
	u32 ie = REG32(0x04000210), ime = REG32(0x04000208), vec = __irq_vector[0], c = ctl_get();
	ctl_set(c | 1u << 13);
	REG32(0x04000208) = 0;
	REG32(0x04000108) = 0;
	REG32(0x04000210) = 0x20;
	REG32(0x04000214) = 0x20;
	__irq_vector[0] = (u32)handler;
	s_n = 0; s_at = 0;
	REG32(0x04000208) = 1;
	ime_run(k, reg, val, dma ? 1u << 31 | 1u << 26 | 64 : 0);
	*after = (REG32(0x04000214) >> 5 & 1) | s_n << 1;           // the request left standing, and how many interrupts came
	for (u32 i = 0; REG32(0x040000DC) >> 31 && i < 100000; i++) {}
	REG32(0x04000208) = 0;
	REG32(0x04000214) = 0x20;
	__irq_vector[0] = vec;
	ctl_set(c);
	REG32(0x04000210) = ie; REG32(0x04000208) = ime;
	armIrqUnlockByPsr(st);
	return s_n ? ((s32)(s_at - 4) - (s32)(u32)ime_store) / 4 : IME_NONE;
}
