// dstrip3, R445's rest: CNT = 0 stored in the 4 cycles around an HBlank DMA's start runs the 64 units as 16 bits, by their time. dstrip2 read the
// target's one word only. Here the 288 bytes around it are read: 64 halfwords in a row would be 128 bytes from the target on.
//   val 0  all of CNT 0                 val 1  0 but for the 32-bit flag: if width and addresses come from the new CNT, 64 words in a row
#include "d3.h"
#include <stdio.h>
#define VD 0x06860000u
#define U32 (1u << 26)
#define FIX 2u
#define NW 72                                               // words that are read, from 4 before the target on
#define MARK 0xE7E7E7E7u
static u32 s_a[256] __attribute__((aligned(32))), s_fill[NW + 8] __attribute__((aligned(32))), s_r[NW] __attribute__((aligned(32)));
static u32 s_t[NW + 24] __attribute__((aligned(32)));
void part_cnt(void)
{
	static const char* const tn[3] = { "main", "wram", "vram" };
	const u32 ta[3] = { (u32)&s_t[8], 0x03000020, VD + 32 };     // the target; the block starts 16 bytes before it
	header("d3_cnt.csv", "target,val,tick,try,ok,after,took,changed,block\n");
	R_VRAMCNT(3) = 0x80;
	for (u32 i = 0; i < 256; i++) s_a[i] = (0x8001u + 2 * i) << 16 | (0x8000u + 2 * i);      // halfword i of the source is 0x8000 + i
	for (int i = 0; i < NW; i++) s_fill[i] = MARK;
	DC_FlushRange(s_a, sizeof s_a); DC_FlushRange(s_fill, sizeof s_fill); DC_FlushRange(s_t, sizeof s_t);
	for (int v = 0; v < 2; v++) for (int t = 0; t < 3; t++) {
		char key[32];
		snprintf(key, sizeof key, "cnt_%s_%d", tn[t], v);
		if (!step(key)) continue;
		Buf b = {0};
		u8 wram = REG8(0x04000247);
		if (t == 1) REG8(0x04000247) = 0;
		int away = 0;
		for (int r = 0; r < 4 && away < 2; r++) for (int tick = 1588; tick < 1600 && away < 2; tick++) {
			Hb h = {0};
			dma_time(3, (u32)s_fill, ta[t] - 16, U32 | NW);
			int line = R_VCOUNT + 12;
			if (line > 180) line = 20;
			hb_try(line, (u32)s_a, ta[t], U32 | FIX << 21 | 64, tick, v ? U32 : 0, &h);
			DC_FlushRange(s_r, sizeof s_r);
			dma_time(3, ta[t] - 16, (u32)s_r, U32 | NW);
			DC_InvalidateRange(s_r, sizeof s_r);
			int ch = 0;
			for (int i = 0; i < 2 * NW; i++) ch += ((u16*)s_r)[i] != (u16)MARK;
			if (h.len > 100000) away++;
			buf_printf(&b, "%s,%d,%d,%d,%d,%ld,%lu,%d,", tn[t], v, tick, r, h.ok, (long)h.b, (unsigned long)h.len, ch);
			// the changed halfwords as runs: offset from the target in bytes : source halfword of the first, and how many count up from it
			for (int i = 0; i < 2 * NW;) {
				u16 x = ((u16*)s_r)[i];
				if (x == (u16)MARK) { i++; continue; }
				int n = 1;
				while (i + n < 2 * NW && ((u16*)s_r)[i + n] == (u16)(x + n)) n++;
				buf_printf(&b, "%d:%d*%d ", 2 * i - 16, (int)x - 0x8000, n);
				i += n;
			}
			buf_printf(&b, "\n");
		}
		if (t == 1) REG8(0x04000247) = wram;
		step_end(key, "d3_cnt.csv", &b);
	}
}
