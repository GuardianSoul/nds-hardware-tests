// dstrip, geometry commands to one cycle.
// The DS: MTX_MODE, COLOR, TEXCOORD and the other short ones cost exactly 1 cycle, SHININESS 32. A box partly in view costs 103 to 885 cycles,
// by a rule: all six faces are clipped, one after another (RULES.md, R208).
//   cmd   what one more of a command costs: 1 to 176 of them behind 56 MTX_RESTOREs (36 cycles each), which keep the engine busy until the
//         CPU has written them all. Controls: MTX_RESTORE, MTX_IDENTITY, NORMAL, boxes inside and outside (known on the DS)
//   box   BOX_TEST for every combination of the three axes, each inside, cut at its upper plane, its lower, both, or past either: 216
//         boxes with the identity matrix, without and with POLYGON_ATTR's far-plane bits
//   rnd   384 boxes behind 24 matrices (turned, half of them in perspective, half with the far-plane bits): what a rule made from `box` must also give
// A box never comes between BEGIN and END: that locks the DS. The first 216 run before the ROM's first BEGIN.
#include "trip.h"
#include <math.h>
#include <stdio.h>

#define P(c) (0x04000400u + ((c) << 2))
static bool s_dead;
static u32 s_stuck;
static u32 s_n;                                         // writes in g_w
static void add(u32 cmd, u32 v) { if (s_n < GX_WMAX) { g_w[s_n].a = P(cmd); g_w[s_n++].v = v; } }
static void hold(int n) { while (n--) add(0x14, 0); }   // MTX_RESTORE from slot 0
static bool timed(u32* t, u32* fill)
{
	if (s_dead) return false;
	if (gx_time(s_n, t, fill)) return true;
	s_stuck++;                                          // the way gxtime gets it back: FIFO cleared, else the engine off and on
	R_GXSTAT = 1u << 29 | 1u << 15;
	if (R_GXSTAT & GXSTAT_BUSY) {
		R_POWCNT1 &= ~(1u << 3);
		for (u32 t0 = now32(); now32() - t0 < 4000;) {}
		R_POWCNT1 |= 1u << 3;
		R_GXSTAT = 1u << 29 | 1u << 15;
		for (u32 t0 = now32(); (R_GXSTAT & GXSTAT_BUSY) && now32() - t0 < SEC / 20;) {}
		if (R_GXSTAT & GXSTAT_BUSY) s_dead = true;
	}
	return false;
}
static bool ready(u32 attr, bool list)                  // every matrix the identity, slot 0 too; list: attr taken over by an empty BEGIN, END
{
	if (s_dead) return false;
	gxp_reset_geometry();
	bool ok = gxp_put(0x60, 255u << 16 | 191u << 24) && gxp_put(0x10, 2) && gxp_put(0x13, 0) && gxp_put(0x29, attr);
	if (list) ok = ok && gxp_put(0x40, 0) && gxp_put(0x41, 0);
	ok = ok && gxp_put(0x2A, 0) && gxp_put(0x2B, 0) && gxp_wait_idle();
	if (!ok) s_dead = true;
	return ok;
}

// ---- cmd ----
typedef struct { const char* n; u8 words; u8 c[3]; u32 v[3]; } Cmd;     // one unit: `words` writes; 32: the shininess table
#define ATTR 0x001F00C0u
static const Cmd s_cmd[] = {
	{ "restore",      1, { 0x14 }, { 0 } },
	{ "identity",     1, { 0x15 }, { 0 } },
	{ "normal",       1, { 0x21 }, { 0x1FF } },
	{ "mtx_mode",     1, { 0x10 }, { 2 } },
	{ "color",        1, { 0x20 }, { 0x7FFF } },
	{ "texcoord",     1, { 0x22 }, { 0x00100010 } },
	{ "color_texcoord", 2, { 0x20, 0x22 }, { 0x7FFF, 0x00100010 } },
	{ "teximage",     1, { 0x2A }, { 0 } },
	{ "pltt_base",    1, { 0x2B }, { 0 } },
	{ "viewport",     1, { 0x60 }, { 255u << 16 | 191u << 24 } },
	{ "polygon_attr", 1, { 0x29 }, { ATTR } },
	{ "dif_amb",      1, { 0x30 }, { 0x7FFF } },
	{ "spe_emi",      1, { 0x31 }, { 0 } },
	{ "light_vector", 1, { 0x32 }, { 0x1FF } },
	{ "light_color",  1, { 0x33 }, { 0x7FFF } },
	{ "shininess",   32, { 0x34 }, { 0x40404040 } },
	{ "pos_test",     2, { 0x71, 0x71 }, { 0x01000100, 0x100 } },
	{ "vec_test",     1, { 0x72 }, { 0x1FF } },
	{ "box_inside",   3, { 0x70, 0x70, 0x70 }, { 0, 0x400u << 16, 0x04000400 } },
	{ "box_outside",  3, { 0x70, 0x70, 0x70 }, { 0x3000, 0x400u << 16, 0x04000400 } },
	{ "end",          1, { 0x41 }, { 0 } },
	{ "begin_end",    2, { 0x40, 0x41 }, { 0, 0 } },
};
static void cmds(void)
{
	static const u8 pt[] = { 0, 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 176 };
	header("trip_gxcmd.csv", "cmd,rep,n,writes,t,fill\n");
	for (unsigned c = 0; c < sizeof s_cmd / sizeof s_cmd[0]; c++) {
		const Cmd* m = &s_cmd[c];
		char key[32];
		snprintf(key, sizeof key, "gx_%s", m->n);
		if (!step(key)) continue;
		iprintf("%-14s", m->n);
		Buf b = {0};
		u32 t0 = 0, t1 = 0, n1 = 1, t, f;
		for (int r = 0; r < 2 && ready(ATTR, true); r++) for (unsigned i = 0; i < sizeof pt; i++) {
			if (pt[i] * m->words > 176) break;
			s_n = 0;
			hold(56);
			for (int k = 0; k < pt[i]; k++) for (int w = 0; w < m->words; w++) add(m->c[m->words == 32 ? 0 : w], m->v[m->words == 32 ? 0 : w]);
			if (!timed(&t, &f)) { buf_printf(&b, "%s,%d,%d,%lu,-1,-1\n", m->n, r, pt[i], (unsigned long)s_n); break; }
			buf_printf(&b, "%s,%d,%d,%lu,%lu,%lu\n", m->n, r, pt[i], (unsigned long)s_n, (unsigned long)t, (unsigned long)f);
			if (!i) t0 = t;
			t1 = t; n1 = pt[i];
		}
		u32 x = n1 ? (t1 - t0) * 100 / n1 : 0;
		iprintf("%4lu.%02lu\n", (unsigned long)(x / 100), (unsigned long)(x % 100));
		step_end(key, "trip_gxcmd.csv", &b);
	}
}

// ---- boxes ----
static u32 s_t[2];
static int box(const s16* p)                            // the time of 1 and of 3 of it, 8 MTX_RESTOREs before them; its result, or -1
{
	const u32 v[3] = { (u16)p[0] | (u32)(u16)p[1] << 16, (u16)p[2] | (u32)(u16)p[3] << 16, (u16)p[4] | (u32)(u16)p[5] << 16 };
	u32 f;
	for (int k = 0; k < 2; k++) {
		s_n = 0;
		hold(8);
		for (int i = 0; i < 1 + 2 * k; i++) for (int w = 0; w < 3; w++) add(0x70, v[w]);
		if (!timed(&s_t[k], &f)) return -1;
	}
	return R_GXSTAT >> 1 & 1;
}
static void boxes(bool far)
{
	//                               inside  cut +  cut -  both   past +  past -          (x, width), 1.0 = 0x1000
	static const s16 st[6][2] = { { -0x800, 0x1000 }, { 0x800, 0x1000 }, { -0x1800, 0x1000 }, { -0x1800, 0x3000 }, { 0x1800, 0x1000 }, { -0x2800, 0x1000 } };
	const char* key = far ? "box_farbits" : "box";
	if (!step(key)) return;
	iprintf("216 boxes%s\n", far ? ", far-plane bits" : "");
	Buf b = {0};
	if (ready(far ? ATTR | 0x3000 : ATTR, far)) for (int i = 0; i < 216 && !s_dead; i++) {
		int x = i / 36, y = i / 6 % 6, z = i % 6;
		const s16 p[6] = { st[x][0], st[y][0], st[z][0], st[x][1], st[y][1], st[z][1] };
		int r = box(p);
		buf_printf(&b, "%d,%d,%d,%d,%d,%lu,%lu\n", far, x, y, z, r, (unsigned long)s_t[0], (unsigned long)s_t[1]);
	}
	step_end(key, "trip_box.csv", &b);
}
static u32 s_seed = 20261230;
static u32 rnd(void) { u32 x = s_seed; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return s_seed = x; }
static float rf(float a, float b) { return a + (b - a) * (float)(rnd() >> 8) / 16777216.0f; }
static void mul(float* o, const float* a, const float* b)   // row vectors, as the DS: first a, then b
{
	for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { float s = 0; for (int k = 0; k < 4; k++) s += a[4 * i + k] * b[4 * k + j]; o[4 * i + j] = s; }
}
static void random_boxes(void)
{
	header("trip_mtx.csv", "m,persp,far,m0,m1,m2,m3,m4,m5,m6,m7,m8,m9,m10,m11,m12,m13,m14,m15\n");
	header("trip_rnd.csv", "m,x,y,z,w,h,d,res,t1,t3\n");
	for (int s = 0; s < 4; s++) {
		char key[16];
		snprintf(key, sizeof key, "rnd%d", s);
		s_seed = 20261230 + s;
		if (!step(key)) continue;
		iprintf("random boxes %d/4\n", s + 1);
		Buf bm = {0}, b = {0};
		for (int m = 6 * s; m < 6 * s + 6 && ready(m & 2 ? ATTR | 0x3000 : ATTR, true); m++) {
			bool persp = m & 1;
			float a = rf(0, 6.2832f), c = rf(0, 6.2832f), z = persp ? -rf(1.0f, 3.0f) : rf(-1, 1), e = persp ? -z : 1.0f;
			const float rx[16] = { 1, 0, 0, 0, 0, cosf(a), sinf(a), 0, 0, -sinf(a), cosf(a), 0, 0, 0, 0, 1 };
			const float ry[16] = { cosf(c), 0, -sinf(c), 0, 0, 1, 0, 0, sinf(c), 0, cosf(c), 0, rf(-e, e), rf(-e, e), z, 1 };
			const float n = 0.5f, f = 4.0f, pr[16] = { 1, 0, 0, 0, 0, 1.3333f, 0, 0, 0, 0, -(f + n) / (f - n), -1, 0, 0, -2 * f * n / (f - n), 0 };
			float t[16], o[16];
			mul(t, rx, ry);
			if (persp) mul(o, t, pr); else for (int i = 0; i < 16; i++) o[i] = t[i];
			buf_printf(&bm, "%d,%d,%d", m, persp, m >> 1 & 1);
			gxp_put(0x10, 0);
			for (int i = 0; i < 16; i++) { s32 v = (s32)floorf(o[i] * 4096 + 0.5f); gxp_put(0x16, (u32)v); buf_printf(&bm, ",%ld", (long)v); }
			gxp_put(0x10, 2);
			buf_printf(&bm, "\n");
			if (!gxp_wait_idle()) { s_dead = true; break; }
			for (int i = 0; i < 16; i++) {
				s16 p[6];
				for (int k = 0; k < 3; k++) {
					s32 w = (s32)(rf(0.1f, 1.5f) * 4096), at = (s32)(rf(-0.8f, 0.8f) * 4096) - w / 2;     // within +-1.6
					p[k] = (s16)at; p[3 + k] = (s16)w;
				}
				int r = box(p);
				buf_printf(&b, "%d,%d,%d,%d,%d,%d,%d,%d,%lu,%lu\n", m, p[0], p[1], p[2], p[3], p[4], p[5], r, (unsigned long)s_t[0], (unsigned long)s_t[1]);
				if (s_dead) break;
			}
		}
		buf_append(&bm, "trip_mtx.csv");
		step_end(key, "trip_rnd.csv", &b);
	}
}
void part_gx(void)
{
	R_GXSTAT = 1u << 15;
	header("trip_box.csv", "far,x,y,z,res,t1,t3\n");
	boxes(false);
	boxes(true);
	random_boxes();
	cmds();                                             // BEGIN and END last
	ready(ATTR, true);
	Buf b = {0};
	buf_printf(&b, "stuck,%lu\ndead,%d\n", (unsigned long)s_stuck, s_dead);
	buf_append(&b, "trip_gxend.csv");
}
