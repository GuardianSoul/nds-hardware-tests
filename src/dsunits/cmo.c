// dsunits, cache maintenance: ARM9 clocks of one CP15 cache operation by the state of its line (arm9-mem, 2026-12-22;
// before, only the function was known). Each kernel is a straight run of N bodies in the I-cache, a body being the MCR and an
// ADD to the next line; the cost is the difference of two lengths, so the call and the timer reads drop out.
// Controls: the same body with a NOP for the MCR (2.00 expected), and loads / calls of the lines, which show that the
// lines were present or absent as named.
#include "dsunits.h"
#include "cmo.h"
#include <string.h>

#define RUN(NAME, N, OP) __attribute__((target("arm"), naked, noinline, aligned(32))) static void NAME##_##N(u32 arg, u32 n) \
	{ asm volatile(".rept " #N "\n " OP "\n .endr\n bx lr"); }
#define RUNS(NAME, OP) RUN(NAME, 8, OP) RUN(NAME, 16, OP) RUN(NAME, 32, OP) RUN(NAME, 64, OP) \
	static const CmoFn NAME[4] = { NAME##_8, NAME##_16, NAME##_32, NAME##_64 };
#define NEXT "\n add r0, r0, #32"
RUNS(k_nop,   "mov r1, r1" NEXT)
RUNS(k_ldr,   "ldr r1, [r0]" NEXT)
RUNS(k_flush, "mcr p15, 0, r0, c7, c14, 1" NEXT)
RUNS(k_clean, "mcr p15, 0, r0, c7, c10, 1" NEXT)
RUNS(k_inval, "mcr p15, 0, r0, c7, c6, 1" NEXT)
RUNS(k_setway,"mcr p15, 0, r0, c7, c14, 2" NEXT)
RUNS(k_icinv, "mcr p15, 0, r0, c7, c5, 1" NEXT)
RUNS(k_flush1,"mcr p15, 0, r0, c7, c14, 1")            // the same absent line, back to back
RUNS(k_drain, "mcr p15, 0, r0, c7, c10, 4")
RUNS(k_fldr,  "mcr p15, 0, r0, c7, c14, 1\n mcr p15, 0, r0, c7, c10, 4" NEXT)   // a line out, and the wait until it is
// The usual flush loop: r0 = first line, r1 = number of lines.
__attribute__((target("arm"), naked, noinline, aligned(32))) static void k_loop(u32 arg, u32 n)
{
	asm volatile("add r1, r0, r1, lsl #5\n1: mcr p15, 0, r0, c7, c14, 1\n add r0, r0, #32\n cmp r0, r1\n blt 1b\n bx lr");
}
static const CmoFn k_loops[4] = { k_loop, k_loop, k_loop, k_loop }, k_icalls[4] = { cmo_icall, cmo_icall, cmo_icall, cmo_icall };

static u32 s_buf[1024] __attribute__((aligned(4096))), s_other[1024] __attribute__((aligned(4096)));   // 4 KiB: the whole D-cache
static u32 s_code[512] __attribute__((aligned(2048)));                                                // 64 lines of code

typedef struct { const char* step, *name; const CmoFn* k; u8 st, target, len; } Case;
enum { T_BUF, T_CODE, T_SETWAY };
#define L 1   // lengths 16 and 64
#define S 0   // lengths 8 and 32: set/way, one way has 32 lines
static const Case s_case[] = {
	{ "cmo_ctrl",   "nop",              k_nop,    CMO_ABSENT,    T_BUF, L },
	{ "cmo_ctrl",   "load_absent",      k_ldr,    CMO_ABSENT,    T_BUF, L },
	{ "cmo_ctrl",   "load_other",       k_ldr,    CMO_OTHER,     T_BUF, L },
	{ "cmo_ctrl",   "load_over_dirty",  k_ldr,    CMO_OTHER_DIRTY, T_BUF, L },   // every load writes a dirty line back
	{ "cmo_ctrl",   "load_clean",       k_ldr,    CMO_CLEAN,     T_BUF, L },
	{ "cmo_ctrl",   "load_dirty2",      k_ldr,    CMO_DIRTY2,    T_BUF, L },
	{ "cmo_ctrl",   "load_all_clean",   k_ldr,    CMO_ALL_CLEAN, T_BUF, L },
	{ "cmo_flush",  "flush_absent",     k_flush,  CMO_ABSENT,    T_BUF, L },
	{ "cmo_flush",  "flush_other",      k_flush,  CMO_OTHER,     T_BUF, L },
	{ "cmo_flush",  "flush_same_absent",k_flush1, CMO_ABSENT,    T_BUF, L },
	{ "cmo_flush",  "flush_clean",      k_flush,  CMO_CLEAN,     T_BUF, L },
	{ "cmo_flush",  "flush_dirty1",     k_flush,  CMO_DIRTY1,    T_BUF, L },
	{ "cmo_flush",  "flush_dirty2",     k_flush,  CMO_DIRTY2,    T_BUF, L },
	{ "cmo_flush",  "flush_drain_dirty2", k_fldr, CMO_DIRTY2,    T_BUF, L },
	{ "cmo_clean",  "clean_absent",     k_clean,  CMO_ABSENT,    T_BUF, L },
	{ "cmo_clean",  "clean_clean",      k_clean,  CMO_CLEAN,     T_BUF, L },
	{ "cmo_inval",  "inval_absent",     k_inval,  CMO_ABSENT,    T_BUF, L },
	{ "cmo_inval",  "inval_clean",      k_inval,  CMO_CLEAN,     T_BUF, L },
	{ "cmo_setway", "setway_invalid",   k_setway, CMO_ABSENT,    T_SETWAY, S },
	{ "cmo_setway", "setway_clean",     k_setway, CMO_ALL_CLEAN, T_SETWAY, S },
	{ "cmo_setway", "setway_dirty2",    k_setway, CMO_ALL_DIRTY, T_SETWAY, S },
	{ "cmo_icache", "icall_absent",     k_icalls, CMO_ABSENT,    T_CODE, L },
	{ "cmo_icache", "icall_present",    k_icalls, CMO_I_PRESENT, T_CODE, L },
	{ "cmo_icache", "icinv_absent",     k_icinv,  CMO_ABSENT,    T_CODE, L },
	{ "cmo_icache", "icinv_present",    k_icinv,  CMO_I_PRESENT, T_CODE, L },
	{ "cmo_drain",  "drain_empty",      k_drain,  CMO_ABSENT,    T_BUF, L },
	{ "cmo_loop",   "loop_absent",      k_loops,  CMO_ABSENT,    T_BUF, L },
	{ "cmo_loop",   "loop_other",       k_loops,  CMO_OTHER,     T_BUF, L },
	{ "cmo_loop",   "loop_clean",       k_loops,  CMO_CLEAN,     T_BUF, L },
	{ "cmo_loop",   "loop_dirty2",      k_loops,  CMO_DIRTY2,    T_BUF, L },
};
#define NC (int)(sizeof s_case / sizeof s_case[0])

void part_cmo(void)
{
	hw_csv_header("dsunits_cmo.csv", "case,n1,n2,t1,t2,arm9_x100_per_body\n");
	for (int i = 0; i < 512; i++) s_code[i] = 0xE12FFF1E;   // bx lr
	DC_FlushRange(s_code, sizeof s_code);
	IC_InvalidateRange(s_code, sizeof s_code);
	for (int i = 0; i < NC;) {
		int first = i;
		bool on = step(s_case[i].step);
		Buf b = {0};
		for (; i < NC && !strcmp(s_case[i].step, s_case[first].step); i++) {
			if (!on) continue;
			const Case* c = &s_case[i];
			u32 p = c->target == T_CODE ? (u32)s_code : (u32)s_buf, m[2] = { ~0u, ~0u };
			u32 arg = c->target == T_SETWAY ? 0 : p;
			for (int r = 0; r < REPS_OR(5); r++) for (int k = 0; k < 2; k++) {
				int li = c->len + 2 * k;                      // 8, 16, 32, 64
				u32 t = cmo_run(c->k[li], arg, 8u << li, c->st, p, (u32)s_other);
				if (t < m[k]) m[k] = t;
			}
			u32 n1 = 8u << c->len, n2 = n1 * 4;
			buf_printf(&b, "%s,%lu,%lu,%lu,%lu,%ld\n", c->name, (unsigned long)n1, (unsigned long)n2, (unsigned long)m[0],
			           (unsigned long)m[1], (long)slope_x100(m[0], m[1], n1, n2) * 2);
		}
		if (on) step_end(s_case[first].step, "dsunits_cmo.csv", &b);
	}
}
