// dstrip2, the pictures: one 3D drawing rule each. Only geometry commands, so that the same file can also make the scenes for a renderer on a PC.
// What the DS says to each stands in RULES.md: facing R447; maskbits, alpha0, alphatest, clear R448; equal_z, equal_w R449; z23 R450; thin R451.
//   Z      the clip matrix keeps x, y, z and makes W = s_w. With W = 4000h the depth is Z + 3FFFh exactly (15 bits), a dot is 128 wide
//   W      the W-buffer's depth is W itself: 3000h near, 6000h the planes, 7800h far
#include "panels.h"
// Opaque polygons (masks and shadows of alpha 0 and 31 too) are drawn by their lower edge, then by their upper one: a plane ends where the first
// thing on it ends.
static int s_w;
static u32 s_col;
static void setw(int w)
{
	s_w = w;
	gxp_put(0x10, 0);
	for (int i = 0; i < 16; i++) gxp_put(0x16, i == 15 ? w : i % 5 ? 0 : 0x1000);
	gxp_put(0x10, 2);
}
static void vtx(int x, int y, int d)                          // d: depth (Z pictures); y a quarter of a step below the line's start
{
	int X = x * 2 * s_w / 256 - s_w, Y = s_w - (y == 0 || y == 192 ? y / 192 * 2 * s_w : (y * 2 * s_w + 191) / 192 + (s_w == 0x4000 ? 40 : 0));
	gxp_put(0x20, s_col);
	gxp_put(0x23, (u16)X | (u32)(u16)Y << 16);
	gxp_put(0x23, (u16)(d - 0x3FFF));
}
#undef RGB5
#define RGB5(r, g, b) ((u32)((r) | (g) << 5 | (b) << 10))
#define SHADOW (3u << 4)
#define EQUAL (1u << 14)
static void poly(u32 mode, int alpha, int id, u32 color)      // both sides are drawn
{
	gxp_put(0x29, mode | 3u << 6 | (u32)alpha << 16 | (u32)id << 24);
	s_col = color;
}
static void shape(const s16 (*p)[2], int n, int x, int y, int d, bool back, bool tri)     // p: counter-clockwise on the screen = its front
{
	gxp_put(0x40, tri ? 0 : 1);
	for (int i = 0; i < n; i++) { const s16* q = p[back ? n - 1 - i : i]; vtx(x + q[0], y + q[1], d); }
	gxp_put(0x41, 0);
}
static void quad(int x0, int y0, int x1, int y1, int d0, int d1, bool back)                // d0 above, d1 below
{
	const int v[4][3] = { { x0, y0, d0 }, { x0, y1, d1 }, { x1, y1, d1 }, { x1, y0, d0 } };
	gxp_put(0x40, 1);
	for (int i = 0; i < 4; i++) { const int* q = v[back ? 3 - i : i]; vtx(q[0], q[1], q[2]); }
	gxp_put(0x41, 0);
}
#define D 12000                                               // the planes' depth
#define NEAR 8000
#define FAR 16000
#define GRAY RGB5(20, 20, 20)
#define GREEN RGB5(0, 31, 0)
#define RED RGB5(31, 0, 0)

// 0  facing: opaque polygons whose two sides share one column for 10 lines, in the plane of another opaque polygon. Rows: front on front, back on
// front, front on back, back on back; the last two halves of a row start at an even and at an odd dot.
static void p_facing(void)
{
	static const s16 s[7][4][2] = {
		{ { 0, 0 }, { 0, 20 }, { 8, 20 }, { 0, 10 } }, { { 0, 0 }, { 0, 10 }, { -8, 20 }, { 0, 20 } },              // the width comes below
		{ { 0, 10 }, { 0, 20 }, { 0, 0 }, { -8, 0 } }, { { 0, 0 }, { 0, 20 }, { 0, 10 }, { 8, 0 } },               // above
		{ { 0, 0 }, { 10, 20 }, { 18, 20 }, { 5, 10 } }, { { 0, 0 }, { -5, 10 }, { -18, 20 }, { -10, 20 } },       // the shared column slopes
		{ { 0, 0 }, { 0, 20 }, { 8, 20 }, { 8, 0 } } };                                                            // a plain one
	setw(0x4000);
	for (int r = 0; r < 8; r++) {
		poly(0, 31, 1, GRAY);
		quad(0, 24 * r, 256, 24 * r + 21, D, D, r >> 1 & 1);
		poly(0, 31, 2, GREEN);
		for (int k = 0; k < 7; k++) shape(s[k], 4, 22 + 34 * k + (r >> 2), 24 * r + 1, D, r & 1, false);
	}
}

// 1  both mask bits: masks that fail only on the upper or only on the lower layer of an antialiased edge (the equal-depth test), then a shadow
static void p_bits(void)
{
	static const s16 t[3][4][2] = { { { 8, 0 }, { 0, 44 }, { 24, 44 }, { 17, 0 } }, { { 0, 0 }, { 0, 32 }, { 24, 44 }, { 24, 10 } }, { { 4, 0 }, { 0, 44 }, { 13, 44 }, { 24, 0 } } };
	static const u8 m[8][2] = { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 1, 2 }, { 2, 1 }, { 3, 0 }, { 1, 1 }, { 1, 3 } };   // 1: fails below, 2: on top, 3: on both
	setw(0x4000);
	poly(0, 31, 1, RGB5(31, 31, 31));
	for (int r = 0; r < 3; r++) quad(0, 62 * r, 256, 62 * r + 52, FAR, FAR, false);
	poly(0, 31, 2, GREEN);
	for (int r = 0; r < 3; r++) for (int k = 0; k < 8; k++) shape(t[r], 4, 32 * k + 4, 62 * r + 8, D, false, false);
	for (int i = 0; i < 2; i++) for (int k = 0; k < 8; k++) if (m[k][i]) {
		poly(SHADOW | EQUAL, 16, 0, 0);
		int d = m[k][i] == 1 ? D : m[k][i] == 2 ? FAR : NEAR;
		quad(32 * k + 1, 0, 32 * k + 31, 192, d, d, false);
	}
	poly(SHADOW, 16, 5, RED);
	quad(0, 0, 256, 192, NEAR, NEAR, false);
}

// 2  masks of alpha 0: do they fill their inside or only their frame? Rows: masks of alpha 0, 1, 31, 8, 16 and 0 seen from behind under a shadow
// of 16; the same with sloped sides; masks of 31, 31, 0, 0 under shadows of 0, 31, 31, 0 (all of them drawn among the opaque polygons)
static void p_alpha0(void)
{
	static const u8 a[6] = { 0, 1, 31, 8, 16, 0 }, o[4][2] = { { 31, 0 }, { 31, 31 }, { 0, 31 }, { 0, 0 } };
	static const s16 t[4][2] = { { 12, 0 }, { 0, 40 }, { 28, 40 }, { 40, 6 } };
	setw(0x4000);
	poly(0, 31, 1, GRAY);
	for (int r = 0; r < 3; r++) quad(0, 64 * r, 256, 64 * r + 48, D, D, false);
	for (int k = 0; k < 6; k++) {
		poly(SHADOW, a[k], 0, 0);
		quad(42 * k + 2, 8, 42 * k + 42, 48, FAR, FAR, k == 5);
		shape(t, 4, 42 * k + 2, 72, FAR, k == 5, false);
	}
	for (int k = 0; k < 4; k++) {
		poly(SHADOW, o[k][0], 0, 0); quad(42 * k + 2, 136, 42 * k + 42, 176, FAR, FAR, false);
		poly(SHADOW, o[k][1], 5, RED); quad(42 * k + 2, 130, 42 * k + 44, 190, NEAR, NEAR, false);
	}
	poly(SHADOW, 16, 5, RED); quad(0, 0, 256, 124, NEAR, NEAR, false);
}

// 3  the alpha test (reference 16) and masks: masks of eight alphas under shadows of alpha 24 and 10
static void p_atest(void)
{
	static const u8 a[8] = { 0, 1, 8, 15, 16, 17, 24, 31 };
	setw(0x4000);
	poly(0, 31, 1, GRAY);
	quad(0, 0, 256, 180, D, D, false);
	for (int k = 0; k < 8; k++) { poly(SHADOW, a[k], 0, 0); quad(32 * k + 2, 10, 32 * k + 28, 180, FAR, FAR, false); }
	poly(SHADOW, 24, 5, RED); quad(0, 0, 256, 96, NEAR, NEAR, false);
	poly(SHADOW, 10, 6, RED); quad(0, 96, 256, 192, NEAR, NEAR, false);
}

// 4, 5  masks and shadows at the depth of an opaque polygon, seen from its front (left half) and from behind (right half). Rows: the mask lies in
// the plane; the shadow does; both do. Columns: mask front or back, shadow front or back
static void p_equal(bool w)
{
	const int wn = w ? 0x3000 : 0x4000, wp = w ? 0x6000 : 0x4000, wf = w ? 0x7800 : 0x4000;
	setw(wp);
	for (int b = 0; b < 2; b++) { poly(0, 31, 1, GRAY); quad(128 * b, 0, 128 * b + 128, 191, D, D, b); }
	for (int r = 0; r < 3; r++) for (int k = 0; k < 8; k++) {
		setw(r == 1 ? wf : wp);
		poly(SHADOW, 16, 0, 0);
		quad(32 * k + 2, 64 * r + 6, 32 * k + 30, 64 * r + 44, r == 1 ? FAR : D, r == 1 ? FAR : D, k & 1);
	}
	for (int r = 0; r < 3; r++) for (int k = 0; k < 8; k++) {
		setw(r == 0 ? wn : wp);
		poly(SHADOW, 16, 5, RED);
		quad(32 * k + 4, 64 * r + 12, 32 * k + 28, 64 * r + 56, r == 0 ? NEAR : D, r == 0 ? NEAR : D, k >> 1 & 1);
	}
}
static void p_equal_z(void) { p_equal(false); }
static void p_equal_w(void) { p_equal(true); }

// 6  the depth's lowest bit down an edge: two planes, almost the same (g_z23, chosen for the most lines that tell 23 bits from 24); green = the later
// one is nearer
static void p_z23(void)
{
	setw(0x4000);
	for (int b = 0; b < Z23_BANDS; b++) for (int k = 0; k < 32; k++) {
		const Z23* z = &g_z23[b][k];
		int y = b * (192 / Z23_BANDS);
		poly(0, 31, 1, RED);   quad(8 * k, y, 8 * k + 8, y + z->h, D, D + z->n, false);
		poly(0, 31, 2, GREEN); quad(8 * k, y, 8 * k + 8, y + z->h + z->k, D + z->o, D + z->o + z->m, false);
	}
}

// 7  a texture with alpha: squares of two triangles. Is the edge that the fill rules leave out drawn where the texel's alpha is below 31? Then the
// two blend on their common edge
static void p_thin(void)
{
	static const u8 a[6] = { 31, 30, 24, 16, 8, 1 };
	static const s16 t[4][2][3][2] = { { { { 0, 0 }, { 0, 40 }, { 36, 40 } }, { { 0, 0 }, { 36, 40 }, { 36, 0 } } }, { { { 0, 0 }, { 0, 40 }, { 36, 0 } }, { { 36, 0 }, { 0, 40 }, { 36, 40 } } },
		{ { { 0, 0 }, { 0, 40 }, { 9, 40 } }, { { 0, 0 }, { 9, 40 }, { 36, 0 } } }, { { { 0, 0 }, { 0, 12 }, { 36, 33 } }, { { 0, 12 }, { 0, 40 }, { 36, 33 } } } };
	setw(0x4000);
	gxp_put(0x2B, 0);
	for (int r = 0; r < 4; r++) for (int k = 0; k < 6; k++) for (int i = 0; i < 2; i++) {
		gxp_put(0x2A, 6u << 26 | 2u << 20 | 3u << 16);                 // A5I3, 32 x 8 texels, the alpha is the column
		gxp_put(0x22, a[k] * 16 + 8);
		poly(0, 31, 1 + i, i ? RGB5(0, 31, 31) : RGB5(31, 31, 0));
		shape(t[r][i], 3, 42 * k + 3, 48 * r + 3, D, false, true);
	}
	gxp_put(0x2A, 0);
}

// 8  when are the mask bits cleared? The bits of a line stay for the line two below until a new mask comes after a shadow.
//   lines   0-7    a mask that fails nowhere, a shadow: shows what the picture before left behind
//           12-51  masks that fail along a slope; the shadow begins 16 lines down (an even line), its first line shows every line above it
//           60-99  the same with the shadow from an odd line on
//          106-145 the same, but a plain translucent polygon stands between two masks on every line
//          152-175 a mask, a shadow on odd lines only (one line high each), a second mask elsewhere, a shadow over both
//          180-191 a mask that fails and no shadow: for the next picture
static void slope_masks(int y, int h)
{
	static const s16 l[4][2] = { { 0, 0 }, { 60, 40 }, { 76, 40 }, { 16, 0 } }, r[4][2] = { { 120, 0 }, { 60, 40 }, { 76, 40 }, { 136, 0 } };
	poly(SHADOW, 16, 0, 0); shape(l, 4, 8, y, FAR, false, false);
	if (h) { poly(0, 16, 7, RGB5(0, 0, 31)); quad(0, y, 256, y + 40, FAR, FAR, false); }                               // behind the plane: nothing to see
	poly(SHADOW, 16, 0, 0); shape(r, 4, 100, y, FAR, false, false);
}
static void p_clear(void)
{
	setw(0x4000);
	poly(0, 31, 1, GRAY);
	quad(0, 0, 256, 191, D, D, false);
	poly(SHADOW, 16, 0, 0); quad(0, 0, 256, 8, NEAR, NEAR, false);
	poly(SHADOW, 16, 5, RED); quad(0, 0, 256, 8, NEAR, NEAR, false);
	static const u8 at[3][2] = { { 12, 28 }, { 60, 77 }, { 106, 122 } };
	for (int i = 0; i < 3; i++) {
		slope_masks(at[i][0], i == 2);
		poly(SHADOW, 16, 5, RED); quad(0, at[i][1], 256, at[i][0] + 40, NEAR, NEAR, false);
	}
	poly(SHADOW, 16, 0, 0); quad(10, 152, 60, 176, FAR, FAR, false);
	for (int y = 153; y < 176; y += 2) { poly(SHADOW, 16, 6, RED); quad(200, y, 240, y + 1, NEAR, NEAR, false); }
	poly(SHADOW, 16, 0, 0); quad(80, 152, 130, 176, FAR, FAR, false);
	poly(SHADOW, 16, 5, RED); quad(0, 152, 256, 176, NEAR, NEAR, false);
	poly(SHADOW, 16, 0, 0); quad(30, 180, 90, 192, FAR, FAR, false);
}

const Panel g_panel[] = {                                     // DISP3DCNT, the alpha reference, SWAP_BUFFERS: 1 = in the order given, 2 = W-buffer
	{ "facing", p_facing, 0, 0, 1 }, { "maskbits", p_bits, 0x18, 0, 1 }, { "alpha0", p_alpha0, 8, 0, 1 }, { "alphatest", p_atest, 0xC, 16, 1 }, { "equal_z", p_equal_z, 8, 0, 1 },
	{ "equal_w", p_equal_w, 8, 0, 3 }, { "z23", p_z23, 0, 0, 1 }, { "thin", p_thin, 9, 0, 1 }, { "clear", p_clear, 8, 0, 1 } };
const int g_panels = sizeof g_panel / sizeof g_panel[0];

// Before each picture: a frame that ends with every line's mask bits cleared, whatever came before
void frame_reset(void)
{
	setw(0x4000);
	poly(0, 31, 1, GRAY); quad(0, 0, 256, 191, D, D, false);
	poly(SHADOW, 16, 5, RED); quad(0, 0, 256, 192, NEAR, NEAR, false);
	poly(SHADOW, 16, 0, 0); quad(0, 0, 256, 192, NEAR, NEAR, false);
	poly(SHADOW, 16, 5, RED); quad(0, 0, 256, 192, NEAR, NEAR, false);
}
// and a frame of plain polygons, opaque and translucent, without a mask or a shadow
void frame_plain(void)
{
	static const s16 t[3][2] = { { 20, 0 }, { 0, 90 }, { 90, 60 } };
	setw(0x4000);
	poly(0, 31, 1, GRAY); quad(0, 0, 256, 191, D, D, false);
	for (int i = 0; i < 6; i++) { poly(0, i & 1 ? 12 : 31, 8 + i, RGB5(5 * i, 31 - 5 * i, 9)); shape(t, 3, 30 * i + 5, 14 * i + 4, NEAR + i, i >> 1 & 1, true); }
}
