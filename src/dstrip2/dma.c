// dstrip2, three DMA questions.
//   dir    does an address that counts down cost a new burst for every unit, like a fixed one, or nothing, like one that counts up?
//          The DS: a new burst for every unit (RULES.md, R444)
//   cnt    CNT written while an HBlank DMA starts or runs: is the transfer done, dropped, or longer than asked for? The target is one word that
//          nothing uses, so even a transfer of 2,097,152 units does no harm; two of those end a sweep.
//          The DS: from 13 cycles before the start a stop comes too late. CNT = 0 in the first 4 of them runs all 64 units, but as 16 bits with
//          addresses that count up. `words` says 1 there, because only the target word is read back; `took` shows the 64 units (R445)
//   route  two channels at one VBlank whose data go different ways: how much later does channel 1 read its first word?
//          The DS: by the units' own time, and 5 cycles at most for main RAM (R446)
#include "d2.h"
#include <stdio.h>
#include <string.h>
#define VD 0x06860000u                                      // bank D, for the CPU and the DMA only
#define NMAX 256
static u32 s_a[NMAX] __attribute__((aligned(32))), s_b[NMAX + 16] __attribute__((aligned(32)));
#define U32 (1u << 26)
#define DEC 1u
#define FIX 2u
static u32 word(int i) { return 0x5A000000u | (u32)i * 0x00010001u; }
static void src_fill(void)
{
	for (int i = 0; i < NMAX; i++) s_a[i] = word(i);
	DC_FlushRange(s_a, sizeof s_a);
}

static void dir_row(Buf* b, const char* from, const char* to, u32 s, u32 d, int sm, int dm, bool io)
{
	static const char* const mn[3] = { "up", "down", "fixed" };
	static const u16 ns[7] = { 1, 2, 4, 8, 16, 64, 256 };
	for (int w = 1; w >= 0; w--) for (int k = 0; k < 7; k++) {
		u32 n = ns[k], z = w ? 4 : 2, sad = s + (sm == DEC ? (n - 1) * z : 0), dad = d + (dm == DEC ? (n - 1) * z : 0), t = ~0u;
		wait_vcount(194);
		for (int r = 0; r < 4; r++) {
			u32 x = dma_time(3, sad, dad, (w ? U32 : 0) | (u32)sm << 23 | (u32)dm << 21 | n);
			if (x < t) t = x;
		}
		if (d == (u32)s_b) DC_InvalidateRange(s_b, sizeof s_b);
		long bad = 0;                                         // units at the target that are not what the source held
		if (!io) for (u32 i = 0; i < n; i++) {
			u32 si = sm == FIX ? 0 : sm == DEC ? n - 1 - i : i, di = dm == FIX ? 0 : dm == DEC ? n - 1 - i : i;
			if (dm == FIX && i != n - 1) continue;
			if (w) bad += ((vu32*)d)[di] != ((vu32*)s)[si]; else bad += ((vu16*)d)[di] != ((vu16*)s)[si];
		}
		buf_printf(b, "%s,%s,%s,%s,%d,%lu,%lu,%ld\n", from, to, mn[sm], mn[dm], w ? 32 : 16, (unsigned long)n, (unsigned long)t, bad);
	}
}
void part_dir(void)
{
	static const struct { const char* n; u32 a; } to[3] = { { "vram", VD }, { "palette", 0x05000000 }, { "oam", 0x07000000 } };
	header("d2_dir.csv", "from,to,source,target,bits,units,cycles,wrong\n");
	R_VRAMCNT(3) = 0x80;
	src_fill();
	for (int t = 0; t < 3; t++) for (int m = 0; m < 3; m++) {
		char key[32];
		snprintf(key, sizeof key, "dir_main_%s_%d", to[t].n, m);
		if (!step(key)) continue;
		Buf b = {0};
		dir_row(&b, "main", to[t].n, (u32)s_a, to[t].a, m, 0, false);
		step_end(key, "d2_dir.csv", &b);
	}
	for (int f = 0; f < 2; f++) for (int m = 0; m < 3; m++) {    // into main RAM: from VRAM, from the timer
		char key[32];
		snprintf(key, sizeof key, "dir_%s_main_%d", f ? "io" : "vram", m);
		if (!step(key)) continue;
		for (int i = 0; i < NMAX; i++) ((vu32*)VD)[i] = word(i);
		DC_FlushRange(s_b, sizeof s_b);
		DC_InvalidateRange(s_b, sizeof s_b);
		Buf b = {0};
		dir_row(&b, f ? "io" : "vram", "main", f ? 0x04000100 : VD, (u32)s_b, f ? FIX : 0, m, f);
		step_end(key, "d2_dir.csv", &b);
	}
	REG32(0x040000DC) = 0;
}

static u32 s_word[8] __attribute__((aligned(32)));
static void put_word(u32 at, u32 v)                          // through DMA3: shared WRAM is not in the CPU's map
{
	s_word[0] = v;
	DC_FlushRange(s_word, sizeof s_word);
	dma_time(3, (u32)s_word, at, U32 | 1);
}
static u32 get_word(u32 at)
{
	DC_FlushRange(s_word, sizeof s_word);
	dma_time(3, at, (u32)&s_word[4], U32 | 1);
	DC_InvalidateRange(s_word, sizeof s_word);
	return s_word[4];
}
#define HB_N 64
void part_cnt(void)
{
	static const char* const tn[3] = { "main", "wram", "vram" };
	const u32 ta[3] = { (u32)s_b, 0x03000000, VD };
	header("d2_cnt.csv", "target,write,tick,try,ok,before,after,took,cnt,words\n");
	R_VRAMCNT(3) = 0x80;
	src_fill();
	DC_FlushRange(s_b, sizeof s_b);
	for (int v = 0; v < 2; v++) for (int t = 0; t < 3; t++) {     // write 0: all of CNT 0; 1: only the enable bit off, the count stays
		char key[32];
		snprintf(key, sizeof key, "cnt_%s_%d", tn[t], v);
		if (!step(key)) continue;
		Buf b = {0};
		u8 wram = REG8(0x04000247);
		if (t == 1) REG8(0x04000247) = 0;                         // all of it to the ARM9 (the ARM7's program lives in its own RAM)
		const u32 cnt = U32 | FIX << 21 | HB_N;
		int line = 20, away = 0;
		for (int r = 0; r < 3 && away < 2; r++) for (int tick = 1560; tick <= 1800 && away < 2; tick += tick >= 1590 && tick < 1620 ? 1 : tick < 1590 ? 10 : tick < 1628 ? 4 : 8) {
			Hb h = {0};
			put_word(ta[t], 0xFFFFFFFF);
			line = R_VCOUNT + 12;
			if (line > 180) line = 20;
			hb_try(line, (u32)s_a, ta[t], cnt, tick, v ? 2u << 27 | cnt : 0, &h);
			u32 x = get_word(ta[t]);
			long words = x == 0xFFFFFFFF ? 0 : x >> 24 == 0x5A && (x & 0xFFFF) < NMAX ? (long)(x & 0xFFFF) + 1 : -1;   // the last word that arrived
			if (h.len > 100000) away++;
			buf_printf(&b, "%s,%d,%d,%d,%d,%ld,%ld,%lu,%08lx,%ld\n", tn[t], v, tick, r, h.ok, (long)h.a, (long)h.b, (unsigned long)h.len, (unsigned long)h.cnt, words);
		}
		if (away == 2) buf_printf(&b, "%s,%d,-1,-1,0,0,0,0,0,0\n", tn[t], v);      // the sweep was ended
		if (t == 1) REG8(0x04000247) = wram;
		step_end(key, "d2_cnt.csv", &b);
	}
}

void part_route(void)
{
	enum { M, V, P, I };
	static const char* const pn[4] = { "main", "vram", "palette", "io" };
	static const u8 rt[7][2] = { { M, V }, { V, P }, { M, M }, { V, M }, { M, P }, { I, V }, { I, M } };
	static const u8 ns[6] = { 0, 1, 2, 4, 8, 16 };
	header("d2_route.csv", "from,to,units,stampsto,try,ok,stamp0,stamp1,stamp2,stamp3\n");
	R_VRAMCNT(3) = 0x80;
	src_fill();
	for (int k = 0; k < 7; k++) for (int o = 0; o < 2; o++) {       // o: channel 1 stores the timer in VRAM or in main RAM
		char key[32];
		snprintf(key, sizeof key, "route_%s_%s_%d", pn[rt[k][0]], pn[rt[k][1]], o);
		if (!step(key)) continue;
		Buf b = {0};
		const u32 sa[4] = { (u32)s_a, VD, 0, 0x04000104 }, da[4] = { (u32)s_b, VD + 0x1000, 0x05000000, 0 };
		vu16* st = o ? (vu16*)&s_b[NMAX] : (vu16*)(VD + 0x2000);
		for (int n = 0; n < 6; n++) for (int r = 0; r < 2; r++) {
			const u32 r0[3] = { sa[rt[k][0]], da[rt[k][1]], ns[n] ? U32 | (rt[k][0] == I ? FIX << 23 : 0) | ns[n] : 0 };
			const u32 r1[3] = { 0x04000100, (u32)st, FIX << 23 | 4 };
			u16 t0 = 0, x[4];
			for (int i = 0; i < 4; i++) st[i] = 0;
			if (o) DC_FlushRange(s_b, sizeof s_b);
			bool ok = vb_pair(r0, r1, &t0);
			if (o) DC_InvalidateRange(s_b, sizeof s_b);
			for (int i = 0; i < 4; i++) x[i] = st[i];
			buf_printf(&b, "%s,%s,%d,%s,%d,%d", pn[rt[k][0]], pn[rt[k][1]], ns[n], o ? "main" : "vram", r, ok);
			for (int i = 0; i < 4; i++) buf_printf(&b, ",%d", (int)(s16)(u16)(x[i] - t0));
			buf_printf(&b, "\n");
		}
		step_end(key, "d2_route.csv", &b);
	}
}
