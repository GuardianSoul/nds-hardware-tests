// dsunits, OBJ work per line: N ballast OBJs first in OAM, then three 64-wide markers at X 64, 128 and 192. The DS draws
// OBJs in OAM order until the line's work is used up (2,124 units with DISPCNT bit 23 = 0, one per dot of a normal OBJ;
// R310), so the marker columns that appear are the units the ballast left, 0-192. Sweeping N finds the limit with bit
// 23 = 1 and the cost of each kind of ballast (R311) without assuming either.
#include "dsunits.h"
#include <stdio.h>

#define CAP ((vu16*)0x06860000)      // bank D
#define OAMW ((vu16*)0x07000000)
enum { NORM64, AFF64, AFF32, AFF16, DBL64 };
static const u16 s_a0[] = { 96, 0x0100 | 96, 0x0100 | 96, 0x0100 | 96, 0x0300 | 64 };
static const u16 s_a1[] = { 0xC000, 0xC000, 0x8000, 0x4000, 0xC000 };
static int s_i;
static void obj(u16 a0, u16 a1, u16 a2) { OAMW[4 * s_i] = a0; OAMW[4 * s_i + 1] = a1; OAMW[4 * s_i + 2] = a2; s_i++; }

// n ballast OBJs of `kind`, `norm` normal 64-wide ones, `miss` normal ones that are not on the line, then the markers.
static void shot(Buf* b, const char* name, int kind, int n, int norm, int miss, u32 bit23)
{
	static const u16 lines[] = { 97, 101, 106, 110 };              // inside every kind of ballast
	static const u16 col[] = { 31 << 5, 31 << 10, 0x7FFF };
	if (n + norm + miss + 3 > 128) return;
	wait_vcount(200);
	s_i = 0;
	for (int i = 0; i < n; i++) obj(s_a0[kind], s_a1[kind], 3 << 10);
	for (int i = 0; i < norm; i++) obj(s_a0[NORM64], s_a1[NORM64], 3 << 10);
	for (int i = 0; i < miss; i++) obj(0, 0xC000, 3 << 10);        // lines 0-63
	for (int m = 0; m < 3; m++) obj(96, (u16)(0xC000 | (64 + 64 * m)), (u16)((m + 1) << 12));
	while (s_i < 128) obj(0x0200, 0, 0);
	OAMW[3] = 0x100; OAMW[7] = 0; OAMW[11] = 0; OAMW[15] = 0x100;  // matrix 0: identity
	R_DISPCNT = (1u << 16) | (1u << 12) | (1u << 4) | bit23 << 23;
	bool ok = R_VCOUNT >= 200;                                     // written inside VBlank
	R_DISPCAP = (1u << 31) | (3u << 20) | (3u << 16) | 16;
	u32 i = 0;
	while ((R_DISPCAP >> 31) && ++i < 4000000) {}
	if (R_DISPCAP >> 31) { R_DISPCAP = 0; ok = false; }
	int c[3] = { 0, 0, 0 };
	for (int l = 0; l < 4 && ok; l++) for (int m = 0; m < 3; m++) {
		int k = 0;                                                 // columns from the marker's left edge; -2: holes
		vu16* p = CAP + lines[l] * 256 + 64 + 64 * m;
		while (k < 64 && (p[k] & 0x7FFF) == col[m]) k++;
		for (int x = k; x < 64; x++) if ((p[x] & 0x7FFF) == col[m]) k = -2;
		if (!l) c[m] = k; else if (c[m] != k) c[m] = -3;           // -3: the four lines differ
		if (k == -2) break;
	}
	buf_printf(b, "%s,%d,%d,%d,%lu,%d,%d,%d,%d\n", name, n, norm, miss, (unsigned long)bit23, c[0], c[1], c[2], ok ? 0 : 1);
}
static void sweep(const char* name, int kind, int from, int to, int by, int norm, u32 bit23)
{
	if (!step(name)) return;
	Buf b = {0};
	for (int n = from; n <= to; n += by) shot(&b, name, kind, n, norm, 0, bit23);
	step_end(name, "dsunits_objw.csv", &b);
}
void part_objw(void)
{
	hw_csv_header("dsunits_objw.csv", "case,ballast,normal,offline,bit23,marker1,marker2,marker3,timeout\n");
	R_VRAMCNT(3) = 0x80;
	R_VRAMCNT(1) = 0x80;
	for (int i = 0; i < 0x2000; i++) ((vu16*)0x06820000)[i] = 0x1111;   // 16 colors, all dots color 1
	R_VRAMCNT(1) = 0x82;                                          // B: engine A OBJ
	BG_PALETTE[0] = 0;
	static const u16 pal[] = { 31, 31 << 5, 31 << 10, 0x7FFF };
	for (int i = 0; i < 4; i++) ((vu16*)0x05000200)[16 * i + 1] = pal[i];
	if (step("objw_control")) {                                   // DS, runs 38-40: 64/64/12, 64/12/0, 64/64/64, 54/0/0
		Buf b = {0};
		shot(&b, "objw_control", NORM64, 31, 0, 0, 0);
		shot(&b, "objw_control", NORM64, 32, 0, 0, 0);
		shot(&b, "objw_control", AFF64, 14, 0, 0, 0);
		shot(&b, "objw_control", AFF64, 15, 0, 0, 0);
		step_end("objw_control", "dsunits_objw.csv", &b);
	}
	sweep("objw_bit23", NORM64, 0, 35, 1, 0, 1);
	sweep("objw_bit23_many", NORM64, 40, 125, 17, 0, 1);
	sweep("objw_aff32", AFF32, 12, 30, 1, 0, 0);
	sweep("objw_aff16", AFF16, 18, 50, 2, 0, 0);
	sweep("objw_dbl64", DBL64, 5, 12, 1, 0, 0);
	sweep("objw_dbl64_2", DBL64, 5, 12, 1, 2, 0);
	if (step("objw_offline")) {                                   // OBJs that are not on the line: 0 or 2 units
		Buf b = {0};
		shot(&b, "objw_offline", NORM64, 31, 0, 0, 0);
		shot(&b, "objw_offline", NORM64, 31, 0, 40, 0);
		step_end("objw_offline", "dsunits_objw.csv", &b);
	}
	for (int i = 0; i < 128; i++) OAMW[4 * i] = 0x0200;
	R_DISPCNT = 1u << 16;
	R_VRAMCNT(1) = 0x80;
}
