// dsunits, display part: when the capture unit writes and reads VRAM, HBlank DMA into a row being shown, and random
// static engine A scenes. Every picture is a display capture into bank D.
#include "dsunits.h"
#include <stdio.h>
#include <string.h>

#define CAP ((vu16*)0x06860000)      // bank D, LCDC
#define SRCB ((vu16*)0x06820000)     // bank B, LCDC
#define BLK(b) ((u32)(b) << 18)      // DISPCNT: VRAM block for source B
static u16 s_pic[256 * 192] __attribute__((aligned(32)));

static void fill16(vu16* p, u16 v, int n)
{
	vu32* q = (vu32*)p;
	u32 w = v | ((u32)v << 16);
	for (int i = 0; i < n / 2; i++) q[i] = w;
}
// Arms a 256x192 capture in VBlank; the picture is the next frame. mode 0 = source A, 1 = source B, 2 = both.
static void cap_arm(int mode, int eva, int evb)
{
	wait_vcount(200);
	R_DISPCAP = (1u << 31) | ((u32)mode << 29) | (3u << 20) | (3u << 16) | ((u32)evb << 8) | (u32)eva;
}
static bool cap_wait(void)
{
	for (u32 i = 0; i < 4000000; i++) if (!(R_DISPCAP >> 31)) return true;
	R_DISPCAP = 0;
	return false;
}

static void capwrite(void)
{
	if (!step("cap_write")) return;
	static const u8 xs[] = { 0, 2, 8, 16, 64, 128, 192, 254 };
	Buf b = {0};
	R_DISPCNT = 1u << 16;            // mode 0, no layers: the backdrop
	BG_PALETTE[0] = 0x1234;
	for (int l = 0; l < REPS_OR(2); l++) for (unsigned i = 0; i < sizeof xs; i += REPS_OR(8) == 1 ? 5 : 1) for (int r = 0; r < REPS_OR(3); r++) {
		int line = l ? 150 : 96;
		vu32* w = (vu32*)(CAP + line * 256 + xs[i]);
		u16 e, s;
		*w = 0;
		cap_arm(0, 16, 0);
		bool ok = cap_poll(w, 0, line - 1, 0, &e, &s);
		ok &= cap_wait();
		buf_printf(&b, "cap_write_l%d,%d,%d\n", line, xs[i], ok ? (int)(u16)(s - e) - (int)LINE_CYC : -99999);
	}
	step_end("cap_write", "dsunits_cap.csv", &b);
}
// The same with one read every 300 cycles (does polling itself hold the capture up?), and the word once it is done.
static void capslow(void)
{
	if (!step("cap_write_slow")) return;
	Buf b = {0};
	R_DISPCNT = 1u << 16;
	BG_PALETTE[0] = 0x1234;
	for (int g = 0; g < 2; g++) {
		vu32* w = (vu32*)(CAP + 96 * 256);
		u16 e, s;
		*w = 0;
		cap_arm(0, 16, 0);
		bool ok = cap_poll(w, 0, 95, g ? 300 : 0, &e, &s);
		cap_wait();
		buf_printf(&b, "cap_write_gap%d,0,%d\ncap_write_gap%d_after,0,%08lx\n", g ? 300 : 0, ok ? (int)(u16)(s - e) - (int)LINE_CYC : -99999,
		           g ? 300 : 0, (unsigned long)*w);
	}
	step_end("cap_write_slow", "dsunits_cap.csv", &b);
}

// Value = system cycles from the start of line r (negative: before it) of the last store that the display still saw
// (last_new) and of the first one it did not (first_old), coarse then fine.
static void capread(void)
{
	static const u8 xs[] = { 0, 1, 8, 16, 64, 128, 200, 255 };
	for (int blend = 0; blend < 1; blend++) {
		if (!step("cap_read")) return;
		Buf b = {0};
		R_DISPCNT = (1u << 16) | BLK(1);
		for (unsigned i = 0; i < sizeof xs; i++) {
			int d0 = -2100, stp = 27;
			for (int pass = 0; pass < 2; pass++) {
				fill16(SRCB, 0x8001, 256 * 192);
				u16 t0;
				cap_arm(1, 0, 16);
				bool ok = srcb_sweep(SRCB, xs[i], 0xFFFE, 20, 160, d0, stp, &t0);
				ok &= cap_wait();
				int last_new = -9999, first_old = 9999, odd = 0;
				for (int r = 0; r < 160; r++) {
					u16 v = CAP[(20 + r) * 256 + xs[i]];
					int d = d0 + stp * r;
					if (v == 0xFFFE) last_new = d;
					else if (v == 0x8001) { if (d < first_old) first_old = d; }
					else odd++;
				}
				buf_printf(&b, "cap_read_%s_last_new,%d,%d\ncap_read_%s_first_old,%d,%d\n", pass ? "fine" : "coarse", xs[i],
				           ok ? last_new : -99999, pass ? "fine" : "coarse", xs[i], ok ? first_old : -99999);
				if (odd) buf_printf(&b, "cap_read_odd,%d,%d\n", xs[i], odd);
				if (first_old == 9999 || last_new == -9999) break;
				d0 = (last_new + first_old) / 2 - 80; stp = 1;
			}
		}
		step_end("cap_read", "dsunits_cap.csv", &b);
	}
}

// Source B and the destination are the same rows of bank D: does the blend read the old picture or its own output?
static void feedback(void)
{
	if (!step("cap_feedback")) return;
	Buf b = {0};
	R_DISPCNT = (1u << 16) | BLK(3);
	BG_PALETTE[0] = 0x001F;                                       // source A: red 31
	for (int i = 0; i < 256 * 192; i++) CAP[i] = 0x8000 | ((i & 31) << 5) | (((i >> 8) & 31) << 10);
	for (int f = 0; f < REPS_OR(3); f++) {
		cap_arm(2, 8, 8);
		bool ok = cap_wait();
		for (int l = 0; l < 192; l += 95) for (int x = 1; x < 256; x += 31)
			buf_printf(&b, "cap_feedback_f%d_l%d,%d,%04x\n", f, l, x, ok ? CAP[l * 256 + x] : 0);
	}
	step_end("cap_feedback", "dsunits_cap.csv", &b);
}

// HBlank DMA0 writes entry l (value 0x8000 | l) at the HBlank of line l, into a bitmap row that every line shows
// (pixels 0-1, 128-129 or 254-255), or into the backdrop's palette entry.
static u32 s_tab[192] __attribute__((aligned(32)));
static void hbd(void)
{
	static const struct { const char* n; u32 dst; int x; } cs[] = {
		{ "hbd_bitmap", 0x06000000, 0 }, { "hbd_bitmap", 0x06000100, 128 }, { "hbd_bitmap", 0x060001FC, 254 },
		{ "hbd_palette", 0x05000000, 0 }, { "hbd_palette", 0x05000000, 128 }, { "hbd_palette", 0x05000000, 254 } };
	if (!step("hbd")) return;
	Buf b = {0};
	for (int i = 0; i < 192; i++) s_tab[i] = (0x8000u | i) * 0x10001u;
	DC_FlushRange(s_tab, sizeof s_tab);
	for (unsigned c = 0; c < sizeof cs / sizeof cs[0]; c++) {
		bool pal = c >= 3;
		R_VRAMCNT(0) = 0x80;
		fill16((vu16*)0x06800000, 0x83FF, 256 * 192);
		R_VRAMCNT(0) = 0x81;                                      // A: engine A BG
		BG_PALETTE[0] = 0x03FF;
		REG16(0x0400000E) = (1u << 14) | (1u << 7) | (1u << 2);   // BG3: 256x256 direct-color bitmap
		REG16(0x04000030) = 0x100; REG16(0x04000032) = 0; REG16(0x04000034) = 0; REG16(0x04000036) = 0;   // every line row 0
		REG32(0x04000038) = 0; REG32(0x0400003C) = 0;
		R_DISPCNT = 5u | (1u << 16) | (pal ? 0 : 1u << 11);
		cap_arm(0, 16, 0);
		REG32(0x040000B8) = 0;
		REG32(0x040000B0) = (u32)s_tab;
		REG32(0x040000B4) = cs[c].dst;
		wait_vcount(230);
		REG32(0x040000B8) = (1u << 31) | (2u << 27) | (1u << 26) | (1u << 25) | (2u << 21) | 1;   // HBlank, 32-bit, repeat, dest fixed
		bool ok = cap_wait();
		REG32(0x040000B8) = 0;
		static const u8 ls[] = { 0, 1, 2, 3, 50, 100, 150, 191 };
		int same = 0, lag = ls[4] - (CAP[50 * 256 + cs[c].x] & 0x3FF);
		for (int l = 8; l < 192; l++) if (l - (CAP[l * 256 + cs[c].x] & 0x3FF) == lag) same++;
		buf_printf(&b, "%s_lag,%d,%d\n%s_lines_at_lag,%d,%d\n", cs[c].n, cs[c].x, ok ? lag : -99999, cs[c].n, cs[c].x, same);
		for (unsigned i = 0; i < sizeof ls; i++)
			buf_printf(&b, "%s_x%d_line,%d,%u\n", cs[c].n, cs[c].x, ls[i], CAP[ls[i] * 256 + cs[c].x] & 0x7FFF);
	}
	R_VRAMCNT(0) = 0x80;
	step_end("hbd", "dsunits_cap.csv", &b);
}

void part_disp(void)
{
	hw_csv_header("dsunits_cap.csv", "case,index,value\n");
	R_VRAMCNT(1) = 0x80; R_VRAMCNT(3) = 0x80;
	R_DISPCAP = 0;
	capwrite();
	capslow();
	capread();
	feedback();
	hbd();
	R_DISPCNT = 1u << 16;
}

// ---- random static scenes ----
// Bank A = BG tiles, maps and bitmaps, B = OBJ, E = BG extended palettes, F = OBJ extended palette. Groups of 12:
// 0 plain, 1 windows, 2 blending, 3 mosaic and everything. All tile, map and bitmap addresses stay inside mapped VRAM.
#define NSCENE 48
static u32 pick(u32 n) { return (rnd() >> 8) % n; }
static void rand_vram(u32 base, u32 bytes)
{
	vu32* p = (vu32*)base;
	for (u32 i = 0; i < bytes / 4; i++) {
		u32 m = rnd(), z = 0;                                     // about half of the 4-bit pixels transparent
		for (int k = 0; k < 8; k++) if (m & (1u << (k + 8))) z |= 0xFu << (4 * k);
		p[i] = rnd() & z;
	}
}
static u32 s_regs[24];
static void rnd_scene(int n)
{
	int grp = n / 12;
	g_seed = 0x9E3779B9u * (u32)(n + 1) + 0x1234567u;
	bool win = grp == 1 || grp == 3, bld = grp >= 2, mos = grp == 3;
	R_DISPCNT = 0;                                                // display off while VRAM is written
	for (int i = 0; i < 256; i++) { BG_PALETTE[i] = (u16)(rnd() & 0x7FFF); SPRITE_PALETTE[i] = (u16)(rnd() & 0x7FFF); }
	static const u8 modes[12] = { 0, 1, 2, 3, 4, 5, 0, 3, 5, 0, 4, 5 };
	int mode = modes[n % 12];
	u32 dc = (u32)mode | (1u << 16) | (1u << 4);                  // OBJ tiles 1D
	dc |= pick(3) << 20;                                          // boundary 32 / 64 / 128
	dc |= (1u << 12) | ((pick(16) | (mode ? 8 : 1)) << 8);        // OBJ on, random BGs
	dc |= (1u << 6);                                              // bitmap OBJ 1D
	if (pick(2)) dc |= (1u << 30) | (1u << 31);                   // extended palettes
	if (win) dc |= pick(8) << 13;
	for (int g = 0; g < 4; g++) {
		bool affine = (g == 2 && (mode == 2 || mode == 4 || mode == 5)) || (g == 3 && mode >= 1 && mode <= 5);
		bool ext = (g == 2 && mode == 5) || (g == 3 && mode >= 3);
		u32 c = pick(4) | (pick(4) << 2) | (pick(2) << 7) | ((pick(8)) << 8);   // priority, chars 0-48K, maps 0-14K
		if (mos) c |= pick(2) << 6;
		if (affine) c |= (pick(2) << 13) | (pick(3) << 14);
		else c |= (pick(2) << 13) | (pick(4) << 14);
		if (ext && (c & 0x80)) {                                  // a bitmap: 256x256 of 8 or 16 bits, or 128x128
			c = (c & ~((3u << 14) | (0x1Fu << 8))) | (pick(2) << 14);
		}
		REG16(0x04000008 + 2 * g) = (u16)c;
		s_regs[1 + g] = c;
		REG32(0x04000010 + 4 * g) = rnd() & 0x01FF01FF;
		if (g >= 2) {
			u32 a = 0x04000020 + 0x10 * (g - 2);
			REG16(a + 0) = (u16)(256 + (s32)pick(257) - 128); REG16(a + 2) = (u16)((s32)pick(129) - 64);
			REG16(a + 4) = (u16)((s32)pick(129) - 64); REG16(a + 6) = (u16)(256 + (s32)pick(257) - 128);
			REG32(a + 8) = (u32)((s32)pick(1 << 16) - 8192); REG32(a + 12) = (u32)((s32)pick(1 << 16) - 8192);
		}
	}
	u32 w0h = rnd() & 0xFFFF, w1h = rnd() & 0xFFFF, w0v = pick(192) | (pick(192) << 8), w1v = pick(192) | (pick(192) << 8);
	if (pick(4)) { u32 a = w0h & 255, b = w0h >> 8; if (a < b) w0h = (a << 8) | b; a = w0v & 255; b = w0v >> 8; if (a < b) w0v = (a << 8) | b; }
	REG32(0x04000040) = w0h | (w1h << 16);
	REG32(0x04000044) = w0v | (w1v << 16);
	REG32(0x04000048) = rnd() & 0x3F3F3F3F;
	REG32(0x0400004C) = mos ? rnd() & 0xFFFF : 0;
	u32 bc = bld ? rnd() & 0x3FFF : 0, ba = pick(20) | (pick(20) << 8), by = pick(20);
	REG16(0x04000050) = (u16)bc; REG16(0x04000052) = (u16)ba; REG32(0x04000054) = by;
	s_regs[5] = w0h | (w1h << 16); s_regs[6] = w0v | (w1v << 16); s_regs[7] = REG32(0x04000048);
	s_regs[8] = REG32(0x0400004C); s_regs[9] = bc | (ba << 16); s_regs[10] = by;
	for (int i = 0; i < 128; i++) {                               // OAM: 14 objects, the rest hidden; random affine sets
		vu16* o = (vu16*)(0x07000000 + 8 * i);
		if (i < 14) {
			u32 aff = pick(3) == 0, md = pick(6);                 // 0-2 normal, 3 semi-transparent, 4 window, 5 bitmap
			md = md < 3 ? 0 : md - 2;
			if (md == 2 && !win) md = 0;
			if (md == 1 && !bld) md = 0;
			o[0] = (u16)(pick(192) | (aff << 8) | ((aff & pick(2)) << 9) | (md << 10) | ((mos ? pick(2) : 0) << 12) |
			             ((md == 3 ? 0 : pick(2)) << 13) | (pick(3) << 14));
			o[1] = (u16)(pick(512) | (pick(32) << 9) | (pick(4) << 14));
			o[2] = (u16)(pick(md == 3 ? 256 : 512) | (pick(4) << 10) | (pick(16) << 12));
		} else { o[0] = 0x0200; o[1] = 0; o[2] = 0; }
		o[3] = (u16)((i & 3) == 0 || (i & 3) == 3 ? 256 + (s32)pick(257) - 128 : (s32)pick(129) - 64);
	}
	s_regs[0] = dc;
	wait_vcount(200);
	R_DISPCNT = dc;
}

void part_rand2d(void)
{
	bool any = false;
	hw_csv_header("dsunits_r2d.csv", "scene,crc_picture,crc_rows\n");
	hw_csv_header("dsunits_r2d_regs.csv", "scene,dispcnt,bg0cnt,bg1cnt,bg2cnt,bg3cnt,winh,winv,winin_out,mosaic,bldcnt_alpha,bldy\n");
	for (int n = 0; n < NSCENE; n++) {
		char key[24]; snprintf(key, sizeof key, "r2d_%02d", n);
		if (!step(key)) continue;
		if (!any) {
			any = true;
			R_DISPCNT = 0;
			R_VRAMCNT(0) = 0x80; R_VRAMCNT(1) = 0x80; R_VRAMCNT(4) = 0x80; R_VRAMCNT(5) = 0x80;
			g_seed = 0xC0FFEE01;
			rand_vram(0x06800000, 128 * 1024);
			rand_vram(0x06820000, 128 * 1024);
			for (int i = 0; i < 16 * 1024; i++) ((vu16*)0x06880000)[i] = (u16)(rnd() & 0x7FFF);
			for (int i = 0; i < 8 * 1024; i++) ((vu16*)0x06890000)[i] = (u16)(rnd() & 0x7FFF);
			R_VRAMCNT(0) = 0x81; R_VRAMCNT(1) = 0x82; R_VRAMCNT(4) = 0x84; R_VRAMCNT(5) = 0x85;
			R_VRAMCNT(3) = 0x80;
		}
		rnd_scene(n);
		wait_vcount(100); wait_vcount(190);                       // one whole frame shown before the captured one
		cap_arm(0, 16, 0);
		bool ok = cap_wait();
		for (int i = 0; i < 256 * 192 / 2; i++) ((u32*)s_pic)[i] = ((vu32*)CAP)[i];
		Buf r = {0};
		buf_printf(&r, "%d", n);
		for (int i = 0; i < 11; i++) buf_printf(&r, ",%08lx", (unsigned long)s_regs[i]);
		buf_printf(&r, "\n");
		buf_append(&r, "dsunits_r2d_regs.csv");
		if (!hw_save_ok) {                                        // the picture itself: the SD card only
			char fn[32]; snprintf(fn, sizeof fn, "dsunits_r2d_%02d.bin", n);
			hw_write(fn, s_pic, sizeof s_pic);
		}
		Buf b = {0};
		buf_printf(&b, "%d,%04x,", n, ok ? crc16(s_pic, sizeof s_pic, 0xFFFF) : 0);
		for (int l = 0; l < 192; l++) buf_printf(&b, "%04x", crc16(s_pic + l * 256, 512, 0xFFFF));
		buf_printf(&b, "\n");
		step_end(key, "dsunits_r2d.csv", &b);
	}
	R_DISPCNT = 1u << 16;
	REG16(0x04000050) = 0; REG32(0x0400004C) = 0;
	R_VRAMCNT(0) = 0x80; R_VRAMCNT(1) = 0x80; R_VRAMCNT(4) = 0; R_VRAMCNT(5) = 0;
}
