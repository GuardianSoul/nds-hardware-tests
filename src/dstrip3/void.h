// dstrip3, parts void7, void9 and void_snd: what both CPUs' programs share (void.c has the description).
#pragma once
#define V_MAGIC 0x564F4944u
#define IO8(a) (*(volatile u8*)(a))
#define IO16(a) (*(volatile u16*)(a))
#define IO32(a) (*(volatile u32*)(a))
#define SEC 33513982u
#define V_NCAP 128u                                // captured samples, one every 1,024 cycles, as the channel plays them
#define V_CAPT 512u
enum { V_LOAD = 1, V_STORE, V_SND };
enum { B_ABS, B_M, B_W, B_V };                     // what `addr` is an offset from: nothing, the page's m, the ARM7's own words, bank D
typedef volatile struct {
	u32 magic, cmd, base, addr, done;              // in: addr flips bits of the base; the ARM7 sets done to V_MAGIC
	u32 sad, pnt, len, fmt, ended;                 // V_SND: words, 0 PCM8, 1 PCM16
	u32 at;                                        // out: the address that was used
	u32 val[2][2][11];                             // code in the ARM7's RAM / in main RAM; kernel 0 / 1; LDR, LDRH 0 2, LDRB 0-3, LDM4
	u32 back[2];                                   // V_STORE: the place the address could alias, then the address itself, read back
	u32 t64;                                       // 64 LDR in system cycles, without the call
	u32 zero[4];
	u32 m[4] __attribute__((aligned(32)));         // main RAM's marker
	u32 code[160] __attribute__((aligned(32)));    // the kernels, for the ARM7 to run from main RAM
	s16 cap[V_NCAP] __attribute__((aligned(32)));
	u32 end[8];                                    // behind the capture: must stay as it was
} VPage;                                           // in main RAM, uncached on the ARM9
static inline u32 v_now(void)
{
	u32 h = IO16(0x04000104), l = IO16(0x04000100), h2 = IO16(0x04000104);
	if (h != h2) { l = IO16(0x04000100); h = h2; }
	return h << 16 | l;
}
// ---- the kernels, ARM code without an absolute address. Arguments: the address, a word to read first, where the values go. Each reads the
// word K first, so that a bus that keeps its last data shows K; behind the load stand three instructions that no other kernel has, so that a bus
// that keeps the last opcode shows which one: A + 4, A + 8 or A + 12. K and the instructions differ between kernel 0 and 1
#define V_K0 0x51525354u
#define V_K1 0x61626364u
#define V_OP(n, r) (0xE1A00000u | (r) << 12 | (r))  // mov r, r
extern const u32 v_kern[], v_kern_end[];
#define V_ONE 6                                     // words of one single-load kernel; the two LDM kernels follow, then the 64 loads
#define V_LDM (2 * V_ONE * 3)
#define V_LDMW 9
#define V_T64 (V_LDM + 2 * V_LDMW)
#ifdef V_KERNELS
#define ONE(op, a, b, c) "ldr r3, [r1]\n" op " r0, [r0]\n mov " a ", " a "\n mov " b ", " b "\n mov " c ", " c "\n bx lr\n"
#define LDM(a, b, c) "push {r4-r7}\n ldr r3, [r1]\n ldmia r0, {r4-r7}\n mov " a ", " a "\n mov " b ", " b "\n mov " c ", " c "\n stmia r2, {r4-r7}\n pop {r4-r7}\n bx lr\n"
asm(".section .text.v_kern, \"ax\", %progbits\n .arm\n .align 5\n .global v_kern\n v_kern:\n"
	ONE("ldr", "r8", "r9", "r10") ONE("ldr", "r11", "r12", "r13")
	ONE("ldrh", "r8", "r9", "r10") ONE("ldrh", "r11", "r12", "r13")
	ONE("ldrb", "r8", "r9", "r10") ONE("ldrb", "r11", "r12", "r13")
	LDM("r8", "r9", "r10") LDM("r11", "r12", "r13")
	".rept 64\n ldr r2, [r0]\n .endr\n bx lr\n"
	".global v_kern_end\n v_kern_end:\n .thumb\n .text\n");
#endif
typedef u32 (*VFn)(u32 addr, const volatile u32* k, u32* out);
typedef void (*VFn4)(u32 addr, const volatile u32* k, u32* out);
static inline void v_loads(const u32* code, u32 a, int v, const volatile u32* k, volatile u32* out)
{
	u32 m4[4] = { 0 };
	VFn w = (VFn)&code[V_ONE * v], h = (VFn)&code[V_ONE * (2 + v)], b = (VFn)&code[V_ONE * (4 + v)];
	out[0] = w(a, k, 0);
	for (u32 i = 0; i < 2; i++) out[1 + i] = h(a + 2 * i, k, 0);
	for (u32 i = 0; i < 4; i++) out[3 + i] = b(a + i, k, 0);
	((VFn4)&code[V_LDM + V_LDMW * v])(a, k, m4);
	for (u32 i = 0; i < 4; i++) out[7 + i] = m4[i];
}
static inline u32 v_time(const u32* code, u32 a)     // the least of eight
{
	u32 best = ~0u, none = ~0u;
	for (int i = 0; i < 8; i++) {
		u32 t0 = v_now();
		((VFn)&code[V_T64])(a, 0, 0);
		u32 t = v_now() - t0;
		if (t < best) best = t;
		t0 = v_now();
		((VFn)&code[V_T64 + 64])(a, 0, 0);
		t = v_now() - t0;
		if (t < none) none = t;
	}
	return best - none;
}
