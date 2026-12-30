// dsunits v1 : one batch of the unit questions that had no DS value, the same file on the DS and on the Pocket.
//   bus.c    overlapping VRAM banks, byte writes, empty slot 2; divider / square root ready time; DMA3 fills;
//            DMA start times (at once, HBlank, VBlank, HBlank under a long DMA3); ARM9 stores to the GX ports
//   disp.c   capture write and source-B read time per pixel, same-bank blend, HBlank DMA into a shown bitmap row;
//            48 random static engine A scenes
//   gx.c     sustained cost of 67 geometry operations in long DMA lists
//   snd.c    sound under back-to-back DMA3; ARM9 kernels under 0 / 16 channels
//   latch.c  the line that shows a store to OAM, OBJ texels, OBJ palette, BG2X / BG2Y; DMA3 while VRAM is displayed
//   objw.c   OBJ work per line: the limit with DISPCNT bit 23 = 1, the cost of rotated OBJs
//   a7.c     (with arm7.c, this ROM's ARM7) SPI byte time, interrupt entry, the capture unit's add / 8-bit / hold rules
//   cmo.c    (with cmo.itcm.c) ARM9 clocks of the cache maintenance operations by line state
//   new.c    (2026-12-23) SWAP_BUFFERS' sort bit, VCOUNT matches on neighboring lines, the SWP lock between the CPUs
//   new2.c   (2026-12-23) HBlank DMA enabled in the HBlank, DISPSTAT written as its flags change, a stopped GX FIFO DMA
//   a7load.c (2026-12-23, with a7load.itcm.c, arm7.c) DMA3 and ARM9 cache misses while the ARM7 uses main RAM
//   gxbusy.c GXSTAT busy inside an unfinished polygon (last: it can leave the geometry engine stuck)
// Hang-safe: every wait is bounded, no CPU store meets a full GX FIFO, every case is a journal step (a rerun after a
// hang goes on with the next one) and its rows are written before the next case starts; the riskiest case is last.
#include "dsunits.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

u32 g_seed = 1;
u32 rnd(void) { u32 x = g_seed; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return g_seed = x; }
u16 crc16(const void* d, u32 n, u16 crc)
{
	static u16 t[256];
	if (!t[1]) for (u32 i = 0; i < 256; i++) { u16 c = (u16)(i << 8); for (int k = 0; k < 8; k++) c = (u16)((c << 1) ^ (c & 0x8000 ? 0x1021 : 0)); t[i] = c; }
	const u8* p = d;
	while (n--) crc = (u16)((crc << 8) ^ t[(crc >> 8) ^ *p++]);
	return crc;
}
s32 slope_x100(u32 t1, u32 t2, u32 n1, u32 n2)
{
	if (t1 == ~0u || t2 == ~0u) return -1;
	s64 num = (s64)(s32)(t2 - t1) * 100, den = (s64)(n2 - n1);
	return (s32)((num >= 0 ? num + den / 2 : num - den / 2) / den);
}
static int s_ran, s_skipped;
bool step(const char* key)
{
#if defined HWREF_QUICK && !defined DSUNITS_NEW
	static const char* const q[] = { "overlap", "bytewrite", "math", "dma_main_inc_vram_d", "dma_main_inc_main", "dma_main_fix_vram_d",
		"dmastart_now", "gxstr_port440", "gxstr_bg0hofs", "cap_write", "cap_write_slow", "cap_feedback", "r2d_00", "r2d_15", "r2d_30",
		"tri_v16", "tri_v10_nrm1l", "clip_x1", "mul43_tri", "lat_oam127", "a7_spi", "a7_irq", "gxb_tri", "objw_control", "mid_hofs_0_64" };
	bool on = false;
	for (unsigned i = 0; i < sizeof q / sizeof q[0]; i++) if (!strcmp(q[i], key)) on = true;
	if (!on) return false;
#endif
#ifdef DSUNITS_NEW   // dsnew.nds: only what no DS run has yet
	static const char* const nw[] = { "cmo_ctrl", "cmo_flush", "cmo_clean", "cmo_inval", "cmo_setway", "cmo_icache", "cmo_drain", "cmo_loop",
		"vcm_chain", "vcm_live", "hb_arm", "dstat_lines", "dstat_frames", "gx_stop", "a7ld_idle", "a7ld_spaced", "a7ld_code", "a7ld_back",
#ifndef HWREF_QUICK      // the core's run (dsnewq.nds) leaves out sound, the sort (its own proof) and the lock (swplock.nds)
		"sstop", "new_sort", "new_swp"
#endif
	};
	bool isnew = false;
	for (unsigned i = 0; i < sizeof nw / sizeof nw[0]; i++) if (!strcmp(nw[i], key)) isnew = true;
	if (!isnew) return false;
#endif
	if (!hw_step_begin(STEPS, key)) { s_skipped++; return false; }
	iprintf("\x1b[4;0H%3d %-26s", ++s_ran, key);
	return true;
}
void step_end(const char* key, const char* file, Buf* row) { buf_append(row, file); hw_step_done(STEPS, key); }

int main(void)
{
	hw_init(VERSION " - unit questions");
	gxp_console_on_h();
	iprintf(VERSION " - unit questions\n%s\n", hw_save_ok ? "results to the save" : hw_fat_ok ? "SD: OK" : "SD: FAILED");
	videoSetMode(MODE_0_2D);
	R_POWCNT1 |= 1u << 15;               // engine A (the pictures) on the top screen
	u32 t0 = now32();
	static const struct { const char* n; void (*f)(void); } parts[] = {
		{ "1/12 bus and math", part_bus }, { "2/12 capture", part_disp }, { "3/12 2D scenes", part_rand2d },
		{ "4/12 geometry", part_gx }, { "5/12 sound", part_snd }, { "6/12 2D latches", part_latch },
		{ "7/12 OBJ work", part_objw },
		{ "8/12 ARM7", part_a7 }, { "9/12 cache ops", part_cmo },
#ifdef DSUNITS_SWP   // swplock.nds: the SWP lock alone
		{ "SWP lock", part_swp },
#else
		{ "10/12 new 12-23", part_new },
#endif
		{ "11/12 quad strips", part_gx_risky },
		{ "12/12 open polygons", part_gxbusy } };
	Buf info = {0};
#ifdef DSUNITS_NEW
	const u32 run = 1u << 7 | 1u << 8 | 1u << 9;      // ARM7, cache ops, new
#elif defined DSUNITS_SWP
	const u32 run = 1u << 9;
#endif
	buf_printf(&info, "%s\nbuilt %s %s\n", VERSION, __DATE__, __TIME__);
	for (unsigned i = 0; i < sizeof parts / sizeof parts[0]; i++) {
#ifdef DSUNITS_ONLY
		if (!(DSUNITS_ONLY & (1 << i))) continue;   // development builds: chosen parts only
#endif
#if defined DSUNITS_NEW || defined DSUNITS_SWP
		if (!(run >> i & 1)) continue;
#endif
		iprintf("\x1b[%d;0H%-18s ...", 8 + i, parts[i].n);
		u32 t = now32();
		parts[i].f();
		t = (now32() - t) / 33514;
		iprintf("\x1b[%d;0H%-18s %lu ms", 8 + i, parts[i].n, (unsigned long)t);
		buf_printf(&info, "part %s: %lu ms\n", parts[i].n, (unsigned long)t);
	}
	buf_printf(&info, "cases measured this launch %d, skipped %d; itcm_timeouts %lu gx_timeouts %lu; %lu ms\n"
	           "times are system cycles (33.514 MHz) unless a column says NOPs (67 MHz)\n", s_ran, s_skipped,
	           (unsigned long)g_itcm_timeouts, (unsigned long)gxp_timeouts, (unsigned long)((now32() - t0) / 33514));
	buf_append(&info, "dsunits_info.txt");
#if defined DSUNITS_ONLY || defined HWREF_QUICK   // development builds: the core sims' "finished" mark (tb_ds_pocket +stop_done)
	REG32(0x023F0000) = 0x52545344; REG32(0x023F0004) = 0; REG32(0x023F000C) = 1;
	DC_FlushAll();
#endif
	iprintf("\x1b[19;0H%d cases, %d skipped", s_ran, s_skipped);
	hw_done();
}
