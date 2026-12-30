// dsunits, questions of 2026-12-23 :
//   new_sort   which SWAP_BUFFERS' bit 0 sorts a list of translucent polygons: the one that ends it or the one before (R209)
//   vcm_chain  a VCOUNT match on the line after the last match: is there a second interrupt?
//   vcm_live   the match set to the line under way, changed while its flag is set, and the interrupt enabled then
//   new_swp    a counter shared by both CPUs under a SWP lock, with two controls that must lose counts
//   and new2.c's: hb_arm, dstat_lines, dstat_frames, gx_stop
// Every wait is bounded. The steps that can go wrong are last: the lock test (swp.c), then gx_stop.
#include "dsunits.h"
#include <stdio.h>

#define FILE_NEW "dsunits_new.csv"

// ---- sort ----
#define CAPD ((vu16*)0x06860000)      // bank D
static void quad(int x0, int y0, int x1, int y1, u32 color, u32 id)   // 4.12 clip coordinates, W = 1; y0 is the lower edge
{
	const s16 v[4][2] = { { (s16)x0, (s16)y0 }, { (s16)x1, (s16)y0 }, { (s16)x1, (s16)y1 }, { (s16)x0, (s16)y1 } };
	gxp_put(0x29, (23u << 16) | (id << 24) | (3u << 6));               // alpha 23, both faces, no depth write
	gxp_put(0x40, 1);
	gxp_put(0x20, color);
	for (int i = 0; i < 4; i++) { gxp_put(0x23, (u16)v[i][0] | ((u32)(u16)v[i][1] << 16)); gxp_put(0x23, 0); }
	gxp_put(0x41, 0);
}
// Red first, blue second; red's lower edge is further down. Submission order draws blue last, the Y sort red.
static void pair(void) { quad(-2048, -2458, 2048, 819, 31, 1); quad(-2048, -819, 2048, 2458, 31u << 10, 2); }
static int order(Buf* b, const char* n, int second)                   // call it right after the swap
{
	gxp_capture_start(3);
	for (u32 t0 = now32(); !gxp_capture_done();) if (now32() - t0 > 3 * FRAME_CYC) { R_DISPCAP = 0; return -9; }
	static const u8 y[3] = { 96, 134, 58 };                           // both, red alone, blue alone
	u16 p[3];
	for (int i = 0; i < 3; i++) { p[i] = CAPD[y[i] * 256 + 128] & 0x7FFF; buf_printf(b, "%s,%d,%u\n", n, 10 * second + i, p[i]); }
	int r = p[0] & 31, u = p[0] >> 10;
	return p[1] == 0 || p[2] == 0 || r == u ? -1 : u > r;             // 1: submission order, 0: Y sort, -1: picture wrong
}
static void sort(void)
{
	if (!step("new_sort")) return;
	Buf b = {0};
	R_VRAMCNT(3) = 0x80;
	R_DISPCNT = (1u << 16) | (1u << 3) | (1u << 8);                   // BG0 = 3D
	R_DISP3DCNT = (3u << 12) | (1u << 3);                             // blending
	REG32(0x04000350) = (63u << 24) | (31u << 16);                    // clear: black, opaque
	REG32(0x04000354) = 0x7FFF;
	gxp_reset_geometry();
	gxp_put(0x60, (255u << 16) | (191u << 24));
	for (int full = 0; full < 2; full++) for (int prev = 0; prev < 2; prev++) for (int own = 0; own < 2; own++) {
		char n[24];
		snprintf(n, sizeof n, "sort_%s_%d%d", full ? "full" : "empty", prev, own);   // the list before; its swap, this list's swap
		bool ok = true;
		for (int i = 0; ok && i < 2; i++) { if (full) pair(); ok = gxp_swap((u32)prev); }
		if (ok) { pair(); ok = gxp_swap((u32)own); }
		int a = ok ? order(&b, n, 0) : -9;
		if (ok) { pair(); ok = gxp_swap((u32)own); }                  // the list after it: both swaps have `own`, the control
		int c = ok ? order(&b, n, 1) : -9;
		buf_printf(&b, "%s,submission_order,%d\n%s,submission_order_control,%d\n", n, a, n, c);
		if (!ok) break;
	}
	R_DISPCNT = 1u << 16;
	step_end("new_sort", FILE_NEW, &b);
}

// ---- VCOUNT match: no handler, IF is polled with the CPU's interrupts off ----
#define DSTAT REG16(0x04000004)
static void match(int line, bool ie) { DSTAT = (u16)((DSTAT & 0x18) | (ie ? 0x20 : 0) | ((line & 255) << 8) | ((line >> 8) << 7)); }
static bool to_line(int line, u32 after)                              // its start, then `after` cycles
{
	u32 t0 = now32();
	while (R_VCOUNT == line) if (now32() - t0 > 2 * FRAME_CYC) return false;
	while (R_VCOUNT != line) if (now32() - t0 > 2 * FRAME_CYC) return false;
	for (t0 = now32(); now32() - t0 < after;) {}
	return true;
}
static u32 look(void) { u32 s = DSTAT, f = R_IF; return ((s >> 2) & 1) | (((f >> 2) & 1) << 1); }   // 1: the flag, 2: IF
static void chain(void)
{
	if (!step("vcm_chain")) return;
	Buf b = {0};
	u16 keep = DSTAT;
	for (int add = 0; add < 3; add++) for (int late = 0; late < 2; late++) {     // the "handler" sets match + add: 0 is the control
		u8 at[8];
		int hits = 0, m = 50;
		ArmIrqState st = armIrqLockByPsr();
		match(300, true);
		bool ok = to_line(40, 100);
		match(m, true);
		R_IF = 4;
		for (u32 t0 = now32(); ok && now32() - t0 < FRAME_CYC - 4 * LINE_CYC;) {
			if (!(R_IF & 4)) continue;
			at[hits++] = (u8)R_VCOUNT;
			R_IF = 4;
			if (late) for (u32 t = now32(); now32() - t < 1000;) {}
			if (add) match(m += add, true);
			if (hits == 8) break;
		}
		DSTAT = keep & 0xFFF8;
		R_IF = 4;
		armIrqUnlockByPsr(st);
		buf_printf(&b, "vcm_chain%d_%s,hits,%d\n", add, late ? "late" : "early", ok ? hits : -9);
		for (int i = 0; i < hits; i++) buf_printf(&b, "vcm_chain%d_%s,line%d,%d\n", add, late ? "late" : "early", i, at[i]);
	}
	step_end("vcm_chain", FILE_NEW, &b);
}
static void live(void)
{
	// match and enable before line 50; the first write 300 cycles into it, the second (or none, -1) at 900
	static const struct { const char* n; s16 m0; u8 ie0; s16 m1; u8 ie1, byte; s16 m2; } cs[] = {
		{ "control",    50, 1, 50, 1, 0, -1 },    // the same value written again
		{ "to_current", 200, 1, 50, 1, 0, -1 },
		{ "byte",       200, 1, 50, 1, 1, -1 },   // only bits 15-8 written
		{ "away_back",  50, 1, 200, 1, 0, 50 },
		{ "enable",     50, 0, 50, 1, 0, -1 } };
	if (!step("vcm_live")) return;
	Buf b = {0};
	u16 keep = DSTAT;
	for (unsigned c = 0; c < sizeof cs / sizeof cs[0]; c++) for (int r = 0; r < REPS_OR(3); r++) {
		u32 v[10] = {0}, t;
		ArmIrqState st = armIrqLockByPsr();
		match(cs[c].m0, cs[c].ie0);
		bool ok = to_line(45, 0);
		R_IF = 4;
		ok = ok && to_line(50, 300);
		t = now32();
		v[0] = look();
		R_IF = 4;
		if (cs[c].byte) REG8(0x04000005) = (u8)cs[c].m1; else match(cs[c].m1, cs[c].ie1);
		v[1] = look();
		while (now32() - t < 200) {}
		v[2] = look();
		while (now32() - t < 600) {}
		v[3] = look();
		R_IF = 4;
		if (cs[c].m2 >= 0) match(cs[c].m2, true);
		v[4] = look();
		while (now32() - t < 800) {}
		v[5] = look();
		ok = ok && to_line(51, 100); v[6] = look();
		ok = ok && to_line(52, 100); v[7] = look();
		R_IF = 4;
		ok = ok && to_line(50, 100); v[8] = look();                   // the next frame
		ok = ok && to_line(51, 100); v[9] = look();
		DSTAT = keep & 0xFFF8;
		R_IF = 4;
		armIrqUnlockByPsr(st);
		buf_printf(&b, "vcm_%s,ok%d,%d\n", cs[c].n, r, ok);
		for (int i = 0; i < 10; i++) buf_printf(&b, "vcm_%s,%d,%lu\n", cs[c].n, 10 * r + i, (unsigned long)v[i]);
	}
	step_end("vcm_live", FILE_NEW, &b);
}

void part_new(void)
{
	hw_csv_header(FILE_NEW, "case,index,value\n");
	chain();
	live();
	part_new2();                     // new2.c
	sort();
#ifndef NO_A7LOAD                    // pocketops.nds
	part_a7load();                   // a7load.c
#endif
	part_swp();                      // swp.c; a split SWP can leave its lock taken, the loops then give up
	part_gxstop();                   // new2.c; last: a list broken off in the geometry engine
}
