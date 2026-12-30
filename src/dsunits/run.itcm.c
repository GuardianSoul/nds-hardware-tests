// dsunits: the timed loops, in ITCM (no bus fetches of their own), interrupts off, every wait bounded.
#include "dsunits.h"

u32 g_itcm_timeouts ITCM_DATA;

// ---- ARM9 stores to one I/O address, `nops` single-cycle NOPs between them ----
#define STRS(N, K) static u32 __attribute__((noinline)) str_##N##_##K(vu32* p, u32 v) { \
	u32 t0 = now32(); \
	asm volatile(".rept " #N "\n str %1, [%0]\n .rept " #K "\n mov r0, r0\n .endr\n .endr" :: "r"(p), "r"(v) : "memory"); \
	return now32() - t0; }
#define STRP(K) STRS(8, K) STRS(40, K)
STRP(0) STRP(1) STRP(2) STRP(4) STRP(8) STRP(16)
typedef u32 (*StrFn)(vu32*, u32);
static StrFn s_str[6][2] ITCM_DATA = {
	{ str_8_0, str_40_0 }, { str_8_1, str_40_1 }, { str_8_2, str_40_2 },
	{ str_8_4, str_40_4 }, { str_8_8, str_40_8 }, { str_8_16, str_40_16 } };
static bool gx_empty(void)
{
	for (u32 i = 0; i < 2000000; i++) {
		u32 s = R_GXSTAT;
		if (!(s & GXSTAT_BUSY) && GXSTAT_LEVEL(s) == 0) return true;
	}
	g_itcm_timeouts++;
	return false;
}
// port 0: MTX_MODE's command port; 1: GXFIFO, NOP words; 2: BG0HOFS/VOFS (control). ~0 on a timeout.
// At most 40 entries go into an empty 256-entry FIFO, so no store can meet a full one.
u32 bus_str(int port, int nopi, int n40)
{
	static u32 addr[3] ITCM_DATA = { 0x04000440, 0x04000400, 0x04000010 };
	ArmIrqState st = armIrqLockByPsr();
	u32 t = ~0u;
	if (gx_empty()) {
		s_str[nopi][n40]((vu32*)addr[port], port == 0 ? 2 : 0);   // first pass: fills nothing, warms nothing (ITCM)
		if (gx_empty()) t = s_str[nopi][n40]((vu32*)addr[port], port == 0 ? 2 : 0);
	}
	gx_empty();
	armIrqUnlockByPsr(st);
	return t;
}

// ---- one immediate DMA: start to its enable bit clear, system cycles; ~0 on a timeout ----
u32 bus_dma(int ch, u32 sad, u32 dad, u32 cnt)
{
	vu32* d = (vu32*)(0x040000B0 + 12 * ch);
	ArmIrqState st = armIrqLockByPsr();
	d[2] = 0; d[0] = sad; d[1] = dad;
	u32 i = 0, t0 = now32();
	d[2] = cnt | (1u << 31);
	while ((d[2] >> 31) && ++i < 1000000) {}
	u32 t = now32() - t0;
	if (i >= 1000000) { d[2] = 0; g_itcm_timeouts++; t = ~0u; }
	armIrqUnlockByPsr(st);
	return t;
}

// ---- a DMA3 that stores TM0 into dst: its own start time. *before is TM0 read just before the start ----
void bus_dma_stamp(u32 cnt, u32 dst, u16* before)
{
	vu32* d = (vu32*)0x040000D4;
	ArmIrqState st = armIrqLockByPsr();
	d[2] = 0; d[0] = 0x04000100; d[1] = dst;
	u32 b, i = 0;
	asm volatile("ldrh %0, [%1]\n str %2, [%3, #8]" : "=&r"(b) : "r"(0x04000100), "r"(cnt | (1u << 31)), "r"(d) : "memory");
	while ((d[2] >> 31) && ++i < 1000000) {}
	if (i >= 1000000) { d[2] = 0; g_itcm_timeouts++; }
	armIrqUnlockByPsr(st);
	*before = (u16)b;
}

// ---- TM0 just after VCOUNT becomes `line` ----
bool bus_vcount_edge(int line, u16* tm0)
{
	int prev = line ? line - 1 : 262;
	u32 i = 0, j = 0;
	while (R_VCOUNT != prev) if (++i > 4000000) { g_itcm_timeouts++; return false; }
	while (R_VCOUNT == prev) if (++j > 100000) { g_itcm_timeouts++; return false; }
	*tm0 = R_TM0;
	return true;
}

// ---- TM0 at the start of `line` (VCOUNT's change), from the eight lines before it: the earliest of eight polls,
// so the polling loop's own period drops out. Returns during line - 1. ----
bool bus_line_start(int line, u16* tm0)
{
	u16 best = 0, t;
	for (int k = 0; k < 8; k++) {
		if (!bus_vcount_edge((line + 263 - 8 + k) % 263, &t)) return false;
		t += (u16)((8 - k) * LINE_CYC);
		if (!k || (s16)(u16)(t - best) < 0) best = t;
	}
	*tm0 = best;
	return true;
}

// ---- divider / square root: is it still busy k NOPs (67 MHz clocks) after the store that starts it? ----
// The operands are in place; storing the low denominator (or the square root's low parameter) again starts it.
u32 __attribute__((noinline)) math_ready(int sq, int k)
{
	vu32* start = (vu32*)(sq ? 0x040002B8 : 0x04000298);
	vu16* cnt = (vu16*)(sq ? 0x040002B0 : 0x04000280);
	u32 v = *start, r;
	for (u32 i = 0; (*cnt & 0x8000) && i < 100000; i++) {}
	ArmIrqState st = armIrqLockByPsr();
	asm volatile(
		"rsb r1, %4, #160\n"
		"str %1, [%2]\n"
		"add pc, pc, r1, lsl #2\n"
		"mov r0, r0\n"
		".rept 160\n mov r0, r0\n .endr\n"
		"ldrh %0, [%3]\n"
		: "=&r"(r) : "r"(v), "r"(start), "r"(cnt), "r"(k) : "r1", "memory", "cc");
	armIrqUnlockByPsr(st);
	return r & 0x8000;
}

// ---- when does the capture unit store a word? polls it from the start of the line before ----
bool cap_poll(vu32* word, u32 sentinel, int line, int gap, u16* t_edge, u16* t_seen)
{
	ArmIrqState st = armIrqLockByPsr();
	bool ok = bus_line_start(line, t_edge);
	u32 i = 0;
	u16 t = R_TM0;
	while (ok && *word == sentinel) {                       // up to 26 lines after t_edge (TM0 wraps after 30)
		if ((u16)(R_TM0 - *t_edge + 2 * LINE_CYC) > 28 * LINE_CYC) ok = false;   // t_edge is up to a line ahead at first
		if (++i > 20000) ok = false;
		while (gap && (u16)(R_TM0 - t) < gap) {}            // bounded: TM0 runs
		t = R_TM0;
	}
	*t_seen = R_TM0;
	armIrqUnlockByPsr(st);
	return ok;
}

// ---- when does the display read a VRAM row? For each row r the CPU stores `val` at pixel x of that row at
// (start of line r) + d0 + step * (r - first) system cycles (d0 may be negative: during the line before). ----
bool srcb_sweep(vu16* row0, int x, u16 val, int first, int rows, int d0, int stp, u16* t0)
{
	ArmIrqState st = armIrqLockByPsr();
	bool ok = bus_line_start(first - 3, t0);
	u32 when = *t0 + 3 * LINE_CYC + d0;          // compared modulo 65,536
	vu16* p = row0 + first * 256 + x;
	for (int r = 0; ok && r < rows; r++) {
		u32 i = 0;
		while ((s16)((u16)R_TM0 - (u16)when) < 0) if (++i > 20000) { ok = false; g_itcm_timeouts++; break; }
		*p = val;
		p += 256;
		when += LINE_CYC + stp;
	}
	armIrqUnlockByPsr(st);
	return ok;
}

// ---- one store `tick` system cycles into `line`. *at: the tick read just before it ----
static bool until(u16 when)
{
	u32 i = 0;
	while ((s16)((u16)R_TM0 - when) < 0) if (++i > 20000) { g_itcm_timeouts++; return false; }
	return true;
}
bool store_at(int line, int tick, u32 addr, u32 val, bool w32, int* at)
{
	u16 t0, t = 0;
	ArmIrqState st = armIrqLockByPsr();
	bool ok = bus_line_start(line, &t0) && until((u16)(t0 + tick));
	if (ok) {
		t = R_TM0;
		if (w32) *(vu32*)addr = val; else *(vu16*)addr = (u16)val;
	}
	armIrqUnlockByPsr(st);
	*at = (s16)(u16)(t - t0);
	return ok;
}
// ---- one DMA3 started `tick` system cycles into `line`: its length, ~0 on a timeout ----
u32 dma_at(int line, int tick, u32 sad, u32 dad, u32 cnt)
{
	u16 t0;
	ArmIrqState st = armIrqLockByPsr();
	u32 t = bus_line_start(line, &t0) && until((u16)(t0 + tick)) ? bus_dma(3, sad, dad, cnt) : ~0u;
	armIrqUnlockByPsr(st);
	return t;
}

// ---- 24 halfword stores of `v` to DISPSTAT, back to back, from `when` on (+ k CPU clocks, 0-15): the flags just before
// them and 330 system cycles after `when` (the stores last about 100 on the DS, 240 on the core) ----
bool dstat_burst(u16 when, int k, u16 v, u16* pre, u16* post)
{
	vu16* p = (vu16*)0x04000004;
	if (!until(when)) return false;
	*pre = *p;
	asm volatile(
		"add pc, pc, %2, lsl #2\n"
		"mov r0, r0\n"
		".rept 16\n mov r0, r0\n .endr\n"
		".rept 24\n strh %1, [%0]\n .endr\n"
		:: "r"(p), "r"(v), "r"(16 - (k & 15)) : "memory");
	bool ok = until((u16)(when + 330));
	*post = *p;
	return ok;
}
