// dsunits, the last part: is GXSTAT busy (bit 27) set inside an unfinished polygon (R212)? Single commands through their
// ports, a handful of entries at a time, so no store can meet a full FIFO. Unfinished polygons have locked up the DS's
// engine before (runs 17 and 31): every wait is bounded, the likeliest lock-ups are last, and a case that leaves the
// engine busy tries to free it and records how. If nothing frees it the part ends; a rerun goes on with the next case.
#include "dsunits.h"
#include <stdio.h>
#include <string.h>

// Steps: T Q t q = BEGIN_VTXS triangles, quads, triangle strip, quad strip; v = a vertex; E = END_VTXS; C = COLOR;
// M = MTX_MODE; S = SWAP_BUFFERS.
static const struct { const char* n; const char* s; } s_cs[] = {
	{ "gxb_tri", "Tvvvv" }, { "gxb_quad", "Qvvvvv" }, { "gxb_tstrip", "tvvvvv" }, { "gxb_color1", "TvC" }, { "gxb_mode1", "TvM" },
	{ "gxb_end1", "TvE" }, { "gxb_end2", "TvvE" }, { "gxb_begin1", "TvT" }, { "gxb_begin2", "TvvT" }, { "gxb_qstrip", "qvvvvvv" },
	{ "gxb_swap1", "TvvvTvS" }, { "gxb_swap2", "TvvvTvvS" } };
#define PORT(c) REG32(0x04000400 + 4 * (c))
static int s_v;
static void put(char c)
{
	// zigzag order: consecutive vertices make small visible triangles, strips and (bow-tie free) strip quads
	int x = -40 + 8 * (s_v >> 1), y = s_v & 1 ? 8 : 0;
	switch (c) {
	case 'T': PORT(0x40) = 0; s_v = 0; break;
	case 'Q': PORT(0x40) = 1; s_v = 0; break;
	case 't': PORT(0x40) = 2; s_v = 0; break;
	case 'q': PORT(0x40) = 3; s_v = 0; break;
	case 'v': PORT(0x24) = ((u32)x & 0x3FF) | ((u32)y << 10); s_v++; break;
	case 'E': PORT(0x41) = 0; break;
	case 'C': PORT(0x20) = 0x03E0; break;
	case 'M': PORT(0x10) = 2; break;
	case 'S': PORT(0x50) = 0; break;
	}
}
// Waits for the FIFO to be empty, then `more` cycles. Returns GXSTAT then; *last: the last time busy was seen after t0.
static u32 watch(u32 t0, u32 more, u32* last)
{
	u32 t, s, te = 0;
	bool empty = false;
	*last = 0;
	do {
		s = R_GXSTAT; t = now32() - t0;
		if (s & GXSTAT_BUSY) *last = t;
		if (!empty && (s & (1u << 26))) { empty = true; te = t; }
	} while (t < 200000 + more && !(empty && t - te >= more));
	return s;
}
static bool idle(void) { u32 l; return !(watch(now32(), 4000, &l) & GXSTAT_BUSY); }
static int freeit(void)             // 0 was idle, 1-4 that many vertices, 5 a new triangle, 6 geometry power off and on, -1 stuck
{
	if (idle()) return 0;
	for (int i = 1; i <= 4; i++) { put('v'); if (idle()) return i; }
	put('T'); put('v'); put('v'); put('v');
	if (idle()) return 5;
	R_POWCNT1 &= ~((1u << 2) | (1u << 3));
	for (u32 t = now32(); now32() - t < 10000;) {}
	R_POWCNT1 |= (1u << 2) | (1u << 3);
	R_GXSTAT = 1u << 15;
	return idle() ? 6 : -1;
}
void part_gxbusy(void)
{
	hw_csv_header("dsunits_gxbusy.csv", "case,index,value\n");
	for (unsigned c = 0; c < sizeof s_cs / sizeof s_cs[0]; c++) {
		if (!idle()) { iprintf("\x1b[18;0Hgeometry engine busy: stopped"); return; }
		if (!step(s_cs[c].n)) continue;
		Buf b = {0};
		gxp_reset_geometry();
		gxp_put(0x60, (255u << 16) | (191u << 24));
		gxp_put(0x29, (31u << 16) | (3u << 6));                   // both faces
		gxp_put(0x20, 0x7FFF);
		bool ok = gxp_wait_idle();
		buf_printf(&b, "%s,ready,%d\n", s_cs[c].n, ok);
		const char* s = s_cs[c].s;
		for (int i = 0; ok && s[i]; i++) {
			bool sw = s[i] == 'S';
			u32 rc = gxp_ramcount(), last;
			ArmIrqState st = armIrqLockByPsr();
			u32 t0 = now32();
			put(s[i]);
			u32 g = watch(t0, sw ? 3 * FRAME_CYC : 2000, &last);
			armIrqUnlockByPsr(st);
			buf_printf(&b, "%s,%d%c_busy,%d\n%s,%d%c_last_busy,%lu\n%s,%d%c_ramcount,%08lx\n", s_cs[c].n, i, s[i], (g & GXSTAT_BUSY) != 0,
			           s_cs[c].n, i, s[i], (unsigned long)last, s_cs[c].n, i, s[i], (unsigned long)gxp_ramcount());
			if (sw) buf_printf(&b, "%s,%d%c_ramcount_before,%08lx\n", s_cs[c].n, i, s[i], (unsigned long)rc);
		}
		int f = freeit();
		buf_printf(&b, "%s,freed_by,%d\n", s_cs[c].n, f);
		if (f >= 0) {                                             // leave no open polygon and an empty list behind
			put('T'); put('v'); put('v'); put('v');
			buf_printf(&b, "%s,swap_after,%d\n", s_cs[c].n, idle() && gxp_swap(0));
		}
		step_end(s_cs[c].n, "dsunits_gxbusy.csv", &b);
	}
}
