// dstrip3, one question: what does the DS show when an immediate DMA rewrites all of engine A's OAM and runs over the end of a line (R172)?
// The old and the new list draw the same 48 OBJs of 32 x 32, a full picture: the old one from entries 0, 2 ... 94 in red, the new one from entries
// 127, 125 ... 33 in green. The backdrop is blue. So a dot is old, new or lost, and its column names both entries. Where both entries were read,
// the lower number wins: old.
//   full   all 48 OBJs            row    only the 8 of lines 96-127, so that the DS's scan has less to do
// `asked` has 14 chosen starts, three times each; `sweep` one every 50 cycles from line 95 to line 97. The DMA's length is taken each time,
// and in VBlank and at line 40 for comparison: longer near the scan = the DS makes it wait.
#include "d3.h"
#include <stdio.h>
#include <string.h>
#define CAP ((vu16*)0x06860000)                             // bank D
#define OAMW ((vu32*)0x07000000)
#define L0 94                                               // the lines that are written down
#define NL 10
#define MARK 0x5A5A                                         // no capture leaves this
#define RED 31
#define GREEN (31 << 5)
#define BLUE (31 << 10)
static u32 s_list[2][256] __attribute__((aligned(32)));

static void lists(bool row)
{
	for (int b = 0; b < 2; b++) for (int n = 0; n < 128; n++) {
		int p = b ? 127 - n : n;
		bool on = !(p & 1) && p / 2 < 48;
		p /= 2;
		if (row && p / 8 != 3) on = false;
		s_list[b][2 * n] = on ? (u32)(p / 8 * 32) | (u32)(p % 8 * 32) << 16 | 2u << 30 : 1u << 9;
		s_list[b][2 * n + 1] = on ? (u32)b << 12 : 0;          // tile 0, palette 0 or 1
	}
	DC_FlushRange(s_list, sizeof s_list);
}
static char kind(u16 v)
{
	v &= 0x7FFF;
	return v == RED ? 'o' : v == GREEN ? 'n' : v == BLUE ? 'l' : 'x';
}
static void one(Buf* b, const char* set, bool row, int line, int tick, int r)
{
	s32 t0 = 0, t1 = 0;
	wait_vcount(200);
	for (int i = 0; i < 256; i++) OAMW[i] = s_list[0][i];
	for (int i = L0 * 256; i < (L0 + NL) * 256; i += 2) ((vu32*)CAP)[i / 2] = MARK * 0x10001u;
	int v = R_VCOUNT;
	R_DISPCAP = 1u << 31 | 3u << 20 | 3u << 16 | 16;           // engine A's picture, 256 x 192, into bank D
	bool ok = dma_in_line(line, tick, (u32)s_list[1], (u32)OAMW, 1u << 26 | 256, &t0, &t1);
	ok &= v >= 200 && v < 262;                              // armed in time for this frame, the one the DMA runs in
	u32 i = 0;
	while (R_DISPCAP >> 31 && ++i < 4000000) {}
	if (R_DISPCAP >> 31) { R_DISPCAP = 0; ok = false; }
	int wrong = 0;                                          // words in OAM that are not the new list's (affine parameters included)
	for (int k = 0; k < 256; k++) wrong += OAMW[k] != s_list[1][k];
	int early = 0, late = 0;                                // lines outside the table that are not all old, or not all new
	for (int y = 0; y < 192; y++) if (y < L0 || y >= L0 + NL) {
		bool shown = !row || y / 32 == 3;
		char want = !shown ? 'l' : y < L0 ? 'o' : 'n';
		bool all = true;
		for (int x = 0; x < 256 && all; x++) all = kind(CAP[y * 256 + x]) == want;
		if (!all) { if (y < L0) early++; else late++; }
	}
	for (int y = L0; y < L0 + NL; y++) {
		int n[3] = { 0, 0, 0 };
		char s[8 * 256 / 4], st = 0;
		int k = 0, from = 0;
		s[0] = 0;
		for (int x = 0; x <= 256; x++) {
			char c = x < 256 ? kind(CAP[y * 256 + x]) : 0;
			if (c == 'o') n[0]++; else if (c == 'n') n[1]++; else if (c == 'l') n[2]++;
			if (c == st) continue;
			if (st && k < (int)sizeof s - 8) k += snprintf(s + k, sizeof s - k, "%s%c%d", from ? " " : "", st, x - from);
			st = c; from = x;
		}
		buf_printf(b, "%s,%s,%d,%d,%d,%d,%ld,%ld,%d,%d,%d,%d,%d,%d,%d,%s\n", set, row ? "row" : "full", line, tick, r, ok, (long)t0, (long)t1, wrong, early, late,
		           y, n[0], n[1], n[2], s);
	}
}
void part_oam(void)
{
	static const u16 at[14][2] = { { 96, 50 }, { 96, 200 }, { 96, 400 }, { 96, 1065 }, { 96, 1500 }, { 96, 1620 }, { 96, 1800 }, { 96, 1900 },
		{ 96, 1950 }, { 96, 2000 }, { 96, 2050 }, { 96, 2100 }, { 97, 50 }, { 97, 100 } };
	header("d3_oam.csv", "set,list,line,tick,try,ok,start,end,oam_wrong,early,late,y,old,new,lost,dots\n");
	R_VRAMCNT(1) = 0x80; R_VRAMCNT(3) = 0x80;
	for (int i = 0; i < 1024; i++) ((vu32*)0x06820000)[i] = 0x11111111;
	R_VRAMCNT(1) = 0x82;                                    // B: engine A's OBJs; D: the capture
	BG_PALETTE[0] = BLUE;
	((vu16*)0x05000200)[1] = RED; ((vu16*)0x05000200)[17] = GREEN;
	REG16(0x04000050) = 0; REG16(0x0400006C) = 0;
	R_DISPCNT = 1u << 16 | 1u << 12 | 1u << 4;              // OBJs only, 1D
	for (int row = 0; row < 2; row++) {
		const char* ln = row ? "row" : "full";
		char key[32];
		snprintf(key, sizeof key, "oam_length_%s", ln);        // no scan in VBlank; line 40 has the old list's
		lists(row);
		if (step(key)) {
			Buf b = {0};
			for (int r = 0; r < 3; r++) for (int k = 0; k < 4; k++) {
				s32 t0 = 0, t1 = 0;
				static const u16 w[4][2] = { { 220, 100 }, { 220, 1900 }, { 40, 100 }, { 40, 1000 } };
				wait_vcount(200);
				for (int i = 0; i < 256; i++) OAMW[i] = s_list[0][i];
				bool ok = dma_in_line(w[k][0], w[k][1], (u32)s_list[1], (u32)OAMW, 1u << 26 | 256, &t0, &t1);
				int wrong = 0;
				for (int i = 0; i < 256; i++) wrong += OAMW[i] != s_list[1][i];
				buf_printf(&b, "length,%s,%d,%d,%d,%d,%ld,%ld,%d,0,0,-1,0,0,0,-\n", ln, w[k][0], w[k][1], r, ok, (long)t0, (long)t1, wrong);
			}
			step_end(key, "d3_oam.csv", &b);
		}
		snprintf(key, sizeof key, "oam_asked_%s", ln);
		if (step(key)) {
			Buf b = {0};
			for (int k = 0; k < 14; k++) for (int r = 0; r < 3; r++) one(&b, "asked", row, at[k][0], at[k][1], r);
			step_end(key, "d3_oam.csv", &b);
		}
		for (int l = 95; l < 98; l++) {
			snprintf(key, sizeof key, "oam_sweep_%s_%d", ln, l);
			if (!step(key)) continue;
			Buf b = {0};
			for (int t = 25; t < 2130; t += 50) one(&b, "sweep", row, l, t, 0);
			step_end(key, "d3_oam.csv", &b);
		}
	}
	for (int i = 0; i < 128; i++) OAMW[2 * i] = 1u << 9;
	R_VRAMCNT(1) = 0x80;
}
