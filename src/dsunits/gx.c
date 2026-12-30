// dsunits, geometry part: the sustained cost of each operation. One case is one body repeated n1 and n2 times in one
// display list, packed four commands a word and sent by DMA1 in GX FIFO mode as games do; the difference divided by
// n2 - n1 is the cost of one body. Two end times: t_busy (DMA done, GXSTAT idle, FIFO empty) and t_last (the last
// change of RAM_COUNT; every list ends in one marker triangle). On the DS both are the engine; on the Pocket GXSTAT
// follows the DS timing model and t_last is the core's own engine.
#include "dsunits.h"
#include <stdio.h>
#include <string.h>

#define MAXC 24000
#define MAXP 60000
static u8 s_c[MAXC], s_np[MAXC];
static u32 s_p[MAXP], s_w[MAXC / 4 + MAXP + 8] __attribute__((aligned(32)));
static int s_nc, s_npar;
static bool s_over;
static void cmdn(u8 c, int np, const u32* p)
{
	if (s_nc >= MAXC || s_npar + np > MAXP) { s_over = true; return; }
	s_c[s_nc] = c; s_np[s_nc++] = (u8)np;
	for (int i = 0; i < np; i++) s_p[s_npar++] = p[i];
}
static void c0(u8 c) { cmdn(c, 0, NULL); }
static void c1(u8 c, u32 v) { cmdn(c, 1, &v); }
static u32 pack(void)
{
	u32 nw = 0; int pi = 0;
	for (int i = 0; i < s_nc;) {
		u32 h = nw++, cmds = 0; int first = i, n = 0;
		for (; n < 4 && i < s_nc; i++) cmds |= (u32)s_c[i] << (8 * n++);
		s_w[h] = cmds;
		for (int j = first; j < i; j++) for (int q = 0; q < s_np[j]; q++) s_w[nw++] = s_p[pi++];
	}
	return nw;
}
static bool send(u32 words, u32* t_busy, u32* t_last)
{
	DC_FlushRange(s_w, words * 4);
	REG32(0x040000BC) = (u32)s_w;
	REG32(0x040000C0) = 0x04000400;
	u32 rc0 = gxp_ramcount(), last = 0, busy_t = 0;
	u32 t0 = now32();
	REG32(0x040000C4) = (1u << 31) | (1u << 26) | (7u << 27) | (2u << 21) | words;
	for (;;) {
		u32 rc = gxp_ramcount(), t = now32() - t0;
		if (rc != rc0) { rc0 = rc; last = t; }
		if (!busy_t && !(REG32(0x040000C4) >> 31)) {
			u32 s = R_GXSTAT;
			if (!(s & GXSTAT_BUSY) && GXSTAT_LEVEL(s) == 0) busy_t = t ? t : 1;
		}
		if (busy_t && t - busy_t > 40000 && t - last > 40000) break;
		if (t > 20u * FRAME_CYC) {               // a stuck engine: stop the DMA, clear the error, give up
			REG32(0x040000C4) = 0; gxp_timeouts++; R_GXSTAT = 1u << 15; return false;
		}
	}
	*t_busy = busy_t; *t_last = last;
	return true;
}

#define ONE 4096
static u32 v16a(s32 x, s32 y) { return ((u32)x & 0xFFFF) | ((u32)y << 16); }
static void vtx16(s32 x, s32 y, s32 z) { u32 p[2] = { v16a(x, y), (u32)z & 0xFFFF }; cmdn(0x23, 2, p); }
static void vtx10(s32 x, s32 y, s32 z) { c1(0x24, (((u32)x >> 6) & 0x3FF) | ((((u32)y >> 6) & 0x3FF) << 10) | ((((u32)z >> 6) & 0x3FF) << 20)); }
static const u32 s_id[16] = { ONE, 0, 0, 0, 0, ONE, 0, 0, 0, 0, ONE, 0, 0, 0, 0, ONE };
static const u32 s_id43[12] = { ONE, 0, 0, 0, ONE, 0, 0, 0, ONE, 0, 0, 0 };
static const u32 s_id33[9] = { ONE, 0, 0, 0, ONE, 0, 0, 0, ONE };
static const u32 s_zero3[3] = { 0, 0, 0 }, s_one3[3] = { ONE, ONE, ONE };
#define NRM_FRONT (0x1FFu << 20)          // (0, 0, +1)

enum { F_V16, F_V10, F_XY, F_DIFF };
// Screen position of body i: a field of small triangles that all stay on screen (clip space, w = 1).
static void place(int i, s32* x, s32* y, s32* z)
{
	*x = -3900 + (i * 233) % 7500; *y = -3900 + (i * 157) % 7400; *z = 3500 - (i * 13) % 7000;
}
#define SZ 256
static void tri(int i, int form)
{
	s32 x, y, z; place(i, &x, &y, &z);
	switch (form) {
	case F_V16: vtx16(x, y, z); vtx16(x, y + SZ, z); vtx16(x + SZ, y + SZ, z); break;
	case F_V10: vtx10(x, y, z); vtx10(x, y + SZ, z); vtx10(x + SZ, y + SZ, z); break;
	case F_XY: vtx16(x, y, z); c1(0x25, v16a(x, y + SZ)); c1(0x25, v16a(x + SZ, y + SZ)); break;
	case F_DIFF: vtx16(x, y, z); c1(0x28, (u32)SZ << 10); c1(0x28, (u32)SZ); break;
	}
}

typedef enum {
	B_NONE, B_NOPW, B_TRI16, B_TRI10, B_TRIXY, B_TRIDIFF, B_QUAD10, B_TC0, B_TC1, B_TC3, B_COL, B_L1, B_L2, B_L3, B_L4, B_NTRI, B_ATTR,
	B_BEGIN, B_CULLA, B_CULLB, B_REJECT, B_CLIPX1, B_CLIPX2, B_CLIPXY, B_CLIPN1, B_CLIPN2, B_CLIPF1, B_CLIPQ, B_CLIPLIT,
	B_STRIP, B_STRIPLIT, B_SKIN, B_LOAD44, B_LOAD43, B_MUL44, B_MUL43, B_MUL33, B_TRANS, B_SCALE, B_PUSHPOP, B_STORE,
	B_RESTORE, B_IDENT, B_MODE, B_DIFAMB, B_SPEEMI, B_LVEC, B_LCOL, B_TEXI, B_PLTT, B_NRM1, B_NRM4, B_NRM4T, B_QSTRIP,
	B_POST, B_VECT, B_STRIPCA, B_STRIPCB
} Body;
typedef struct { const char* name; u8 body, mode, tri; u16 n1, n2; } Case;   // mode: MTX_MODE; tri: a triangle after each body
static const Case s_cases[] = {
	{ "tri_v16", B_TRI16, 2, 0, 64, 576 }, { "tri_v10", B_TRI10, 2, 0, 64, 576 }, { "tri_xy", B_TRIXY, 2, 0, 64, 576 },
	{ "tri_diff", B_TRIDIFF, 2, 0, 64, 576 }, { "quad_v10", B_QUAD10, 2, 0, 64, 576 },
	{ "tri_v10_tc", B_TC0, 2, 0, 64, 576 }, { "tri_v10_tcmtx", B_TC1, 2, 0, 64, 576 }, { "tri_v10_tcvtx", B_TC3, 2, 0, 64, 576 },
	{ "tri_v10_col", B_COL, 2, 0, 64, 576 }, { "tri_v10_nrm1l", B_L1, 2, 0, 64, 576 }, { "tri_v10_nrm2l", B_L2, 2, 0, 64, 576 },
	{ "tri_v10_nrm3l", B_L3, 2, 0, 64, 576 }, { "tri_v10_nrm4l", B_L4, 2, 0, 64, 576 }, { "tri_v10_1nrm", B_NTRI, 2, 0, 64, 576 },
	{ "tri_v10_attr", B_ATTR, 2, 0, 64, 576 }, { "tri_v10_begin", B_BEGIN, 2, 0, 64, 576 },
	{ "cull_wind_a", B_CULLA, 2, 0, 64, 576 }, { "cull_wind_b", B_CULLB, 2, 0, 64, 576 }, { "reject_x", B_REJECT, 2, 0, 64, 576 },
	{ "clip_x1", B_CLIPX1, 2, 0, 64, 320 }, { "clip_x2", B_CLIPX2, 2, 0, 64, 320 }, { "clip_xy", B_CLIPXY, 2, 0, 64, 320 },
	{ "clip_near1", B_CLIPN1, 2, 0, 64, 320 }, { "clip_near2", B_CLIPN2, 2, 0, 64, 320 }, { "clip_far1", B_CLIPF1, 2, 0, 64, 320 },
	{ "clip_quad_x", B_CLIPQ, 2, 0, 64, 320 }, { "clip_x1_lit_tc", B_CLIPLIT, 2, 0, 64, 320 },
	{ "strip_v10", B_STRIP, 2, 0, 64, 1024 }, { "strip_v10_nrm_tc", B_STRIPLIT, 2, 0, 64, 1024 },
	{ "strip_skinned", B_SKIN, 2, 0, 64, 1024 },
	{ "nopword", B_NOPW, 2, 0, 128, 2048 },
	{ "load44", B_LOAD44, 2, 0, 64, 768 }, { "load43", B_LOAD43, 2, 0, 64, 768 }, { "mul44", B_MUL44, 2, 0, 64, 768 },
	{ "mul43", B_MUL43, 2, 0, 64, 768 }, { "mul33", B_MUL33, 2, 0, 64, 768 }, { "trans", B_TRANS, 2, 0, 64, 1024 },
	{ "scale", B_SCALE, 2, 0, 64, 1024 }, { "pushpop", B_PUSHPOP, 2, 0, 64, 1024 }, { "store", B_STORE, 2, 0, 64, 1024 },
	{ "restore", B_RESTORE, 2, 0, 64, 1024 }, { "identity", B_IDENT, 2, 0, 64, 1024 }, { "mtxmode", B_MODE, 2, 0, 64, 1024 },
	{ "load43_m1", B_LOAD43, 1, 0, 64, 768 }, { "mul43_m1", B_MUL43, 1, 0, 64, 768 }, { "restore_m1", B_RESTORE, 1, 0, 64, 1024 },
	{ "mul44_m0", B_MUL44, 0, 0, 64, 768 }, { "load44_m0", B_LOAD44, 0, 0, 64, 768 },
	{ "difamb", B_DIFAMB, 2, 0, 64, 1024 }, { "speemi", B_SPEEMI, 2, 0, 64, 1024 }, { "lightvec", B_LVEC, 2, 0, 64, 1024 },
	{ "lightcol", B_LCOL, 2, 0, 64, 1024 }, { "teximage", B_TEXI, 2, 0, 64, 1024 }, { "plttbase", B_PLTT, 2, 0, 64, 1024 },
	{ "normal1l", B_NRM1, 2, 0, 64, 1024 }, { "normal4l", B_NRM4, 2, 0, 64, 1024 },
	{ "load44_tri", B_LOAD44, 2, 1, 64, 576 }, { "load43_tri", B_LOAD43, 2, 1, 64, 576 }, { "mul44_tri", B_MUL44, 2, 1, 64, 576 },
	{ "mul43_tri", B_MUL43, 2, 1, 64, 576 }, { "mul33_tri", B_MUL33, 2, 1, 64, 576 }, { "trans_tri", B_TRANS, 2, 1, 64, 576 },
	{ "scale_tri", B_SCALE, 2, 1, 64, 576 }, { "pushpop_tri", B_PUSHPOP, 2, 1, 64, 576 }, { "restore_tri", B_RESTORE, 2, 1, 64, 576 },
	{ "mul44_m0_tri", B_MUL44, 0, 1, 64, 576 },
#ifdef HWREF_POCKETOPS_GX   // pocketops.nds: the DS values are from gxtest (R206) and run 33 (R193)
	{ "postest", B_POST, 2, 0, 64, 1024 }, { "vectest", B_VECT, 2, 0, 64, 1024 },
	{ "strip_cull_a", B_STRIPCA, 2, 0, 64, 1024 }, { "strip_cull_b", B_STRIPCB, 2, 0, 64, 1024 },   // one of the two is culled
#endif
};
static const Case s_risky[] = { { "qstrip_v10", B_QSTRIP, 2, 0, 64, 1024 } };   // a quad strip once hung the DS (gxburst)

static void lights(int n)   // POLYGON_ATTR with n lights, both sides, clipped at the far plane instead of hidden
{
	c1(0x29, ((1u << n) - 1) | (3u << 6) | (1u << 12) | (31u << 16));
}
static void strip_vtx(int i, bool v)   // strips of 32 columns across the screen, restarted by the caller
{
	int col = i & 31, row = (i >> 5) % 28;
	vtx10(-3900 + col * 240, -3800 + row * 256 + (v ? 192 : 0), 3000 - row * 64);
}

static void body(const Case* k, int i)
{
	s32 x, y, z; place(i, &x, &y, &z);
	switch (k->body) {
	case B_TRI16: tri(i, F_V16); break;
	case B_TRI10: tri(i, F_V10); break;
	case B_TRIXY: tri(i, F_XY); break;
	case B_TRIDIFF: tri(i, F_DIFF); break;
	case B_QUAD10: vtx10(x, y, z); vtx10(x, y + SZ, z); vtx10(x + SZ, y + SZ, z); vtx10(x + SZ, y, z); break;
	case B_TC0: case B_TC1: case B_TC3:
		c1(0x22, 0x00100010); vtx10(x, y, z); c1(0x22, 0x01000010); vtx10(x, y + SZ, z); c1(0x22, 0x01000100); vtx10(x + SZ, y + SZ, z); break;
	case B_COL:
		c1(0x20, i & 0x7FFF); vtx10(x, y, z); c1(0x20, (i * 7) & 0x7FFF); vtx10(x, y + SZ, z); c1(0x20, (i * 31) & 0x7FFF); vtx10(x + SZ, y + SZ, z); break;
	case B_L1: case B_L2: case B_L3: case B_L4:
		c1(0x21, NRM_FRONT); vtx10(x, y, z); c1(0x21, NRM_FRONT); vtx10(x, y + SZ, z); c1(0x21, NRM_FRONT); vtx10(x + SZ, y + SZ, z); break;
	case B_NTRI: c1(0x21, NRM_FRONT); tri(i, F_V10); break;
	case B_ATTR: c1(0x29, (3u << 6) | (31u << 16) | ((u32)(i & 63) << 24)); c1(0x40, 0); tri(i, F_V10); break;
	case B_BEGIN: c1(0x40, 0); tri(i, F_V10); break;
	case B_CULLA: tri(i, F_V10); break;
	case B_CULLB: vtx10(x, y, z); vtx10(x + SZ, y + SZ, z); vtx10(x, y + SZ, z); break;
	case B_REJECT: vtx16(5000, y, z); vtx16(5000, y + SZ, z); vtx16(5256, y + SZ, z); break;
	case B_CLIPX1: vtx16(3900, y, z); vtx16(3900, y + SZ, z); vtx16(4300, y + SZ, z); break;
	case B_CLIPX2: vtx16(3900, y, z); vtx16(4300, y, z); vtx16(4300, y + SZ, z); break;
	case B_CLIPXY: vtx16(3900, 3900, z); vtx16(3900, 4400, z); vtx16(4400, 3900, z); break;
	case B_CLIPN1: vtx16(x, y, 0); vtx16(x, y + SZ, 0); vtx16(x + SZ, y + SZ, -5000); break;
	case B_CLIPN2: vtx16(x, y, 0); vtx16(x, y + SZ, -5000); vtx16(x + SZ, y + SZ, -5000); break;
	case B_CLIPF1: vtx16(x, y, 0); vtx16(x, y + SZ, 0); vtx16(x + SZ, y + SZ, 5000); break;
	case B_CLIPQ: vtx16(3900, y, z); vtx16(3900, y + SZ, z); vtx16(4300, y + SZ, z); vtx16(4300, y, z); break;
	case B_CLIPLIT:
		c1(0x21, NRM_FRONT); c1(0x22, 0x00100010); vtx16(3900, y, z); c1(0x21, NRM_FRONT); c1(0x22, 0x01000010); vtx16(3900, y + SZ, z);
		c1(0x21, NRM_FRONT); c1(0x22, 0x01000100); vtx16(4300, y + SZ, z); break;
	case B_POST: { u32 p[2] = { v16a(x, y), (u32)z & 0xFFFF }; cmdn(0x71, 2, p); break; }
	case B_VECT: c1(0x72, NRM_FRONT); break;
	case B_STRIP: case B_QSTRIP: case B_STRIPCA: case B_STRIPCB: strip_vtx(i >> 1, i & 1); break;                 // one vertex a body
	case B_STRIPLIT: c1(0x21, NRM_FRONT); c1(0x22, 0x01000100); strip_vtx(i >> 1, i & 1); break;
	case B_SKIN: c1(0x14, 5); c1(0x21, NRM_FRONT); c1(0x22, 0x01000100); strip_vtx(i >> 1, i & 1); break;
	case B_NOPW: cmdn(0, 0, NULL); cmdn(0, 0, NULL); cmdn(0, 0, NULL); cmdn(0, 0, NULL); break;   // one all-zero word
	case B_LOAD44: cmdn(0x16, 16, s_id); break;
	case B_LOAD43: cmdn(0x17, 12, s_id43); break;
	case B_MUL44: cmdn(0x18, 16, s_id); break;
	case B_MUL43: cmdn(0x19, 12, s_id43); break;
	case B_MUL33: cmdn(0x1A, 9, s_id33); break;
	case B_TRANS: cmdn(0x1C, 3, s_zero3); break;
	case B_SCALE: cmdn(0x1B, 3, s_one3); break;
	case B_PUSHPOP: c0(0x11); c1(0x12, 1); break;
	case B_STORE: c1(0x13, 5); break;
	case B_RESTORE: c1(0x14, 5); break;
	case B_IDENT: c0(0x15); break;
	case B_MODE: c1(0x10, 2); break;
	case B_DIFAMB: c1(0x30, 0x21087FFF); break;
	case B_SPEEMI: c1(0x31, 0x2108); break;
	case B_LVEC: c1(0x32, 0x1FFu << 20); break;
	case B_LCOL: c1(0x33, 0x7FFF); break;
	case B_TEXI: c1(0x2A, 0); break;
	case B_PLTT: c1(0x2B, 0); break;
	case B_NRM1: case B_NRM4: c1(0x21, NRM_FRONT); break;
	default: break;
	}
	if (k->tri) tri(i, F_V10);
}
static void build(const Case* k, int n)
{
	s_nc = s_npar = 0; s_over = false;
	c1(0x2A, k->body == B_TC1 ? 1u << 30 : k->body == B_TC3 ? 3u << 30 : 0);
	c1(0x30, 0x21087FFF); c1(0x31, 0x2108);
	for (u32 l = 0; l < 4; l++) { c1(0x32, (l << 30) | (0x200u << 20)); c1(0x33, (l << 30) | 0x7FFF); }   // from the viewer: (0, 0, -1)
	int nl = 0;
	switch (k->body) {
	case B_L1: case B_NTRI: case B_CLIPLIT: case B_STRIPLIT: case B_SKIN: case B_NRM1: nl = 1; break;
	case B_L2: nl = 2; break; case B_L3: nl = 3; break; case B_L4: case B_NRM4: nl = 4; break;
	}
	const bool strip = k->body == B_STRIP || k->body == B_STRIPLIT || k->body == B_SKIN || k->body == B_STRIPCA || k->body == B_STRIPCB;
	if (k->body == B_CULLA || k->body == B_CULLB || k->body == B_STRIPCA) c1(0x29, (2u << 6) | (31u << 16));
	else if (k->body == B_STRIPCB) c1(0x29, (1u << 6) | (31u << 16));
	else lights(nl);
	c1(0x20, 0x7FFF);
	for (u32 m = 0; m < 3; m++) { c1(0x10, m); c1(0x13, k->mode == 0 || m == 0 ? 0 : 5); }   // slot 5 holds the identity
	c1(0x10, k->mode);
	if (k->body != B_POST && k->body != B_VECT)            // the tests: outside a vertex list
		c1(0x40, k->body == B_QUAD10 || k->body == B_CLIPQ ? 1 : strip ? 2 : k->body == B_QSTRIP ? 3 : 0);
	if (k->body == B_NOPW) while (s_nc & 3) c1(0x2B, 0);   // all-zero words only: no NOP byte beside a command
	for (int i = 0; i < n; i++) {
		if ((strip || k->body == B_QSTRIP) && i && !(i & 63))
			c1(0x40, k->body == B_QSTRIP ? 3 : 2);      // a new strip each 64 vertices
		body(k, i);
	}
	lights(0); c1(0x40, 0);
	vtx10(0, 0, 0); vtx10(0, 512, 0); vtx10(512, 512, 0);   // the marker
	c0(0x41);
}

static bool run(const Case* k)
{
	if (gxp_timeouts || !step(k->name)) return !gxp_timeouts;
	iprintf("\x1b[5;0H%-18s", k->name);
	const u32 n[2] = { k->n1, k->n2 };
	u32 tb[2] = { ~0u, ~0u }, tl[2] = { ~0u, ~0u }, rc[2] = { 0, 0 }, words[2] = { 0, 0 };
	bool ok = true;
	for (int j = 0; j < 2 && ok; j++) {
		for (int r = 0; r < REPS_OR(3) && ok; r++) {
			gxp_reset_geometry();
			gxp_put(0x60, (255u << 16) | (191u << 24));
			if (!r) { build(k, (int)n[j]); words[j] = pack(); if (s_over) { ok = false; break; } }
			ok = gxp_wait_idle();
			u32 b, l;
			if (ok) ok = send(words[j], &b, &l);
			if (!ok) break;
			if (b < tb[j]) tb[j] = b;
			if (l < tl[j]) tl[j] = l;
			rc[j] = gxp_ramcount();
			ok = gxp_swap(0);
		}
	}
	Buf b = {0};
	if (ok) buf_printf(&b, "%s,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%ld,%ld,0\n", k->name, (unsigned long)n[0], (unsigned long)n[1],
	                   (unsigned long)words[0], (unsigned long)words[1], (unsigned long)(rc[0] & 0xFFF), (unsigned long)(rc[1] & 0xFFF),
	                   (unsigned long)((rc[0] >> 16) & 0x1FFF), (unsigned long)((rc[1] >> 16) & 0x1FFF),
	                   (unsigned long)tb[0], (unsigned long)tb[1], (unsigned long)tl[0], (unsigned long)tl[1],
	                   (long)slope_x100(tb[0], tb[1], n[0], n[1]), (long)slope_x100(tl[0], tl[1], n[0], n[1]));
	else buf_printf(&b, "%s,%lu,%lu,,,,,,,,,,,,,1\n", k->name, (unsigned long)n[0], (unsigned long)n[1]);
	step_end(k->name, "dsunits_gx.csv", &b);
	return ok;
}

static void setup(void)
{
	hw_csv_header("dsunits_gx.csv", "case,n1,n2,words1,words2,polys1,polys2,verts1,verts2,busy1,busy2,last1,last2,"
	              "busy_x100,last_x100,timeout\n");
	static bool done;
	if (done) return;
	done = true;
	R_DISPCNT = (1u << 16) | (1u << 3) | (1u << 8);   // mode 0, BG0 = 3D
	REG16(0x04000008) = 0;
	glInit();
	R_DISP3DCNT = 3u << 12;
	REG32(0x04000350) = (31u << 16) | (63u << 24);
	REG16(0x04000354) = 0x7FFF;
	REG32(0x040000C4) = 0;
	static const Case warm = { "warm", B_TRI10, 2, 0, 64, 64 };
	u32 a, b;
	gxp_reset_geometry(); build(&warm, 64); send(pack(), &a, &b); gxp_swap(0); gxp_swap(0);   // one unrecorded list after glInit
}
void part_gx(void)
{
	setup();
	for (unsigned i = 0; i < sizeof s_cases / sizeof s_cases[0]; i++) if (!run(&s_cases[i])) return;
}
void part_gx_risky(void)
{
	if (gxp_timeouts) return;
	setup();
	for (unsigned i = 0; i < sizeof s_risky / sizeof s_risky[0]; i++) if (!run(&s_risky[i])) return;
}
