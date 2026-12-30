// dsunits: DMA3 and ARM9 cache misses while the ARM7 uses main RAM (2026-12-23). Known from the DS: the ARM7 loading without a pause
// keeps the ARM9's line fills out (run 30); a DMA beside the ARM7 was never measured, nor an ARM7 with a game's gaps.
// The ARM7 (arm7.c, load) runs one of four loops for `len` cycles by its own timer; meanwhile the ARM9 repeats one kernel from ITCM.
// Both priorities of EXMEMCNT bit 15 (0 ARM9, 1 ARM7: what Nintendo's SDK sets). Rows per case, `a7ld_<mode>_p<priority>_<kernel>`:
//   ok, reps (whole kernels inside the traffic), min / max / avg cycles, first (the only value when the ARM7 keeps the ARM9 out),
//   units, acc7 and cyc7 (the ARM7's accesses and time: its own slowdown against the kernel "none").
// Control: the mode idle (ARM7 in WRAM) must give the known costs. No wait without a limit: the ARM7 stops by its timer.
#include "dsunits.h"
#include "a7.h"
#include "a7load.h"
#include <stdio.h>
#include <string.h>

#define FILE_NEW "dsunits_new.csv"
#ifdef HWREF_QUICK
#define LEN 60000u
#else
#define LEN 400000u
#endif
static u32 s_a[4096] __attribute__((aligned(32))), s_b[2048] __attribute__((aligned(32)));
static u32 s_ready[8] __attribute__((aligned(32))), s_word[8] __attribute__((aligned(32)));   // the ARM7's word: a line of its own
#define LK_VRAM 0x06860000u
#define W32 (1u << 26)
static const struct { const char* n; u8 kind, src, dst; u16 units; u32 cnt; } s_k[] = {   // src, dst: 0 main, 1 VRAM D, 2 GX FIFO
	{ "none",      LK_NONE, 0, 0, 1,    0 },
	{ "to_vram32", LK_DMA,  0, 1, 1024, W32 },
	{ "miss",      LK_MISS, 0, 0, 512,  0 },
	{ "to_vram16", LK_DMA,  0, 1, 1024, 0 },
	{ "to_main32", LK_DMA,  0, 0, 1024, W32 },
	{ "from_vram32", LK_DMA, 1, 0, 1024, W32 },
	{ "gxfifo",    LK_DMA,  0, 2, 1008, W32 | 7u << 27 | 2u << 21 } };   // words of NOPs, in 9 blocks of 112
#ifdef HWREF_QUICK
#define NK 3
#define P0 1
#else
#define NK (int)(sizeof s_k / sizeof s_k[0])
#define P0 0
#endif

static bool one(const char* mode, int m, int prio, int k, Buf* b)
{
	A7LdRes o = { .min = ~0u };
	A7Block* a = a7_block();
	DC_FlushRange(s_b, sizeof s_b);
	s_ready[0] = 0;
	DC_FlushRange(s_ready, sizeof s_ready);
	DC_InvalidateRange(s_ready, sizeof s_ready);
	a->u.v[0] = (s32)(u32)s_ready; a->u.v[1] = m; a->u.v[2] = (s32)LEN; a->u.v[3] = (s32)(u32)s_word;
	u16 keep = REG16(0x04000204);
	REG16(0x04000204) = (u16)((keep & 0x7FFF) | prio << 15);
	a7_send(A7U_LOAD, 4);
	a7ld_run(s_k[k].kind, s_ready, LEN, s_k[k].src ? LK_VRAM : (u32)s_a,
	         s_k[k].dst == 2 ? 0x04000400u : s_k[k].dst ? LK_VRAM : (u32)s_b, s_k[k].kind == LK_DMA ? s_k[k].cnt | s_k[k].units : 0, &o);
	bool ans = a7_wait(33513982u);                          // no answer: the stock ARM7, or stuck; then no further case is tried
	REG16(0x04000204) = keep;
	DC_InvalidateRange(s_b, sizeof s_b);
#ifdef A7LD_CHECK
	buf_printf(b, "a7chk_%s_p%d_%s,before,%lu\na7chk_%s_p%d_%s,during,%lu\na7chk_%s_p%d_%s,over,%lu\n", mode, prio, s_k[k].n, (unsigned long)o.marks[0],
	           mode, prio, s_k[k].n, (unsigned long)o.marks[1], mode, prio, s_k[k].n, (unsigned long)o.marks[2]);
#endif
	bool ok = ans && o.ready && !o.bad && a->n == 2;
	char n[40]; snprintf(n, sizeof n, "a7ld_%s_p%d_%s", mode, prio, s_k[k].n);
	buf_printf(b, "%s,ok,%d\n%s,units,%d\n%s,reps,%lu\n%s,min,%lu\n%s,max,%lu\n%s,avg,%lu\n%s,first,%lu\n%s,acc7,%ld\n%s,cyc7,%ld\n", n, ok,
	           n, s_k[k].units, n, (unsigned long)o.reps, n, (unsigned long)(o.reps ? o.min : 0), n, (unsigned long)o.max,
	           n, (unsigned long)(o.reps ? o.sum / o.reps : 0), n, (unsigned long)o.first, n, (long)(ok ? a->u.v[0] : 0), n, (long)(ok ? a->u.v[1] : 0));
	return ok;
}
void part_a7load(void)
{
	static const char* const mn[A7LD_MODES] = { "idle", "spaced", "code", "back" };
	memset(s_a, 0, sizeof s_a);                             // zeros: NOPs for the GX FIFO
	DC_FlushRange(s_a, sizeof s_a);
	DC_FlushRange(s_word, sizeof s_word);
	R_VRAMCNT(3) = 0x80;
	hw_csv_header(FILE_NEW, "case,index,value\n");
	bool ok = gxp_wait_idle();                              // else the FIFO kernel would only time out
	for (int m = 0; ok && m < A7LD_MODES; m++) {
		char key[16]; snprintf(key, sizeof key, "a7ld_%s", mn[m]);
		if (!step(key)) continue;
		Buf b = {0};
		for (int p = P0; ok && p < 2; p++) for (int k = 0; ok && k < NK; k++) ok = one(mn[m], m, p, k, &b);
		step_end(key, FILE_NEW, &b);
	}
}
