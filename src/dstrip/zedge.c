// dstrip, how the Z-buffer steps the depth down a polygon's edge (RULES.md, R229).
// The DS: not by that rule on any slope, up to 128 depth steps off it; the flat control is as the rule says.
// Each screen line has a flat red quad at the depth the rule gives for it, and 29 green ones, 8 dots wide, slope across the lines, each a
// little nearer or farther. Where red changes to green says the DS's own depth on that line, to a step of the 15-bit depth.
//   depth       the clip matrix keeps x, y, z and makes W 4000h, so depth = Z + 3FFFh exactly
//   order       opaque polygons are drawn by their lower edge, so a line's red quad comes before the green ones (not in the last line)
//   picture 12  the control: flat green quads. Offsets up to 0 must be green, the others red, in every line
#include "trip.h"
#include <stdio.h>
#include <stdlib.h>
#define B 1100
#define CAPD ((vu16*)0x06860000)
static const s16 s_o[29] = { -512, -256, -128, -64, -32, -24, -16, -12, -8, -6, -4, -3, -2, -1, 0, 1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 64, 128, 256, 512 };
typedef struct { u16 n; bool up; u8 l[4]; } Pic;
static const Pic s_pic[] = {
	{ 24001, false, { 191 } }, { 24001, false, { 129, 63 } }, { 24001, false, { 65, 96, 31 } }, { 24001, false, { 17, 33, 50, 92 } },
	{ 24001, false, { 192 } }, { 24001, true, { 191 } }, { 24001, true, { 65, 96, 31 } },
	{ 11003, false, { 192 } }, { 11003, false, { 191 } }, { 11003, false, { 129, 63 } }, { 11003, false, { 65, 96, 31 } }, { 11003, false, { 17, 33, 50, 92 } },
	{ 0, true, { 65, 96, 31 } } };
static s16 sx(int x) { return (s16)(x * 128 - 0x4000); }                                   // W = 4000h: 256 dots are 8000h
static s16 sy(int y) { return (s16)(0x4000 - (y == 0 || y == 192 ? y / 192 * 0x8000 : (y * 0x8000 + 191) / 192 + 40)); }   // a quarter into the line
static void quad(int x0, int x1, int y0, int y1, int d0, int d1, u32 color)                // d0, d1: depth of the upper and the lower side
{
	const int v[4][3] = { { x0, y0, d0 }, { x0, y1, d1 }, { x1, y1, d1 }, { x1, y0, d0 } };
	gxp_put(0x20, color);
	for (int i = 0; i < 4; i++) {
		gxp_put(0x23, (u16)sx(v[i][0]) | (u32)(u16)sy(v[i][1]) << 16);
		gxp_put(0x23, (u16)(v[i][2] - 0x3FFF));
	}
}
static int ref(const Pic* p, int l, int y)
{
	int f = l <= 64 ? 13 : l <= 128 ? 14 : 15;
	u32 d = (u32)((u64)p->n * 512 * y * ((1u << f) / l) >> f) & ~7u;
	return p->up ? B + (int)(d >> 9) + 1 : B + p->n - (int)((d + 511) >> 9);
}
static bool draw(const Pic* p)
{
	gxp_put(0x29, 0x001F00C0);
	gxp_put(0x40, 1);
	for (int g = 0, at = 0; g < 4 && p->l[g]; at += p->l[g++])
		for (int y = 0; y < p->l[g]; y++) { int d = ref(p, p->l[g], y); quad(0, 256, at + y, at + y + 1, d, d, 31); }
	for (int g = 0, at = 0; g < 4 && p->l[g]; at += p->l[g++]) for (int i = 0; i < 29; i++) {
		int t = s_o[i] + B + (p->up ? 0 : p->n), b = s_o[i] + B + (p->up ? p->n : 0);
		quad(8 * i, 8 * i + 8, at, at + p->l[g], t, b, 31 << 5);
	}
	gxp_put(0x41, 0);
	return gxp_wait_idle();
}
void part_zedge(void)
{
	header("trip_zedge.csv", "pic,line,green,odd\n");         // bit i: column i is green at its dots 2 to 5; odd: neither all green nor all red
	R_VRAMCNT(3) = 0x80;
	R_DISPCNT = 1u << 16 | 1u << 3 | 1u << 8;
	R_DISP3DCNT = 0;
	REG32(0x04000350) = 63u << 24 | 31u << 16;
	REG32(0x04000354) = 0x7FFF;
	gxp_reset_geometry();
	gxp_put(0x60, 255u << 16 | 191u << 24);
	gxp_put(0x10, 0);
	for (int i = 0; i < 16; i++) gxp_put(0x16, i == 15 ? 0x4000 : i % 5 ? 0 : 0x1000);
	gxp_put(0x10, 2);
	u16* m = malloc(256 * 192 * 2);
	for (unsigned k = 0; m && k < sizeof s_pic / sizeof s_pic[0]; k++) {
		char key[16], file[24];
		snprintf(key, sizeof key, "zedge%02u", k);
		snprintf(file, sizeof file, "trip_z%02u.bin", k);
		if (!step(key)) continue;
		iprintf("depth picture %u of %u", k + 1, (unsigned)(sizeof s_pic / sizeof s_pic[0]));
		Buf b = {0};
		bool ok = gxp_swap(0) && draw(&s_pic[k]);
		u32 count = gxp_ramcount();
		ok = ok && gxp_swap(0);
		if (ok) {
			gxp_capture_start(3);
			for (u32 t0 = now32(); !gxp_capture_done();) if (now32() - t0 > SEC / 10) { R_DISPCAP = 0; ok = false; break; }
		}
		if (ok) {
			for (int i = 0; i < 256 * 192; i++) m[i] = CAPD[i];
			buf_printf(&b, "%u,-1,%lu,%lu\n", k, (unsigned long)(count & 0xFFF), (unsigned long)(count >> 16 & 0x1FFF));   // polygons, vertices
			for (int y = 0; y < 192; y++) {
				u32 g = 0, o = 0;
				for (int i = 0; i < 29; i++) {
					int n = 0, r = 0;
					for (int x = 2; x < 6; x++) { u16 c = m[256 * y + 8 * i + x] & 0x7FFF; n += (c >> 5 & 31) > 15 && !(c & 31); r += (c & 31) > 15 && !(c >> 5); }
					if (n == 4) g |= 1u << i; else if (r != 4) o |= 1u << i;
				}
				buf_printf(&b, "%u,%d,%lx,%lx\n", k, y, (unsigned long)g, (unsigned long)o);
			}
			hw_write(file, m, 256 * 192 * 2);
		}
		iprintf(ok ? "\n" : ": NO PICTURE\n");
		step_end(key, "trip_zedge.csv", &b);
	}
	free(m);
	R_DISPCNT = 1u << 16;
}
