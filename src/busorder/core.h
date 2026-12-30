// busorder, the timed part, the same source for both CPUs. Included by run.itcm.c (ARM9: code in ITCM, data in DTCM or ITCM) and arm7.c
// (code and data in the ARM7's WRAM); both are compiled as ARM code. Interrupts are off, but for ev_irq. Every wait ends by itself.
// SLED: NOPs a system cycle (ARM9: 2). FNEAR: where these functions and their data go.
#define IO16(a) (*(volatile u16*)(a))
#define IO32(a) (*(volatile u32*)(a))
#define STR2(x) #x
#define STR1(x) STR2(x)

static inline u32 now(void)
{
	u32 h = IO16(0x04000104), l = IO16(0x04000100), h2 = IO16(0x04000104);
	if (h != h2) { l = IO16(0x04000100); h = h2; }
	return h << 16 | l;
}
static inline void until(u32 t) { while ((s32)(now() - t) < 0) {} }

// ---- one access at an exact cycle: f(T, p, out, val) reads TM0 at T + a constant, does the access and reads TM0 again.
// The loop leaves 1-64 cycles, the jump into the NOPs takes the rest. A stored word i is val + i
#define SHOT(NAME, BODY, POST) __attribute__((naked, noinline, aligned(32))) static void NAME(u32 T, u32 p, Shot* o, u32 val) { asm volatile( \
	"push {r4-r11, lr}\n ldr r12, =0x04000100\n mov lr, #0\n" \
	"mov r4, r3\n add r5, r4, #1\n add r6, r4, #2\n add r7, r4, #3\n add r8, r4, #4\n add r9, r4, #5\n add r10, r4, #6\n add r11, r4, #7\n" \
	"1: ldrh r3, [r12]\n sub r3, r0, r3\n mov r3, r3, lsl #16\n mov r3, r3, asr #16\n cmp r3, #64\n bgt 1b\n" \
	"cmp r3, #0\n movlt lr, #1\n movlt r3, #0\n rsb r3, r3, #64\n add pc, pc, r3, lsl #" STR1(SLEDSH) "\n mov r0, r0\n" \
	".rept 64 * " STR1(SLED) "\n mov r0, r0\n .endr\n" \
	"ldrh r3, [r12]\n" BODY "\n ldrh r12, [r12]\n" POST "\n" \
	"str r3, [r2]\n str r12, [r2, #4]\n str lr, [r2, #8]\n add r2, r2, #16\n stmia r2, {r4-r11}\n pop {r4-r11, lr}\n bx lr\n .ltorg"); }
SHOT(sh_none, "", "")
SHOT(sh_ldr, "ldr r4, [r1]", "")
SHOT(sh_str, "str r4, [r1]", "")
SHOT(sh_swp, "swp r4, r4, [r1]", "")
SHOT(sh_ldm, "ldmia r1, {r4-r11}", "")
SHOT(sh_stm, "stmia r1, {r4-r11}", "")
SHOT(sh_dma, "str r4, [r1, #8]\n mov r6, #0x10000\n 2: ldr r5, [r1, #8]\n tst r5, #0x80000000\n beq 3f\n subs r6, r6, #1\n bne 2b\n 3:", "")
typedef void (*ShotFn)(u32, u32, Shot*, u32);
#ifdef CPU9
SHOT(sh_fill, "ldr r4, [r1]", "ldmia r1, {r4-r11}")          // the line's other words from the cache, after the second time
static ShotFn s_shot[8] NEARDATA = { sh_none, sh_ldr, sh_str, sh_swp, sh_ldm, sh_stm, sh_fill, sh_dma };
#else
static ShotFn s_shot[8] NEARDATA = { sh_none, sh_ldr, sh_str, sh_swp, sh_ldm, sh_stm, sh_none, sh_dma };
#endif
static void shot(u32 op, u32 t, u32 p, u32 val, u32 sad, u32 dad, Shot* o)
{
	if (op == OP_DMA) {
		IO32(0x040000DC) = 0; IO32(0x040000D4) = sad; IO32(0x040000D8) = dad;
		p = 0x040000D4; val = 1u << 31 | 1u << 26 | DMA_SHOT;
	}
	if ((s32)(t - now()) > 20000) until(t - 1000);
	s_shot[op](t, p, o, val);
	until(t + QUIET);
	if (op == OP_DMA && IO32(0x040000DC) >> 31) { IO32(0x040000DC) = 0; o->late |= 2; }
}

// ---- when does VCOUNT change? The first cycle at which a read sees the new line, on this CPU's own timer; *line: which line that is.
// One read a line, a cycle later each time. *clean: 1 = old up to there and new from there on
static u32 line_edge(u32* line, u32* clean)
{
	u32 v0 = IO16(0x04000006), v, t = now(), k, first = 99, bad = 0;
	Shot s;
	while ((v = IO16(0x04000006)) == v0 && now() - t < 2 * LINE_CYC) {}
	t = now();
	for (k = 0; k < 64; k++) {
		sh_ldr(t + (k + 1) * LINE_CYC + k - 40, 0x04000004, &s, 0);
		u32 is = (s.v[0] >> 16 & 511) == (v + k + 1) % 263;
		if (is && first == 99) first = k;
		if (s.late || (!is && first != 99)) bad = 1;
	}
	*clean = !bad && first > 0 && first != 99;
	*line = (v + first + 1) % 263;
	return t + (first + 1) * LINE_CYC + first - 40;
}

// ---- a load for `len` cycles from T on: blocks of straight code, the timer read between two of them
#define BLK(NAME, SEC, BODY) __attribute__((naked, noinline, aligned(32) SEC)) static void NAME(u32 p) { asm volatile(BODY "\n bx lr"); }
#define SAVED(B) "push {r4-r11}\n" B "\n pop {r4-r11}"
BLK(b_none, , ".rept 64\n mov r1, r1\n .endr")
BLK(b_ldr, , ".rept 64\n ldr r1, [r0]\n .endr")
BLK(b_str, , ".rept 64\n str r1, [r0]\n .endr")
BLK(b_ldm, , SAVED(".rept 16\n ldmia r0, {r4-r11}\n .endr"))
BLK(b_stm, , SAVED(".rept 16\n stmia r0, {r4-r11}\n .endr"))
BLK(b_mix, , ".rept 16\n ldr r1, [r0]\n .endr")
#ifdef CPU9
BLK(b_code, , ".rept 64\n ldr r1, [r0], #32\n .endr")        // 64 line fills
#else
BLK(b_code, SEC_MAIN, ".rept 64\n mov r1, r1\n .endr")
#endif
typedef void (*BlkFn)(u32);
static BlkFn s_blk[R_N] NEARDATA = { b_none, b_ldr, b_str, b_ldm, b_stm, b_code, 0, 0, b_mix };
static bool dma3(u32 sad, u32 dad, u32 cnt)
{
	IO32(0x040000DC) = 0; IO32(0x040000D4) = sad; IO32(0x040000D8) = dad; IO32(0x040000DC) = cnt | 1u << 31;
	for (u32 i = 0; IO32(0x040000DC) >> 31; i++) if (i > 200000) { IO32(0x040000DC) = 0; return false; }
	return true;
}
static void rate(u32 op, u32 t, u32 len, u32 p, u32 sad, u32 dad, Rate* o)
{
	u32 ta, tb, d, n = 0, mx = 0, first = 0, q = 0;
	u32 per = op == R_LDM || op == R_STM ? 16 : op == R_DMA || op == R_DMAV ? DMA_RATE : op == R_MIX ? 1 : 64;
	until(t);
	t = tb = now();
	do {
		ta = tb;
		if (op == R_DMA || op == R_DMAV) dma3(sad, dad, 1u << 26 | DMA_RATE);
		else {
			if (op == R_MIX) dma3(sad, dad, 1u << 26 | 64);
			s_blk[op](p + q);
#ifdef CPU9
			if (op == R_CODE) q = (q + 2048) & 0x3FFF;           // 16 KiB in a cache of 4: always a miss
#endif
		}
		tb = now(); d = tb - ta; n += per;
		if (!first) first = d;
		if (d > mx) mx = d;
	} while (tb - t < len);
	until(t + len + QUIET_RATE);                                // the other CPU may still be in its last block
	o->n = n; o->t = tb - t; o->max = mx; o->first = first;
}

// ---- several DMA channels that wait for the same VBlank (at T). A stamp is TM0 as the DMA reads it: 16 bits, source fixed
#define DM(ch) ((volatile u32*)(0x040000B0 + 12 * (ch)))
static void ev_dma(u32 t, const EvDma* e, u32* r)
{
	r[0] = r[1] = r[2] = 0;
	for (u32 i = 0; i < 4; i++) {
		u32 c = e->up ? i : 3 - i;
		if (!(e->mask >> c & 1)) continue;
		DM(c)[2] = 0; DM(c)[0] = e->src; DM(c)[1] = e->dst + c * e->step; DM(c)[2] = e->cnt | 1u << 31 | DMA_VBL;
	}
	if (e->bg < 4) {
		DM(e->bg)[2] = 0; DM(e->bg)[0] = e->bgsrc; DM(e->bg)[1] = e->bgdst;
		until(t - 1000);
		DM(e->bg)[2] = 1u << 31 | 1u << 26 | e->bgw;
		for (u32 i = 0; DM(e->bg)[2] >> 31 && i < 100000; i++) {}
		r[0] = now() - t;
	}
	until(t + 30000);
	for (u32 c = 0; c < 4; c++) { r[1] |= DM(c)[2] >> 31 << c; DM(c)[2] = 0; }
	r[2] = (s32)(now() - t) < 60000;
}

// ---- interrupts that come together at the VBlank at T: what IF shows at each entry of the handler, and when. The handler takes the lowest
// bit first, so the next entry shows when the second one had its turn. After eight entries it switches interrupts off
static IrqLog s_log NEARDATA;
__attribute__((naked, noinline, aligned(32))) static void irq_probe(void)
{
	asm volatile("mov r0, #0x04000000\n add r1, r0, #0x100\n ldrh r2, [r1]\n add r1, r0, #0x210\n ldr r3, [r1, #4]\n"
	             "push {r4, r5}\n ldr r4, [r1]\n and r3, r3, r4\n ldr r5, =s_log\n ldr r4, [r5]\n cmp r4, #8\n strcs r0, [r0, #0x208]\n"
	             "addcc r12, r5, #4\n addcc r12, r12, r4, lsl #3\n strcc r3, [r12]\n strcc r2, [r12, #4]\n add r4, r4, #1\n str r4, [r5]\n"
	             "rsb r4, r3, #0\n and r3, r3, r4\n str r3, [r1, #4]\n pop {r4, r5}\n bx lr\n .ltorg");
}
__attribute__((naked, noinline, aligned(32))) static void irq_open(u32 n)     // n turns with interrupts on, registers only
{
	asm volatile("mrs r3, cpsr\n bic r2, r3, #0x80\n msr cpsr_c, r2\n 1: subs r0, r0, #1\n bne 1b\n msr cpsr_c, r3\n bx lr");
}
static void vcm_set(u32 line, u32 bits) { IO16(0x04000004) = bits | (line & 255) << 8 | line >> 8 << 7; }
static void ev_irq(u32 t, const EvIrq* e)
{
	u32 ie = IO32(0x04000210), ime = IO32(0x04000208), vec = IRQ_VEC, ds = IO16(0x04000004) & 0xFFF8;
	IRQ_BIOS_ON;
	u32 want = 1 | (e->vcm ? 4 : 0) | (e->dma ? 0x100 : 0);
	IO32(0x04000208) = 0;
	s_log.n = 0;
	until(t - 6000);
	if (e->dma) { DM(0)[2] = 0; DM(0)[0] = e->src; DM(0)[1] = e->dst; DM(0)[2] = 1u << 31 | 1u << 30 | 1u << 26 | DMA_VBL | 64; }
	vcm_set(e->vcm ? 192 : 300, 0x08 | (e->vcm ? 0x20 : 0));
	IO32(0x04000210) = want; IO32(0x04000214) = ~0u; IRQ_VEC = (u32)irq_probe;
	until(t - 300);
	IO32(0x04000208) = 1;
	irq_open(4000);                                             // 16,000 clocks of its own CPU: at least 7,700 past T
	IO32(0x04000208) = 0;
	DM(0)[2] = 0;
	IRQ_BIOS_OFF;
	IRQ_VEC = vec; IO16(0x04000004) = ds; IO32(0x04000214) = want; IO32(0x04000210) = ie; IO32(0x04000208) = ime;
}
// ---- one look at a register at T + k, with the match on line 192 and both interrupt requests on: which flag stands first?
static void ev_flag(u32 t, s32 k, u32 reg, Shot* o)
{
	u32 ds = IO16(0x04000004) & 0xFFF8;
	until(t - 3000);
	vcm_set(192, 0x28);
	IO32(0x04000214) = 5;
	sh_ldr(t + k, reg, o, 0);
	IO16(0x04000004) = ds;
	IO32(0x04000214) = 5;
}
