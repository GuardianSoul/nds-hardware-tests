// dstrip3, one question: what does a read of the vector matrix (0x04000680, 9 words) cost the ARM9 while the geometry
// engine rests? R397 has the clip matrix: 4 cycles for a word, 30 for two LDM8 with their STM8. Both are here again, as the check.
#include "d3.h"
void part_mrd(void)
{
	static const struct { const char* n; u8 k; u32 a; } cs[] = { { "nop", 1, 0 }, { "timer_ldr", 2, 0x04000100 }, { "clip_ldr", 2, 0x04000640 }, { "clip_ldr5", 2, 0x04000654 },
		{ "vec_ldr", 2, 0x04000680 }, { "vec_ldr8", 2, 0x040006A0 }, { "clip_ldm8", 3, 0x04000640 }, { "vec_ldm8", 3, 0x04000680 }, { "clip_16_stm", 4, 0x04000640 },
		{ "vec_9", 5, 0x04000680 }, { "vec_9_stm", 6, 0x04000680 } };
	static const u32 rot[9] = { 0xDDB, 0x800, 0x111, (u32)-0x800, 0xDDB, 0x222, 0x333, 0x444, 0x1000 };
	header("d3_mrd.csv", "read,idle,wrong,clocks100_min,clocks100_max\n");
	if (!step("mrd")) return;
	Buf b = {0};
	gxp_reset_geometry();
	gxp_put(0x10, 2); gxp_put(0x15, 0);                      // position and vector matrix: both get the matrix below
	for (int i = 0; i < 9; i++) gxp_put(0x1A, rot[i]);
	bool idle = gxp_wait_idle();
	int wrong = 0;
	for (int i = 0; i < 9; i++) wrong += REG32(0x04000680 + 4 * i) != rot[i];
	for (unsigned i = 0; i < sizeof cs / sizeof cs[0]; i++) {
		s32 mn = 0x7FFFFFFF, mx = 0;
		for (int r = 0; r < 8; r++) {
			s32 none = (s32)(mrd_time(0, 0, 12) - mrd_time(0, 0, 4));
			s32 t = (s32)(mrd_time(cs[i].k, cs[i].a, 12) - mrd_time(cs[i].k, cs[i].a, 4)) - none;
			t = t * 200 / (8 * 32);                             // CPU clocks (two a cycle) of one body, times 100
			if (r && t < mn) mn = t;                            // the first try warms up
			if (r && t > mx) mx = t;
		}
		buf_printf(&b, "%s,%d,%d,%ld,%ld\n", cs[i].n, idle, wrong, (long)mn, (long)mx);
	}
	gxp_reset_geometry();
	step_end("mrd", "d3_mrd.csv", &b);
}
