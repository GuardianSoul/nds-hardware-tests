// dsunits, more questions of 2026-12-23 :
//   hb_arm        an HBlank DMA enabled after the line's HBlank has begun: does it start at once or at the next HBlank?
//   dstat_lines   DISPSTAT written in the very clock in which the hardware changes its HBlank flag
//   dstat_frames  the same for the VCOUNT match flag and the VBlank flag, and the VBlank interrupt that hangs on it
//   gx_stop       a GX FIFO DMA stopped halfway, then the same channel started again: is its count the new one or the old rest?
// Every wait is bounded. gx_stop is the ROM's last step: the only one that sends the geometry engine a broken-off list.
#include "dsunits.h"
#include <stdio.h>
#include <string.h>

#define FILE_NEW "dsunits_new.csv"
#define DSTAT REG16(0x04000004)
#ifdef HWREF_QUICK
#define FRAMES 12     // the core stores every 20 clocks: about one try in 20 meets the change; dstat_lines has 180
#else
#define FRAMES 180
#endif

// ---- hb_arm: DMA3 copies {DISPSTAT, VCOUNT} once, so the word itself says in which line it ran ----
static void hb_arm(void)
{
	static const struct { s16 line, tick; } cs[] = {
		{ 100, 1000 }, { 100, 1650 }, { 100, 1800 }, { 100, 2000 }, { 100, 2100 },   // the first: before the HBlank, the control
		{ 191, 1000 }, { 191, 1800 }, { 192, 100 } };                               // the last visible line, and VBlank
	static vu32 got[8] __attribute__((aligned(32)));
	if (!step("hb_arm")) return;
	Buf b = {0};
	for (unsigned c = 0; c < sizeof cs / sizeof cs[0]; c++) for (int r = 0; r < REPS_OR(3); r++) {
		int at;
		got[0] = ~0u;
		DC_FlushRange((void*)got, sizeof got);
		REG32(0x040000DC) = 0;
		REG32(0x040000D4) = 0x04000004;
		REG32(0x040000D8) = (u32)got;
		bool ok = store_at(cs[c].line, cs[c].tick, 0x040000DC, 1u << 31 | 2u << 27 | 1u << 26 | 1, true, &at);
		for (u32 t0 = now32(); ok && REG32(0x040000DC) >> 31;) if (now32() - t0 > 2 * FRAME_CYC) ok = false;
		REG32(0x040000DC) = 0;
		DC_InvalidateRange((void*)got, sizeof got);
		buf_printf(&b, "hb_arm_%d_%d,at%d,%d\nhb_arm_%d_%d,line%d,%ld\n", cs[c].line, cs[c].tick, r, at, cs[c].line, cs[c].tick, r,
		           ok ? (long)(got[0] >> 16) : -9L);
	}
	step_end("hb_arm", FILE_NEW, &b);
}

// ---- dstat: the stores fall on every clock around the change; none may undo it ----
// The burst over the same tick of `rows` lines from `first` on. flag: the DISPSTAT bit that changes there, set: to 1.
// c[0] lines with the flag still as before at the burst's start, c[1] those of them where it did not change
static bool dstat_lines(int first, int rows, int tick, u16 v, u16 flag, bool set, u32* c)
{
	u16 t0, pre, post;
	ArmIrqState st = armIrqLockByPsr();
	bool ok = bus_line_start(first, &t0);
	for (int r = 0; ok && r < rows; r++) {
		ok = dstat_burst((u16)(t0 + r * LINE_CYC + tick - 40), r, v, &pre, &post);
		if (!ok || ((pre & flag) != 0) == set) continue;
		c[0]++;
		if (((post & flag) != 0) != set) c[1]++;
	}
	armIrqUnlockByPsr(st);
	return ok;
}
// One frame, match = line 100: the burst over the starts of lines 100 and 101 (match flag on, off), 192 and 262 (VBlank flag
// on, off). c[2 * i], c[2 * i + 1] as above for each; c[8]: line 192 without a VBlank interrupt in IF
static bool dstat_frame(int k, u16 low, u32* c)
{
	static const struct { u16 line, flag; u8 set; } ev[4] = { { 100, 4, 1 }, { 101, 4, 0 }, { 192, 1, 1 }, { 262, 1, 0 } };
	u16 t0 = 0, pre, post, v = (u16)(100 << 8 | 8 | low);      // match interrupt off, VBlank interrupt on
	ArmIrqState st = armIrqLockByPsr();
	*(vu16*)0x04000004 = v;
	bool ok = true;
	for (int i = 0; ok && i < 4; i++) {
		if (i != 1) ok = bus_line_start(ev[i].line, &t0); else t0 += LINE_CYC;
		R_IF = 1;
		ok = ok && dstat_burst((u16)(t0 - 40), k + 5 * i, v, &pre, &post);
		if (!ok) break;
		if (i == 2 && !(R_IF & 1)) c[8]++;
		bool set = ev[i].set;
		if (((pre & ev[i].flag) != 0) == set) continue;
		c[2 * i]++;
		if (((post & ev[i].flag) != 0) != set) c[2 * i + 1]++;
	}
	armIrqUnlockByPsr(st);
	return ok;
}
static void dstat(void)
{
	static const char* const en[4] = { "match_set", "match_clear", "vblank_set", "vblank_clear" };
	u16 keep = DSTAT & 0xFFB8;
	if (step("dstat_lines")) {
		Buf b = {0};
		for (int set = 0; set < 2; set++) {                       // the HBlank flag: cleared at a line's start, set at 1,608
			u32 c[2] = {0};
			bool ok = true;
			for (int r = 0; ok && r < REPS_OR(8); r++)            // bits 0-2 written as 0 and as 1
				ok = dstat_lines(5 + r, 180, set ? 1608 : 0, (u16)(300 - 256) << 8 | 0x80 | (r & 1 ? 7 : 0), 2, set, c);
			buf_printf(&b, "dstat_hblank_%s,ok,%d\ndstat_hblank_%s,lines,%lu\ndstat_hblank_%s,lost,%lu\n", set ? "set" : "clear", ok,
			           set ? "set" : "clear", (unsigned long)c[0], set ? "set" : "clear", (unsigned long)c[1]);
		}
		DSTAT = keep;
		step_end("dstat_lines", FILE_NEW, &b);
	}
	if (step("dstat_frames")) {
		Buf b = {0};
		u32 c[9] = {0};
		int n = 0;
		while (n < FRAMES && dstat_frame(n * 7, n & 1 ? 7 : 0, c)) n++;
		DSTAT = keep;
		buf_printf(&b, "dstat_frames,frames,%d\n", n);
		for (int i = 0; i < 4; i++)
			buf_printf(&b, "dstat_%s,lines,%lu\ndstat_%s,lost,%lu\n", en[i], (unsigned long)c[2 * i], en[i], (unsigned long)c[2 * i + 1]);
		buf_printf(&b, "dstat_vblank_irq,lost,%lu\n", (unsigned long)c[8]);
		step_end("dstat_frames", FILE_NEW, &b);
	}
}

// ---- gx_stop ----
#define TRANS 1000                          // commands in the list: MTX_TRANS by (1, 0, 0) / 4096, four words each
#define DMA1CNT REG32(0x040000C4)
static u32 s_list[TRANS * 4] __attribute__((aligned(32)));
static u32 s_dst[TRANS * 4 + 8] __attribute__((aligned(32)));
static bool dma_end(void)
{
	for (u32 t0 = now32(); DMA1CNT >> 31;) if (now32() - t0 > 4 * FRAME_CYC) { DMA1CNT = 0; return false; }
	return true;
}
static bool mtx_zero(void)                  // position matrix = identity
{
	return gxp_put(0x10, 1) && gxp_put(0x15, 0) && gxp_wait_idle();
}
static s32 mtx_count(void) { return gxp_wait_idle() ? (s32)REG32(0x04000640 + 12 * 4) : -9; }   // the clip matrix's x translation
static void fifo_start(u32 words)
{
	REG32(0x040000BC) = (u32)s_list;
	REG32(0x040000C0) = 0x04000400;
	DMA1CNT = 1u << 31 | 7u << 27 | 1u << 26 | 2u << 21 | words;
}
static void gx_stop(void)
{
	static const char* const kn[3] = { "whole", "stop", "sdkstop" };   // runs to its end (control); CNT = 0; as Nintendo's MI_StopDma
	if (!step("gx_stop")) return;
	Buf b = {0};
	bool ok = true;
	for (int i = 0; i < TRANS; i++) { s_list[4 * i] = 0x1C; s_list[4 * i + 1] = 1; s_list[4 * i + 2] = s_list[4 * i + 3] = 0; }
	DC_FlushRange(s_list, sizeof s_list);
	gxp_reset_geometry();                   // projection = identity: the clip matrix is the position matrix
	for (int fifo = 0; ok && fifo < 2; fifo++) for (int k = 0; ok && k < 3; k++) for (int r = 0; ok && r < REPS_OR(2); r++) {
		char n[28];
		snprintf(n, sizeof n, "gxstop_%s_%s", kn[k], fifo ? "fifo" : "copy");
		s32 moved = -9, second = -9;
		u32 level = 0;
		ok = mtx_zero();
		if (ok) {
			ArmIrqState st = armIrqLockByPsr();
			fifo_start(TRANS * 4);
			if (k) {                        // two chunks of 112 words go out at once, the next waits for a half empty FIFO
				for (int i = 0; i < 16; i++) asm volatile("mov r0, r0");
				if (k == 1) DMA1CNT = 0;
				else { REG16(0x040000C6) &= (u16)~0x3A00; REG16(0x040000C6) &= (u16)~0x8000; }
				level = GXSTAT_LEVEL(R_GXSTAT);
			}
			armIrqUnlockByPsr(st);
			ok = dma_end();
			for (int i = 0; ok && i < 3; i++) {   // parameters still missing, if it ended inside a command; else NOPs
				for (u32 t0 = now32(); GXSTAT_LEVEL(R_GXSTAT) > 200;) if (now32() - t0 > FRAME_CYC) { ok = false; break; }
				if (ok) R_GXFIFO = 0;
			}
			if (ok) moved = mtx_count();
			ok = ok && moved >= 0;
		}
		if (ok && !fifo) {                  // the same channel, at once, 16 words
			memset(s_dst, 0, sizeof s_dst);
			DC_FlushRange(s_dst, sizeof s_dst);
			REG32(0x040000BC) = (u32)&s_list[1];
			REG32(0x040000C0) = (u32)s_dst;
			DMA1CNT = 1u << 31 | 1u << 26 | 2u << 23 | 16;
			ok = dma_end();
			DC_InvalidateRange(s_dst, sizeof s_dst);
			second = 0;
			for (unsigned i = 0; i < sizeof s_dst / 4; i++) second += s_dst[i] == 1;
		} else if (ok) {                    // the same channel, GX FIFO again, 40 commands
			ok = mtx_zero();
			if (ok) { fifo_start(160); ok = dma_end(); }
			if (ok) second = mtx_count();
		}
		buf_printf(&b, "%s,ok%d,%d\n%s,commands%d,%ld\n%s,level%d,%lu\n%s,second%d,%ld\n", n, r, ok, n, r, (long)moved,
		           n, r, (unsigned long)level, n, r, (long)second);
	}
	DMA1CNT = 0;
	step_end("gx_stop", FILE_NEW, &b);
}

void part_new2(void) { hb_arm(); dstat(); }
void part_gxstop(void) { gx_stop(); }
