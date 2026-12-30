// dstrip, the last part: what stands still while the ARM7 sleeps (HALTCNT C0h). The DS's clock wakes it: its interrupt once a second is
// first seen three times awake; without it there is no sleep. The sleep begins right behind one interrupt; the next one awake
// shows what the timers missed. Both CPUs' timers, a loop of the ARM9 and the video lines say what moved on with it. A key or the lid wakes it too.
// The DS: all of them stand still. What woke it is open: the request bit was already gone.
#include "trip.h"
#include "sleep.h"
#include "../common/mpu_map.h"
#include <stdio.h>
#include <string.h>

static u32 s_page[1024] __attribute__((aligned(4096)));
void part_sleep(void)
{
	header("trip_sleep.csv", "what,value\n");
	if (!step("sleep")) return;
	Buf b = {0};
	HwUncachedMap map;
	SlPage* g = (SlPage*)((u32)s_page + 0x00400000);
	DC_FlushAll();
	if (!hw_uncached_begin(&map, (u32)g, CP15_PU_4K)) return;
	memset((void*)g, 0, sizeof *g);
	g->magic = SL_MAGIC;
	iprintf("the clock, then a sleep of\nabout a second: the screens\ngo dark and come back.\n");
	pxiSend(PxiChannel_User0, (u32)g);
	u32 t0 = now32(), loops = 0, frames = 0, t9in = 0, t9out = 0, gap = 0, l0 = 0, l1 = 0, f0 = 0, f1 = 0;
	bool ok = true;
	while (g->phase == SL_EDGES) if (now32() - t0 > 9 * SEC) { ok = false; break; }
	if (ok && g->phase == SL_READY) {
		swiWaitForVBlank();
		ArmIrqState st = armIrqLockByPsr();
		u16 pw = R_POWCNT1;
		R_POWCNT1 = pw & ~1;                             // the LCDs off before their clock stops, as every game does
		g->go = 1;
		u32 last = now32(), vc = R_VCOUNT;
		t0 = last;
		for (;; loops++) {
			u32 ph = g->phase, t = now32(), v = R_VCOUNT;
			if (t - last > gap) gap = t - last;
			last = t;
			if (v < vc) frames++;
			vc = v;
			if (ph >= SL_IN && !t9in) { t9in = t; l0 = loops; f0 = frames; }
			if (ph >= SL_OUT && !t9out) { t9out = t; l1 = loops; f1 = frames; R_POWCNT1 = pw; }
			if (ph == SL_END) break;
			if (t - t0 > 12 * SEC) { ok = false; break; }
		}
		R_POWCNT1 = pw;
		armIrqUnlockByPsr(st);
	}
	const u32 v[] = { ok, g->ok, g->edge[1] - g->edge[0], g->edge[2] - g->edge[1], g->edge[3] - g->edge[2], g->t_out - g->t_in, g->t_next - g->t_out,
		t9out - t9in, l1 - l0, f1 - f0, gap, g->ifl, g->rtc0, g->rtc1, g->vc_in, g->vc_out, g->regs[0], g->regs[1], g->regs[2], g->regs[3] };
	static const char* const n[] = { "arm9_ok", "arm7_ok", "awake1", "awake2", "awake3", "arm7_asleep", "arm7_after", "arm9_asleep", "arm9_loops",
		"frames", "arm9_gap", "woken_by", "rtc_before", "rtc_after", "vcount_in", "vcount_out", "rcnt", "rtc_status2", "pmic", "keycnt" };
	for (unsigned i = 0; i < sizeof v / sizeof v[0]; i++) buf_printf(&b, "%s,%lu\n", n[i], (unsigned long)v[i]);
	hw_uncached_end(&map);
	iprintf("asleep: ARM7 %lu ms, ARM9 %lu ms\n", (unsigned long)(v[5] / 33514), (unsigned long)(v[7] / 33514));
	step_end("sleep", "trip_sleep.csv", &b);
}
