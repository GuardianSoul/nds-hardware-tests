// dstrip3, one question in three parts (R125): what does the DS give at an address where nothing is?
//   void7     the ARM7: LDR, LDRH, LDRB and LDM, the code in its own RAM and in main RAM, 64 loads timed; stores that could reach a mirror
//   void9     the ARM9: the same, with the I-cache on and off; with the ITCM cut to 32 KB, what lies behind it; the BIOS's 64 KB
//   void_snd  sound channels that start below main RAM, one that runs into it, and others with nothing behind them
// 0, the last thing on the bus, or the memory that the address would be without its upper bits? Main RAM, the ARM7's RAM, VRAM, the palette and OAM
// hold words that occur nowhere else; void.h says how the last opcode and the last data would show. Of the BIOS's own addresses only is
// written down whether two places hold the same.
#include "d3.h"
#define V_KERNELS
#include "void.h"
#include "../common/mpu_map.h"
#include <stdio.h>
#include <string.h>

static u32 s_page[1024] __attribute__((aligned(4096)));
_Static_assert(sizeof(VPage) <= sizeof s_page, "the page is 4 KiB");
static VPage* const g = (VPage*)s_page;
static u32 s_kl[2][8] __attribute__((aligned(32)));
#define CACHED_M 0xA1A2A3A4u
static const u32 s_mark[4] = { CACHED_M, 0xA5A6A7A8, 0xA9AAABAC, 0xADAEAFB0 };

static void dead(const char* what)                      // the ARM7 also serves the card, so nothing can be written any more
{
	iprintf("\n\nSTUCK at %s.\nSwitch the DS off and start this\nagain: it goes on behind it.\n", what);
	for (;;) swiWaitForVBlank();
}
static void page_fill(void)
{
	memset(s_page, 0, sizeof s_page);
	for (int i = 0; i < 4; i++) g->m[i] = s_mark[i];
	for (u32 i = 0; i < (u32)(v_kern_end - v_kern); i++) g->code[i] = v_kern[i];
	for (int i = 0; i < 8; i++) g->end[i] = 0x5A5A5A5A;
	g->magic = V_MAGIC;
}
static void ask(const char* key)                        // the page goes to memory, the ARM7 works, the page comes back
{
	g->done = 0;
	DC_FlushRange(s_page, sizeof s_page);
	pxiSend(PxiChannel_User0, (u32)s_page);
	for (u32 t0 = now32();;) {
		for (u32 t = now32(); now32() - t < 20000;) {}     // off the bus while it measures
		DC_InvalidateRange(s_page, sizeof s_page);
		if (g->done == V_MAGIC) return;
		if (now32() - t0 > SEC) dead(key);
	}
}
typedef struct { const char* n; u8 base; u32 a; } Place;
static void row(Buf* b, const char* cpu, const Place* p, u32 at, const char* how, int v, const volatile u32* r, u32 t64)
{
	buf_printf(b, "%s,%s,%08lx,%s,%d", cpu, p->n, (unsigned long)at, how, v);
	for (int i = 0; i < 11; i++) buf_printf(b, i < 1 || i > 6 ? ",%08lx" : i < 3 ? ",%04lx" : ",%02lx", (unsigned long)r[i]);
	buf_printf(b, ",%ld\n", (long)(s32)t64);
}
#define COLS "cpu,place,address,code,kernel,ldr,ldrh0,ldrh2,ldrb0,ldrb1,ldrb2,ldrb3,ldm0,ldm1,ldm2,ldm3,cycles64\n"
#define SCOLS "cpu,place,address,alias,itself\n"

void part_void7(void)
{
	static const Place ld[] = { { "main", B_M, 0 }, { "wram", B_W, 0 }, { "vram", B_V, 0 },                  // the controls
		{ "main|1", B_M, 1u << 28 }, { "main|2", B_M, 2u << 28 }, { "main|8", B_M, 8u << 28 }, { "main|F", B_M, 15u << 28 }, { "wram|1", B_W, 1u << 28 },
		{ "vram|1", B_V, 1u << 28 }, { "timer|1", B_ABS, 0x14000100 }, { "main>0C", B_M, 0x0E000000 }, { "00004000", B_ABS, 0x4000 }, { "00007FF0", B_ABS, 0x7FF0 },
		{ "00008000", B_ABS, 0x8000 }, { "0000A000", B_ABS, 0xA000 }, { "00010000", B_ABS, 0x10000 }, { "00018000", B_ABS, 0x18000 }, { "00100000", B_ABS, 0x100000 },
		{ "00FFFFF0", B_ABS, 0xFFFFF0 }, { "01000000", B_ABS, 0x1000000 }, { "05000000", B_ABS, 0x5000000 }, { "07000000", B_ABS, 0x7000000 },
		{ "0B000000", B_ABS, 0xB000000 }, { "10000000", B_ABS, 0x10000000 }, { "FFFF0000", B_ABS, 0xFFFF0000 } };
	static const Place st[] = { { "main", B_M, 0 }, { "main|1", B_M, 1u << 28 }, { "main|8", B_M, 8u << 28 }, { "main>0C", B_M, 0x0E000000 },
		{ "wram|1", B_W, 1u << 28 }, { "vram|1", B_V, 1u << 28 } };
	header("d3_void.csv", COLS);
	header("d3_store.csv", SCOLS);
	R_VRAMCNT(3) = 0x80;
	for (int i = 0; i < 4; i++) ((vu32*)0x06860000)[i] = 0xC1C2C3C4u + 0x04040404u * i;
	R_VRAMCNT(3) = 0x82;                                // bank D: the ARM7's 0x06000000
	for (unsigned i = 0; i < sizeof ld / sizeof ld[0]; i++) {
		char key[32];
		snprintf(key, sizeof key, "void7_%s", ld[i].n);
		if (!step(key)) continue;
		Buf b = {0};
		page_fill();
		g->cmd = V_LOAD; g->base = ld[i].base; g->addr = ld[i].a;
		ask(key);
		for (int f = 0; f < 2; f++) for (int v = 0; v < 2; v++) row(&b, "arm7", &ld[i], g->at, f ? "main" : "wram", v, g->val[f][v], g->t64);
		step_end(key, "d3_void.csv", &b);
	}
	for (unsigned i = 0; i < sizeof st / sizeof st[0]; i++) {
		char key[32];
		snprintf(key, sizeof key, "store7_%s", st[i].n);
		if (!step(key)) continue;
		Buf b = {0};
		page_fill();
		g->cmd = V_STORE; g->base = st[i].base; g->addr = st[i].a;
		ask(key);
		buf_printf(&b, "arm7,%s,%08lx,%08lx,%08lx\n", st[i].n, (unsigned long)g->at, (unsigned long)g->back[0], (unsigned long)g->back[1]);
		step_end(key, "d3_store.csv", &b);
	}
	R_VRAMCNT(3) = 0x80;
}

// ---- the ARM9 ----
static inline u32 ctl(void) { u32 v; asm volatile("mrc p15, 0, %0, c1, c0, 0" : "=r"(v)); return v; }
static inline void ctl_set(u32 v) { asm volatile("mcr p15, 0, %0, c1, c0, 0" :: "r"(v) : "memory"); }
static inline u32 itcm(void) { u32 v; asm volatile("mrc p15, 0, %0, c9, c1, 1" : "=r"(v)); return v; }
static inline void itcm_set(u32 v) { asm volatile("mcr p15, 0, %0, c9, c1, 1" :: "r"(v) : "memory"); }
static inline void line_drop(const void* p) { asm volatile("mcr p15, 0, %0, c7, c6, 1" :: "r"(p) : "memory"); }
#define ICACHE (1u << 12)
// ARM code: CP15 has no Thumb form. Everything here and below it is in main RAM, the stack in the DTCM: the ITCM may be cut.
__attribute__((target("arm"), noinline)) static bool loads9(u32 a, bool cut, u32 val[2][2][11], u32* t64)
{
	HwUncachedMap mp;
	ArmIrqState st = armIrqLockByPsr();
	bool ok = hw_uncached_begin(&mp, a & ~0xFFFu, CP15_PU_4K);
	if (ok) {
		u32 c = ctl(), it = itcm();
		if (cut) itcm_set(6u << 1);                         // 32 KB from 0 on
		for (int r = 0; r < 2; r++) for (int ic = 0; ic < 2; ic++) for (int v = 0; v < 2; v++) {       // the second round has the code in the I-cache
			ctl_set(ic ? c & ~ICACHE : c | ICACHE);
			u32 m4[4];
			u32* o = val[ic][v];
			for (int i = 0; i < 7; i++) {
				const u32* f = &v_kern[V_ONE * ((i > 2 ? 4 : i ? 2 : 0) + v)];
				line_drop(s_kl[v]);                          // so that K comes over the bus
				o[i] = ((VFn)f)(a + (i > 2 ? i - 3 : i == 2 ? 2 : 0), s_kl[v], 0);
			}
			line_drop(s_kl[v]);
			((VFn4)&v_kern[V_LDM + V_LDMW * v])(a, s_kl[v], m4);
			for (int i = 0; i < 4; i++) o[7 + i] = m4[i];
		}
		ctl_set(c | ICACHE);
		*t64 = v_time(v_kern, a);
		ctl_set(c);
		itcm_set(it);
		hw_uncached_end(&mp);
	}
	armIrqUnlockByPsr(st);
	return ok;
}
__attribute__((target("arm"), noinline)) static bool store9(u32 a, vu32* alias, u32 back[2])
{
	HwUncachedMap mp;
	ArmIrqState st = armIrqLockByPsr();
	bool ok = hw_uncached_begin(&mp, a & ~0xFFFu, CP15_PU_4K);
	if (ok) {
		*(vu32*)a = 0xD1D2D3D4;
		back[1] = *(vu32*)a;
		DC_InvalidateRange((void*)alias, 32);
		back[0] = *alias;
		hw_uncached_end(&mp);
	}
	armIrqUnlockByPsr(st);
	return ok;
}
__attribute__((target("arm"), noinline)) static bool bios9(u32 off, int n[3])     // 64 words there: as at the BIOS's start plus the same 12 bits, zero, others
{
	HwUncachedMap mp;
	static u32 a[64], c[64];
	n[0] = n[1] = n[2] = 0;
	for (int k = 0; k < 2; k++) {
		ArmIrqState st = armIrqLockByPsr();
		u32 p = 0xFFFF0000u | (k ? off : off & 0xFFF);
		bool ok = hw_uncached_begin(&mp, p & ~0xFFFu, CP15_PU_4K);
		if (ok) {
			for (int i = 0; i < 64; i++) (k ? c : a)[i] = ((vu32*)p)[i];
			hw_uncached_end(&mp);
		}
		armIrqUnlockByPsr(st);
		if (!ok) return false;
	}
	for (int i = 0; i < 64; i++) n[c[i] == a[i] ? 0 : c[i] ? 2 : 1]++;
	memset(a, 0, sizeof a); memset(c, 0, sizeof c);
	return true;
}
void part_void9(void)
{
	enum { N_M, N_V, N_P, N_O, N_A };
	static const struct { const char* n; u8 base; bool cut; u32 a; } ld[] = { { "main", N_M, 0, 0 }, { "vram", N_V, 0, 0 },
		{ "main|1", N_M, 0, 1u << 28 }, { "main|2", N_M, 0, 2u << 28 }, { "main|8", N_M, 0, 8u << 28 }, { "main|F", N_M, 0, 15u << 28 }, { "main>0C", N_M, 0, 0x0E000000 },
		{ "timer|1", N_A, 0, 0x14000100 }, { "palette|1", N_P, 0, 1u << 28 }, { "vram|1", N_V, 0, 1u << 28 }, { "oam|1", N_O, 0, 1u << 28 },
		{ "0B000000", N_A, 0, 0xB000000 }, { "10000000", N_A, 0, 0x10000000 }, { "18000000", N_A, 0, 0x18000000 }, { "80000000", N_A, 0, 0x80000000 },
		{ "FFFE0000", N_A, 0, 0xFFFE0000 }, { "FFFEFFF0", N_A, 0, 0xFFFEFFF0 }, { "00008000", N_A, 1, 0x8000 }, { "00100000", N_A, 1, 0x100000 },
		{ "01000000", N_A, 1, 0x1000000 } };
	static const struct { const char* n; u32 hi; } st[] = { { "main|1", 1u << 28 }, { "main|8", 8u << 28 }, { "main>0C", 0x0E000000 } };
	static const u16 bo[] = { 0x0800, 0x1000, 0x4000, 0x7000, 0x8000, 0xF000 };
	header("d3_void.csv", COLS);
	header("d3_store.csv", SCOLS);
	header("d3_bios.csv", "offset,same,zero,other\n");
	R_VRAMCNT(3) = 0x80;
	for (int i = 0; i < 4; i++) {
		((vu32*)0x06860000)[i] = 0xC1C2C3C4u + 0x04040404u * i;
		((vu32*)0x05000100)[i] = 0x71727374u + 0x04040404u * i;
		((vu32*)0x07000000)[2 * i] = ((vu32*)0x07000000)[2 * i + 1] = 0x31323334u;
	}
	for (int i = 0; i < 8; i++) { s_kl[0][i] = V_K0; s_kl[1][i] = V_K1; }
	DC_FlushRange(s_kl, sizeof s_kl);
	const u32 from[5] = { (u32)g->m, 0x06860000, 0x05000100, 0x07000000, 0 };
	for (unsigned i = 0; i < sizeof ld / sizeof ld[0]; i++) {
		char key[32];
		snprintf(key, sizeof key, "void9_%s", ld[i].n);
		if (!step(key)) continue;
		Buf b = {0};
		page_fill();
		DC_FlushRange(s_page, sizeof s_page);
		static u32 val[2][2][11];
		u32 t64 = 0, at = from[ld[i].base] ^ ld[i].a;
		const Place p = { ld[i].n, 0, 0 };
		if (!loads9(at, ld[i].cut, val, &t64)) buf_printf(&b, "# no free MPU region\n");
		else for (int f = 0; f < 2; f++) for (int v = 0; v < 2; v++) row(&b, "arm9", &p, at, f ? "uncached" : "cached", v, val[f][v], t64);
		step_end(key, "d3_void.csv", &b);
	}
	for (unsigned i = 0; i < sizeof st / sizeof st[0]; i++) {
		char key[32];
		snprintf(key, sizeof key, "store9_%s", st[i].n);
		if (!step(key)) continue;
		Buf b = {0};
		u32 back[2] = { 0, 0 };
		page_fill();
		DC_FlushRange(s_page, sizeof s_page);
		const u32 at = (u32)g->m ^ st[i].hi;
		bool ok = store9(at, g->m, back);
		if (!ok) buf_printf(&b, "# no free MPU region\n");
		else buf_printf(&b, "arm9,%s,%08lx,%08lx,%08lx\n", st[i].n, (unsigned long)at, (unsigned long)back[0], (unsigned long)back[1]);
		step_end(key, "d3_store.csv", &b);
	}
	if (step("bios9")) {
		Buf b = {0};
		for (unsigned i = 0; i < sizeof bo / sizeof bo[0]; i++) {
			int n[3];
			if (bios9(bo[i], n)) buf_printf(&b, "%04x,%d,%d,%d\n", bo[i], n[0], n[1], n[2]);
		}
		step_end("bios9", "d3_bios.csv", &b);
	}
	for (int i = 0; i < 128; i++) ((vu32*)0x07000000)[2 * i] = 1u << 9;
}

void part_voidsnd(void)
{
	static const struct { const char* n; u32 sad; } cs[] = { { "main", 0 }, { "00000000", 0 }, { "00004000", 0x4000 }, { "00010000", 0x10000 }, { "00800000", 0x800000 },
		{ "01000000", 0x1000000 }, { "01FFC000", 0x1FFC000 }, { "01FFFFF0", 0x1FFFFF0 }, { "01FFFFF8", 0x1FFFFF8 }, { "05000000", 0x5000000 }, { "07000000", 0x7000000 } };
	static u32 smp[16] __attribute__((aligned(32))), old[16];
	u32* const low = (u32*)0x02000000;                    // the program starts at 0x02001000; what stands here comes back after each step
	header("d3_vsnd.csv", "place,bits,ended,behind,nonzero,samples\n");
	for (int i = 0; i < 16; i++) smp[i] = 0x11223344u + 0x01010101u * i;      // no byte and no halfword twice in a row
	DC_FlushRange(smp, sizeof smp);
	for (unsigned i = 0; i < sizeof cs / sizeof cs[0]; i++) {
		char key[32];
		snprintf(key, sizeof key, "vsnd_%s", cs[i].n);
		if (!step(key)) continue;
		Buf b = {0};
		ArmIrqState st = armIrqLockByPsr();
		for (int k = 0; k < 16; k++) { old[k] = low[k]; low[k] = smp[k]; }
		DC_FlushRange(low, 64);
		armIrqUnlockByPsr(st);
		for (u32 f = 0; f < 2; f++) {
			page_fill();
			g->cmd = V_SND; g->sad = i ? cs[i].sad : (u32)smp; g->pnt = 0; g->len = 12; g->fmt = f;
			for (u32 k = 0; k < V_NCAP; k++) g->cap[k] = 0x5A5A;
			ask(key);
			int nz = 0, behind = 1;
			for (u32 k = 0; k < V_NCAP; k++) nz += g->cap[k] != 0;
			for (int k = 0; k < 8; k++) behind &= g->end[k] == 0x5A5A5A5A;
			buf_printf(&b, "%s,%d,%lu,%d,%d,", cs[i].n, f ? 16 : 8, (unsigned long)g->ended, behind, nz);
			if (i == 1) buf_printf(&b, "-");                // the BIOS: only how many are not zero
			else for (u32 k = 0; k < 64; k++) buf_printf(&b, "%04x", (u16)g->cap[k]);
			buf_printf(&b, "\n");
		}
		for (int k = 0; k < 16; k++) low[k] = old[k];
		DC_FlushRange(low, 64);
		step_end(key, "d3_vsnd.csv", &b);
	}
}
