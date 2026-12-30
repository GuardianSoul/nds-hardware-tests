// dsunits, 2D latch part: one store at a chosen tick of line 96, and the first captured line that shows it: OAM of OBJ 0
// and OBJ 127, OBJ texels, OBJ palette, BG2X / BG2Y with a step per line. Register writes inside line 96, dot by dot.
// DMA3 to and from VRAM while it is displayed.
#include "dsunits.h"
#include <stdio.h>
#include <string.h>

#define CAP ((vu16*)0x06860000)      // bank D
#define LN 96
static const u16 s_ticks[] = { 50, 400, 1000, 1600, 2100 };
#define NT ((int)(sizeof s_ticks / sizeof s_ticks[0]))
#define OBJP ((vu16*)0x05000200)
#define OAMW ((vu16*)0x07000000)
#define ROWTEX (4 * 8 * 64)          // the first texels of row 32 of a 64x64, 8-bit, 1D-mapped OBJ at tile 0

static bool shot(int tick, u32 addr, u32 val, bool w32, int* at)
{
	wait_vcount(200);
	R_DISPCAP = (1u << 31) | (3u << 20) | (3u << 16) | 16;
	bool ok = store_at(LN, tick, addr, val, w32, at);
	for (u32 i = 0; i < 4000000; i++) if (!(R_DISPCAP >> 31)) return ok;
	R_DISPCAP = 0;
	return false;
}
// The first line from LN - 2 on with a pixel of color c in [x0, x0 + n), and how many such pixels that line has.
static int first_line(int x0, int n, u16 c, int* cnt)
{
	for (int l = LN - 2; l < LN + 8; l++) {
		int k = 0;
		for (int x = x0; x < x0 + n; x++) if ((CAP[l * 256 + x] & 0x7FFF) == c) k++;
		if (k) { *cnt = k; return l; }
	}
	*cnt = 0;
	return -1;
}
static void obj_tiles(void)
{
	R_VRAMCNT(1) = 0x80;
	for (int i = 0; i < 0x2000; i++) ((vu16*)0x06820000)[i] = 0x0101;
	R_VRAMCNT(1) = 0x82;                                          // B: engine A OBJ
	OBJP[1] = 31; OBJP[2] = 31 << 5;
	BG_PALETTE[0] = 31 << 10;
	R_DISPCNT = (1u << 16) | (1u << 12) | (1u << 4);              // OBJ only, 1D
	for (int i = 0; i < 128; i++) { OAMW[4 * i] = 0x0200; OAMW[4 * i + 1] = 0; OAMW[4 * i + 2] = 0; }
}
static void oam(void)
{
	static const struct { const char* n; int idx; bool full; } cs[] = {
		{ "lat_oam0", 0, false }, { "lat_oam127", 127, false }, { "lat_oam127full", 127, true } };
	for (int c = 0; c < 3; c++) {
		if (!step(cs[c].n)) continue;
		Buf b = {0};
		obj_tiles();
		vu16* o = OAMW + 4 * cs[c].idx;
		if (cs[c].full) for (int i = 0; i < 127; i++) {           // 8x32 objects, 8 dots each on lines 88-119, at X 224
			OAMW[4 * i] = 0x8000 | 0x2000 | 88; OAMW[4 * i + 1] = 0x4000 | 224; OAMW[4 * i + 2] = 0;
		}
		o[0] = 0x2000 | 70;                                       // 64x64, 256 colors, lines 70-133
		for (int t = 0; t < NT; t++) {
			int at, n1, n2;
			o[1] = 0xC000;                                        // X 0, moved to X 128
			bool ok = shot(s_ticks[t], (u32)&o[1], 0xC000 | 128, false, &at);
			int l = first_line(128, 64, 31, &n1), old = -1;
			for (int y = LN - 2; y < LN + 8; y++) for (int x = 0; x < 64; x++) if ((CAP[y * 256 + x] & 0x7FFF) == 31) old = y;
			first_line(0, 64, 31, &n2);
			buf_printf(&b, "%s_new,%d,%d\n%s_new_dots,%d,%d\n%s_last_old,%d,%d\n", cs[c].n, s_ticks[t], ok ? l : -9, cs[c].n, s_ticks[t], n1,
			           cs[c].n, s_ticks[t], old);
			buf_printf(&b, "%s_tick,%d,%d\n", cs[c].n, s_ticks[t], at);
		}
		step_end(cs[c].n, "dsunits_lat.csv", &b);
	}
}
static void objdata(void)           // an affine OBJ with PD = 0 shows its row 32 on every line
{
	static const char* const nm[] = { "lat_objtex_left", "lat_objtex_right", "lat_objpal" };
	for (int c = 0; c < 3; c++) {
		if (!step(nm[c])) continue;
		Buf b = {0};
		obj_tiles();
		OAMW[0] = 0x2000 | 0x0100 | 70; OAMW[1] = 0xC000 | 64; OAMW[2] = 0;
		OAMW[3] = 0x100; OAMW[7] = 0; OAMW[11] = 0; OAMW[15] = 0;
		u32 tex = 0x06400000 + ROWTEX + (c == 1 ? 7 * 64 + 4 : 0);
		for (int t = 0; t < NT; t++) {
			int at, n;
			if (c < 2) REG32(tex) = 0x01010101; else OBJP[1] = 31;
			bool ok = c < 2 ? shot(s_ticks[t], tex, 0x02020202, true, &at) : shot(s_ticks[t], (u32)&OBJP[1], 31 << 5, false, &at);
			int l = first_line(64, 64, 31 << 5, &n);
			buf_printf(&b, "%s_new,%d,%d\n%s_new_dots,%d,%d\n%s_tick,%d,%d\n", nm[c], s_ticks[t], ok ? l : -9, nm[c], s_ticks[t], n, nm[c], s_ticks[t], at);
		}
		step_end(nm[c], "dsunits_lat.csv", &b);
	}
}
static void bgref(void)             // PA = PC = 0: a line shows one bitmap column (BG2X, PB = 1.0) or row (BG2Y, PD = 1.0)
{
	static const u16 tk[] = { 100, 1000, 1650, 1900, 2050 };
	for (int c = 0; c < 2; c++) {
		const char* nm = c ? "lat_bg2y" : "lat_bg2x";
		if (!step(nm)) continue;
		Buf b = {0};
		R_VRAMCNT(0) = 0x80;
		for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x += 2) {
			u32 v = c ? y * 0x10001u : (u32)x | ((u32)(x + 1) << 16);
			((vu32*)0x06800000)[(y * 256 + x) / 2] = v | 0x80008000u;
		}
		R_VRAMCNT(0) = 0x81;                                      // A: engine A BG
		R_DISPCNT = 5u | (1u << 16) | (1u << 10);
		REG16(0x0400000C) = (1u << 14) | (1u << 13) | (1u << 7) | (1u << 2);
		REG16(0x04000020) = 0; REG16(0x04000022) = c ? 0 : 0x100; REG16(0x04000024) = 0; REG16(0x04000026) = c ? 0x100 : 0;
		for (int t = 0; t < 5; t++) {
			int at;
			REG32(0x04000028) = 0; REG32(0x0400002C) = 0;
			bool ok = shot(tk[t], c ? 0x0400002C : 0x04000028, 200 << 8, true, &at);
			buf_printf(&b, "%s_tick,%d,%d\n", nm, tk[t], ok ? at : -99999);
			for (int l = LN - 1; l <= LN + 4; l++)
				buf_printf(&b, "%s_t%d,%d,%d\n", nm, tk[t], l, CAP[l * 256] & 0xFF);
			buf_printf(&b, "%s_t%d_x255,%d,%d\n", nm, tk[t], LN, CAP[LN * 256 + 255] & 0xFF);
		}
		step_end(nm, "dsunits_lat.csv", &b);
	}
	R_VRAMCNT(0) = 0x80;
}
// ---- writes inside a displayed line: every dot of lines 95-100 against a still picture with the old and with the new
// value. A line is written as runs: o = as the old picture, n = as the new one, x = neither (with its first colors),
// s = both pictures are the same there.
#define ML (LN - 1)
static u16 s_ref[2][6][256];
static void rows(u16 (*d)[256])
{
	for (int l = 0; l < 6; l++) for (int x = 0; x < 256; x++) d[l][x] = CAP[(ML + l) * 256 + x] & 0x7FFF;
}
static void midcase(const char* nm, u32 addr, u16 old, u16 val)
{
	static const u16 tk[] = { 50, 400, 800, 1200 };
	static u16 got[6][256];
	int at;
	Buf b = {0};
	bool ok = true;
	for (int r = 0; r < 2; r++) {                                 // the two still pictures
		wait_vcount(200);
		REG16(addr) = r ? val : old;
		ok &= shot(50, addr, r ? val : old, false, &at);
		rows(s_ref[r]);
	}
	int diff = 0;
	for (int l = 0; l < 6; l++) for (int x = 0; x < 256; x++) diff += s_ref[0][l][x] != s_ref[1][l][x];
	buf_printf(&b, "%s,ok,%d\n%s,still_dots_that_differ,%d\n", nm, ok, nm, diff);
	for (int t = 0; t < 4 && diff; t++) {
		wait_vcount(200);
		REG16(addr) = old;
		ok = shot(tk[t], addr, val, false, &at);
		rows(got);
		buf_printf(&b, "%s_tick,t%d,%d\n", nm, tk[t], ok ? at : -99999);
		for (int l = 0; l < 6; l++) {
			buf_printf(&b, "%s,t%d_l%d,", nm, tk[t], ML + l);
			char st = 0;
			int len = 0, from = 0;
			for (int x = 0; x <= 256; x++) {
				char c = 0;
				if (x < 256) {
					u16 g = got[l][x], o = s_ref[0][l][x], n = s_ref[1][l][x];
					c = g == o && g == n ? 's' : g == o ? 'o' : g == n ? 'n' : 'x';
					if (c == 's' && st && st != 'x') c = st;      // equal dots stay in the run they are in
				}
				if (c != st) {
					if (st) buf_printf(&b, "%s%c%d", from ? " " : "", st, len);
					if (st == 'x') for (int k = from; k < x && k < from + 8; k++) buf_printf(&b, ":%04x", got[l][k]);
					st = c; from = x; len = 0;
				}
				len++;
			}
			buf_printf(&b, "\n");
		}
	}
	wait_vcount(200);
	REG16(addr) = old;
	step_end(nm, "dsunits_mid.csv", &b);
}
static void midline(void)
{
	hw_csv_header("dsunits_mid.csv", "case,index,value\n");
	// BG0 and BG3: 256-color text, tile column c shows colors 8c + x (rows of a tile and odd map rows differ); the same
	// tiles with all bits of the color flipped at character base 2
	for (int i = 0; i < 256; i++) BG_PALETTE[i] = (u16)((i & 31) | ((i >> 5) << 5) | 8 << 10);
	R_VRAMCNT(0) = 0x80;
	for (int i = 0; i < 64; i++) for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x += 2) {
		u32 v = ((i & 31) * 8 + x) ^ (y << 5), w = v + 1;
		if (i & 32) { v ^= 0xFF; w ^= 0xFF; }
		u32 o = (i * 64 + y * 8 + x) / 2;
		((vu16*)0x06804000)[o] = (u16)(v | w << 8);
		((vu16*)0x06808000)[o] = (u16)((v | w << 8) ^ 0xFFFF);
	}
	for (int i = 0; i < 1024; i++) ((vu16*)0x06800000)[i] = (u16)((i & 31) | (i & 32));
	R_VRAMCNT(0) = 0x81;
	const u16 bg = (1u << 7) | (1u << 2);                         // map base 0, character base 1
	REG16(0x04000008) = bg; REG16(0x0400000E) = bg;
	REG32(0x04000010) = 0; REG32(0x0400001C) = 0;
	REG16(0x04000030) = 0x100; REG16(0x04000032) = 0; REG16(0x04000034) = 0; REG16(0x04000036) = 0;
	REG32(0x04000038) = 0; REG32(0x0400003C) = 100 << 8;          // BG3 rotated (mode 1): row 100 on every line
	static const struct { const char* n; u32 a; u16 o, v; u8 bgs; } cs[] = {
		{ "mid_hofs_0_64", 0x04000010, 0, 64, 1 }, { "mid_hofs_3_67", 0x04000010, 3, 67, 1 }, { "mid_hofs_0_5", 0x04000010, 0, 5, 1 },
		{ "mid_vofs_0_3", 0x04000012, 0, 3, 1 }, { "mid_vofs_0_8", 0x04000012, 0, 8, 1 },
		{ "mid_charbase", 0x04000008, (1u << 7) | (1u << 2), (1u << 7) | (2u << 2), 1 },
		{ "mid_bgmode", 0x04000000, 1u << 11, (1u << 11) | 1, 8 }, { "mid_mbright", 0x0400006C, 0, (1u << 14) | 8, 1 } };
	for (unsigned i = 0; i < sizeof cs / sizeof cs[0]; i++) {
		if (!step(cs[i].n)) continue;
		R_DISPCNT = (1u << 16) | (u32)cs[i].bgs << 8;
		midcase(cs[i].n, cs[i].a, cs[i].o, cs[i].v);
	}
	if (step("mid_objpal")) {
		obj_tiles();
		for (int i = 0; i < 4; i++) { OAMW[4 * i] = 0x2000 | 70; OAMW[4 * i + 1] = (u16)(0xC000 | 64 * i); }
		midcase("mid_objpal", 0x05000202, 31, 31 << 5);
	}
}
static u32 s_ram[512] __attribute__((aligned(32)));
static void dmadisp(void)
{
	if (!step("dmadisp")) return;
	Buf b = {0};
	R_VRAMCNT(0) = 0x80; R_VRAMCNT(1) = 0x80;
	for (int i = 0; i < 32 * 1024; i++) ((vu32*)0x06800000)[i] = 0x01020304u + i;
	R_VRAMCNT(0) = 0x81;
	for (int g = 0; g < 4; g++) { REG16(0x04000008 + 2 * g) = (u16)((1u << 7) | (g << 8) | (1u << 2) | g); REG32(0x04000010 + 4 * g) = 0; }
	DC_FlushRange(s_ram, sizeof s_ram);
	static const char* const cn[] = { "vblank_shown_bank", "vblank_other_bank", "display_shown_bank", "display_other_bank" };
	R_DISPCNT = (1u << 16) | (0xFu << 8);                         // four 256-color text BGs from bank A
	wait_vcount(100); wait_vcount(200);
	for (int c = 0; c < 4; c++) for (int rd = 0; rd < 2; rd++) for (int w = 0; w < 2; w++) {
		u32 v = c & 1 ? 0x06820000 : 0x06010000;
		u32 mn = ~0u, mx = 0, sum = 0;
		for (int r = 0; r < 8; r++) {
			u32 t = dma_at(c < 2 ? 200 : LN + 8 * r - 32, 60, rd ? v : (u32)s_ram, rd ? (u32)s_ram : v, (w ? 1u << 26 : 0) | 512);
			if (t < mn) mn = t;
			if (t > mx) mx = t;
			sum += t;
		}
		buf_printf(&b, "%s_%s_%d,min,%lu\n%s_%s_%d,max,%lu\n%s_%s_%d,avg,%lu\n", cn[c], rd ? "read" : "write", w ? 32 : 16, (unsigned long)mn,
		           cn[c], rd ? "read" : "write", w ? 32 : 16, (unsigned long)mx, cn[c], rd ? "read" : "write", w ? 32 : 16, (unsigned long)(sum / 8));
		DC_InvalidateRange(s_ram, sizeof s_ram);
	}
	step_end("dmadisp", "dsunits_dmadisp.csv", &b);
}
void part_latch(void)
{
	hw_csv_header("dsunits_lat.csv", "case,index,value\n");
	hw_csv_header("dsunits_dmadisp.csv", "case,index,value\n");
	R_VRAMCNT(3) = 0x80;
	R_DISPCAP = 0;
	oam();
	objdata();
	bgref();
	midline();
	dmadisp();
	for (int i = 0; i < 128; i++) OAMW[4 * i] = 0x0200;
	R_DISPCNT = 1u << 16;
	R_VRAMCNT(0) = 0x80; R_VRAMCNT(1) = 0x80;
}
