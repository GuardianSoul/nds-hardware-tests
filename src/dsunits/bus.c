// dsunits, ARM9 bus part: GX port stores, DMA fills and start times, divider / square root, VRAM rules.
#include "dsunits.h"
#include <stdio.h>
#include <string.h>

#define MAINB 16384u
static u32 s_a[MAINB / 4] __attribute__((aligned(32))), s_b[MAINB / 4] __attribute__((aligned(32)));

static u16 s_st[512] __attribute__((aligned(32)));
#ifdef HWREF_QUICK
static void vbl_wait(void) {}
#else
static void vbl_wait(void) { wait_vcount(193); }
#endif
static u32 best_dma(int ch, u32 sad, u32 dad, u32 cnt)
{
	u32 m = ~0u;
	for (int i = 0; i < REPS_OR(3); i++) {
		vbl_wait();
		u32 t = bus_dma(ch, sad, dad, cnt);
		if (t == ~0u) return t;
		if (t < m) m = t;
	}
	return m;
}

static void gxstr(void)
{
	static const char* const pn[3] = { "port440", "fifo_nop", "bg0hofs" };
	static const u8 nn[6] = { 0, 1, 2, 4, 8, 16 };
	hw_csv_header("dsunits_gxstr.csv", "port,nops,t8,t40,x100_per_store\n");
	for (int p = 0; p < 3; p++) {
		char key[32]; snprintf(key, sizeof key, "gxstr_%s", pn[p]);
		if (!step(key)) continue;
		Buf b = {0};
		for (int n = 0; n < 6; n++) {
			u32 m[2] = { ~0u, ~0u };
			for (int r = 0; r < REPS_OR(4); r++) for (int k = 0; k < 2; k++) {
				u32 t = bus_str(p, n, k);
				if (t < m[k]) m[k] = t;
			}
			buf_printf(&b, "%s,%d,%lu,%lu,%ld\n", pn[p], nn[n], (unsigned long)m[0], (unsigned long)m[1],
			           (long)slope_x100(m[0], m[1], 8, 40));
		}
		step_end(key, "dsunits_gxstr.csv", &b);
	}
}

static void dmafill(void)
{
	static const struct { const char* name; u32 addr, n1, n2; } dst[] = {   // n in 32-bit words
		{ "vram_d", 0x06860000, 256, 1024 }, { "main", 0, 256, 1024 },
		{ "palette", 0x05000000, 64, 256 }, { "oam", 0x07000000, 64, 256 } };
	static const char* const sn[3] = { "main_inc", "main_fix", "dma3fill" };
	hw_csv_header("dsunits_dma.csv", "src,dst,bits,n1,n2,t1,t2,x100_per_unit\n");
	memset(s_a, 0, sizeof s_a);
	DC_FlushRange(s_a, sizeof s_a);
	REG32(0x040000EC) = 0;                       // DMA3FILL
	for (int d = 0; d < 4; d++) for (int s = 0; s < 3; s++) {
		char key[40]; snprintf(key, sizeof key, "dma_%s_%s", sn[s], dst[d].name);
		if (!step(key)) continue;
		DC_FlushRange(s_b, sizeof s_b);
		Buf b = {0};
		u32 sad = s == 2 ? 0x040000EC : (u32)s_a, dad = dst[d].addr ? dst[d].addr : (u32)s_b;
		for (int w = 1; w >= 0; w--) {           // 32-bit, then 16-bit units
			u32 c = (w ? 1u << 26 : 0) | (s ? 2u << 23 : 0);
			u32 t1 = best_dma(3, sad, dad, c | dst[d].n1), t2 = best_dma(3, sad, dad, c | dst[d].n2);
			buf_printf(&b, "%s,%s,%d,%lu,%lu,%lu,%lu,%ld\n", sn[s], dst[d].name, w ? 32 : 16, (unsigned long)dst[d].n1,
			           (unsigned long)dst[d].n2, (unsigned long)t1, (unsigned long)t2,
			           (long)slope_x100(t1, t2, dst[d].n1, dst[d].n2));
		}
		DC_InvalidateRange(s_b, sizeof s_b);
		step_end(key, "dsunits_dma.csv", &b);
	}
}

// DMA start times: every stamp is TM0 as the DMA itself reads it, stored in main RAM.
static void stamps_clear(void) { memset(s_st, 0, sizeof s_st); DC_FlushRange(s_st, sizeof s_st); }
static void dmastart(void)
{
	hw_csv_header("dsunits_dmastart.csv", "case,index,value\n");
	if (step("dmastart_now")) {
		Buf b = {0};
		for (int r = 0; r < 4; r++) {
			stamps_clear();
			u16 before;
			vbl_wait();
			bus_dma_stamp((2u << 23) | 8, (u32)s_st, &before);   // 8 16-bit units, source fixed
			DC_InvalidateRange(s_st, sizeof s_st);
			buf_printf(&b, "now_first,%d,%u\nnow_gap,%d,%u\nnow_gap7,%d,%u\n", r, (u16)(s_st[0] - before), r,
			           (u16)(s_st[1] - s_st[0]), r, (u16)(s_st[7] - s_st[0]));
		}
		step_end("dmastart_now", "dsunits_dmastart.csv", &b);
	}
	// HBlank DMA0 (one unit a line, lines 0-191), alone, then with a long DMA3 main -> main running over it.
	// Values: stamp minus the start of its line (VCOUNT's change, extrapolated by 2,130 a line).
	for (int c = 0; c < 2; c++) {
		const char* key = c ? "hbdma_under_dma3" : "hbdma_idle";
		if (!step(key)) continue;
		Buf b = {0};
		for (int r = 0; r < 2; r++) {
			stamps_clear();
			REG32(0x040000B8) = 0;
			REG32(0x040000B0) = 0x04000100;
			REG32(0x040000B4) = (u32)s_st;
			wait_vcount(230);
			REG32(0x040000B8) = (1u << 31) | (2u << 27) | (1u << 25) | (2u << 23) | 1;   // HBlank, repeat, source fixed
			u16 edge, e2;
			ArmIrqState st = armIrqLockByPsr();
			bool ok = bus_line_start(0, &edge);
			if (c && ok) {
				ok = bus_vcount_edge(20, &e2);
				u32 t = bus_dma(3, (u32)s_a, (u32)s_b, (1u << 26) | (MAINB / 4));
				u32 t2 = bus_dma(3, (u32)s_a, (u32)s_b, (1u << 26) | (MAINB / 4));
				buf_printf(&b, "%s_dma3_time,%d,%lu\n%s_dma3_time,%d,%lu\n", key, r, (unsigned long)t, key, r, (unsigned long)t2);
			}
			if (ok) bus_vcount_edge(193, &e2);
			REG32(0x040000B8) = 0;
			armIrqUnlockByPsr(st);
			DC_InvalidateRange(s_st, sizeof s_st);
			DC_InvalidateRange(s_b, sizeof s_b);
			for (int l = 0; l < 192; l += (c && l >= 16 && l < 64) ? 1 : 8)
				buf_printf(&b, "%s_r%d,%d,%d\n", key, r, l, (int)(s16)(u16)(s_st[l] - edge - l * LINE_CYC));
		}
		step_end(key, "dsunits_dmastart.csv", &b);
	}
	if (step("vbdma")) {
		Buf b = {0};
		for (int r = 0; r < 4; r++) {
			stamps_clear();
			REG32(0x040000B8) = 0;
			REG32(0x040000B0) = 0x04000100;
			REG32(0x040000B4) = (u32)s_st;
			wait_vcount(100);
			REG32(0x040000B8) = (1u << 31) | (1u << 27) | (2u << 23) | 1;                // VBlank
			u16 edge;
			ArmIrqState st = armIrqLockByPsr();
			bus_line_start(192, &edge);
			armIrqUnlockByPsr(st);
			wait_vcount(194);
			REG32(0x040000B8) = 0;
			DC_InvalidateRange(s_st, sizeof s_st);
			buf_printf(&b, "vbdma,%d,%d\n", r, (int)(s16)(u16)(s_st[0] - edge));
		}
		step_end("vbdma", "dsunits_dmastart.csv", &b);
	}
}

// Divider and square root: the smallest number of 67 MHz NOPs after the start at which the busy bit reads 0.
static void math(void)
{
	static const struct { const char* name; int sq, mode; u64 num, den; } cs[] = {
		{ "div32_small", 0, 0, 7, 3 }, { "div32_big", 0, 0, 0x7FFFFFFF, 1 }, { "div32_neg", 0, 0, (u64)-100000, 7 },
		{ "div32_by0", 0, 0, 5, 0 }, { "div32_ovf", 0, 0, 0x80000000u, 0xFFFFFFFFu },
		{ "div64_32_small", 0, 1, 7, 3 }, { "div64_32_big", 0, 1, 0x7FFFFFFFFFFFFFFFull, 1 },
		{ "div64_32_by0", 0, 1, 5, 0 }, { "div64_64_small", 0, 2, 7, 3 },
		{ "div64_64_big", 0, 2, 0x7FFFFFFFFFFFFFFFull, 3 }, { "div64_64_bigden", 0, 2, 0x7FFFFFFFFFFFFFFFull, 0x100000001ull },
		{ "div64_64_by0", 0, 2, 5, 0 },
		{ "sqrt32_small", 1, 0, 4, 0 }, { "sqrt32_big", 1, 0, 0xFFFFFFFFu, 0 }, { "sqrt32_zero", 1, 0, 0, 0 },
		{ "sqrt64_small", 1, 1, 4, 0 }, { "sqrt64_big", 1, 1, ~0ull, 0 } };
	hw_csv_header("dsunits_math.csv", "case,ready_nops,ready_any,still_busy_after,result_lo,result_hi,rem_lo,rem_hi,divcnt\n");
	if (!step("math")) return;
	Buf b = {0};
	for (unsigned i = 0; i < sizeof cs / sizeof cs[0]; i++) {
		if (cs[i].sq) {
			REG16(0x040002B0) = cs[i].mode;
			REG32(0x040002BC) = (u32)(cs[i].num >> 32); REG32(0x040002B8) = (u32)cs[i].num;
		} else {
			REG16(0x04000280) = cs[i].mode;
			REG32(0x04000290) = (u32)cs[i].num; REG32(0x04000294) = (u32)(cs[i].num >> 32);
			REG32(0x0400029C) = (u32)(cs[i].den >> 32); REG32(0x04000298) = (u32)cs[i].den;
		}
		// the store meets either phase of the 33 MHz clock: eight tries at each k. ready_nops: the first k ready every
		// time; ready_any: the first k ready at least once; late: larger k busy again (0: a clean threshold)
		int first = -1, any = -1, late = 0;
		for (int k = 0; k <= 160; k++) {
			int busy = 0;
			for (int r = 0; r < 8; r++) { busy += math_ready(cs[i].sq, k) != 0; for (volatile int z = 0; z < r; z++) {} }
			if (busy < 8 && any < 0) any = k;
			if (!busy && first < 0) first = k;
			if (busy && first >= 0) late++;
		}
		if (cs[i].sq) buf_printf(&b, "%s,%d,%d,%d,%08lx,,,,%04x\n", cs[i].name, first, any, late, (unsigned long)REG32(0x040002B4),
		                         REG16(0x040002B0));
		else buf_printf(&b, "%s,%d,%d,%d,%08lx,%08lx,%08lx,%08lx,%04x\n", cs[i].name, first, any, late,
		                (unsigned long)REG32(0x040002A0), (unsigned long)REG32(0x040002A4),
		                (unsigned long)REG32(0x040002A8), (unsigned long)REG32(0x040002AC), REG16(0x04000280));
	}
	step_end("math", "dsunits_math.csv", &b);
}

static void vramrules(void)
{
	hw_csv_header("dsunits_vram.csv", "case,index,value\n");
	if (step("overlap")) {          // banks A and B both at 0x06000000 (engine A BG)
		Buf b = {0};
		R_VRAMCNT(0) = 0x80; R_VRAMCNT(1) = 0x80;
		REG32(0x06800000) = 0x00FF1234; REG32(0x06820000) = 0x0F0F8001;
		R_VRAMCNT(0) = 0x81; R_VRAMCNT(1) = 0x81;
		buf_printf(&b, "read_both,0,%08lx\n", (unsigned long)REG32(0x06000000));
		REG32(0x06000004) = 0xCAFE5678;
		buf_printf(&b, "read_after_write,0,%08lx\n", (unsigned long)REG32(0x06000004));
		R_VRAMCNT(0) = 0x80; R_VRAMCNT(1) = 0x80;
		buf_printf(&b, "bank_a,0,%08lx\nbank_b,0,%08lx\nbank_a,1,%08lx\nbank_b,1,%08lx\n", (unsigned long)REG32(0x06800000),
		           (unsigned long)REG32(0x06820000), (unsigned long)REG32(0x06800004), (unsigned long)REG32(0x06820004));
		step_end("overlap", "dsunits_vram.csv", &b);
	}
	if (step("bytewrite")) {        // the ARM9's STRB to palette, OAM and VRAM
		Buf b = {0};
		static const struct { const char* n; u32 a; } t[] = { { "palette", 0x050003F0 }, { "oam", 0x070003F0 }, { "vram_a", 0x06800010 } };
		for (int i = 0; i < 3; i++) {
			REG32(t[i].a) = 0x11223344;
			REG8(t[i].a) = 0xAA; REG8(t[i].a + 3) = 0xBB;
			buf_printf(&b, "strb_%s,0,%08lx\n", t[i].n, (unsigned long)REG32(t[i].a));
			REG32(t[i].a) = 0;
		}
		step_end("bytewrite", "dsunits_vram.csv", &b);
	}
	if (step("slot2")) {            // GBA slot reads on the ARM9's bus, 16 and 32 bits, two wait settings
		Buf b = {0};
		u16 ex = REG16(0x04000204);
		static const u32 as[] = { 0x08000000, 0x08000002, 0x08001234, 0x0801FFFE, 0x09FFFFF0, 0x0A000000, 0x0A000101 };
		for (int w = 0; w < 2; w++) {
			REG16(0x04000204) = (ex & ~0xFFu) | (w ? 0x1F : 0);   // bit 7 clear: the slot to the ARM9
			for (unsigned i = 0; i < sizeof as / sizeof as[0]; i++) for (int k = 0; k < 2; k++) {   // DMA3: the MPU has no slot 2 region
				memset(s_st, 0x5A, 32); DC_FlushRange(s_st, 32);
				u32 t = bus_dma(3, as[i] & (k ? ~3u : ~1u), (u32)s_st, (k ? 1u << 26 : 0) | 2);
				DC_InvalidateRange(s_st, 32);
				buf_printf(&b, "slot2_time_w%d_b%d,%08lx,%lu\nslot2_w%d_b%d,%08lx,%08lx_%08lx\n", w, k ? 32 : 16, (unsigned long)as[i], (unsigned long)t,
				           w, k ? 32 : 16, (unsigned long)as[i], (unsigned long)(s_st[0] | (u32)s_st[1] << 16),
				           (unsigned long)(s_st[2] | (u32)s_st[3] << 16));
			}
		}
		REG16(0x04000204) = ex;
		step_end("slot2", "dsunits_vram.csv", &b);
	}
}

void part_bus(void)
{
	R_VRAMCNT(3) = 0x80;          // D: LCDC
	vramrules();
	math();
	dmafill();
	dmastart();
	gxstr();
}
