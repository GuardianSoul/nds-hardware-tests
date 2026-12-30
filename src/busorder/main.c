// busorder: both CPUs in main RAM at once. Who gets the bus first, how long does the other wait, and what goes first when DMAs or
// interrupts of both CPUs start in the same cycle?
// The DS: the CPU that EXMEMCNT bit 15 names goes first at every access, and can keep the other one out for as long as it keeps asking.
// DMAs that wait for one VBlank run in the order of their channels, the favored CPU's first. The match flag comes a cycle after the VBlank flag.
//   rate   every load of the ARM9 (9) beside every load of the ARM7 (9), both EXMEMCNT priorities, without sound and with 16 channels
//   pair   one access of each CPU, the ARM7's k cycles after the ARM9's: which landed first (by what was read and left), each one's time
//   evdma  DMAs that wait for the same VBlank: the four channels of a CPU, both CPUs, over a running DMA of a higher or lower channel
//   evflag which of the VBlank and VCOUNT flags and requests stands first, by cycle, on both CPUs
//   evirq  VBlank, VCOUNT match and DMA end together: what each entry of the handler sees, and when
// Both CPUs keep a timer that never stops; their distance is measured at the start (one VCOUNT read a line, a cycle later each time) and
// again at the end, so an access can be placed to the cycle on both. The ARM7 answers through a page in main RAM and touches nothing else
// while a case runs. No question to the user, no key, no wait without an end.
// Nothing is skipped because of an older result: every start is a new run (its number and the build stand at the top of every file) and
// replaces the files. Only a run that stopped halfway goes on, without the step it stopped in.
#include "run.h"
#include "../common/mpu_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STEPS "busorder_steps.txt"
#ifndef BUILD_ID
#define BUILD_ID "?"
#endif
#ifdef HWREF_QUICK                    // fewer tries, for a simulation
#define REPS 1
#define KSTEP 4
#define LEN 12000u
#else
#define REPS 4
#define KSTEP 1
#define LEN 100000u
#endif

static u32 s_page[1024] __attribute__((aligned(4096)));
static u32 s_fill[4096] __attribute__((aligned(4096)));             // 16 KiB: line fills
static u32 s_src9[1024] __attribute__((aligned(4096))), s_dst9[1024] __attribute__((aligned(4096)));
static u32 s_src7[1024] __attribute__((aligned(4096))), s_dst7[1024] __attribute__((aligned(4096)));
static u32 s_snd[1024] __attribute__((aligned(4096)));
static Page* g;
static u32 s_run = 1, s_steps, s_done, s_late, s_order[3];
static s32 s_b9[2] = { 99999, -99999 }, s_b7[2] = { 99999, -99999 };
static HwUncachedMap s_map;

// ---- the journal ----
static char* s_old;                   // what the last run left, only when it stopped halfway
static void journal(void)
{
	char head[96];
	FILE* f = fopen(HWREF_DIR "/" STEPS, "rb");
	if (f) {
		s_old = calloc(1, 8192);
		if (s_old) fread(s_old, 1, 8191, f);
		fclose(f);
		char id[32] = "";
		u32 n = 0;
		if (s_old && sscanf(s_old, "run %lu build %31s", (unsigned long*)&n, id) == 2) s_run = n + 1;
		if (!s_old || strcmp(id, BUILD_ID) || strstr(s_old, "\nend")) { free(s_old); s_old = NULL; }   // finished, or another build: a new run
		else s_run = n;
	}
	if (s_old) return;
	int n = snprintf(head, sizeof head, "run %lu build %s\n", (unsigned long)s_run, BUILD_ID);
	hw_write(STEPS, head, n);
}
static bool step(const char* key)
{
	char l[64];
	s_steps++;
	if (g_dead) return false;
	snprintf(l, sizeof l, "start %s\n", key);
	if (s_old && strstr(s_old, l)) {
		snprintf(l, sizeof l, "done %s\n", key);
		if (strstr(s_old, l)) s_done++;
		return false;
	}
	iprintf("%s\n", key);
	return hw_append(STEPS, l, strlen(l));
}
static void step_end(const char* key, const char* file, Buf* b)       // a step the ARM7 did not finish keeps its rows, not its "done"
{
	char l[64];
	bool ok = buf_append(b, file);
	if (!ok || g_dead) return;
	snprintf(l, sizeof l, "done %s\n", key);
	if (hw_append(STEPS, l, strlen(l))) s_done++;
}
static void header(const char* file, const char* cols)
{
	if (s_old) return;
	Buf b = {0};
	buf_printf(&b, "# busorder run %lu build %s\n%s", (unsigned long)s_run, BUILD_ID, cols);
	buf_write(&b, file);
}

// ---- a session: the ARM7 listens to the page. The SD card needs it back, so there is one for each step ----
static bool enter(void)
{
	if (g_dead) return false;
	if (!hw_uncached_begin(&s_map, (u32)g, CP15_PU_4K)) { g_dead = true; return false; }
	memset((void*)g, 0, sizeof *g);
	g->magic = BO_MAGIC;
	pxiSend(BO_CH, (u32)g);
	for (u32 t0 = now32(); g->magic != ~BO_MAGIC;) if (now32() - t0 > 33513982u) { g_dead = true; g_err++; return false; }
	return true;
}
static void leave(void) { bo_exit(g); hw_uncached_end(&s_map); }
static void prio(int p) { REG16(0x04000204) = (u16)((REG16(0x04000204) & 0x7FFF) | p << 15); }

static void calibrate(const char* when)
{
	u32 v[8] = {0};
	bool ok = false;
	Buf b = {0};
	for (int r = 0; !ok && r < 5 && !g_dead; r++) {
		if (enter()) ok = bo_calibrate(g, v);
		leave();
		buf_printf(&b, "%s,%d,%d", when, r, ok);
		for (int i = 0; i < 8; i++) buf_printf(&b, ",%ld", (long)(s32)v[i]);
		buf_printf(&b, "\n");
	}
	buf_append(&b, "busorder_clock.csv");
	if (!ok) iprintf("clocks: %s NOT CLEAN\n", when);          // the rows say so; the last try's distance serves
}

// ---- pair ----
static const struct { const char* n; u8 a, b; s16 k0, k1, ks; } s_p[] = {   // ARM9 _ ARM7; the ARM7 k0..k1 cycles after the ARM9
	{ "swp_swp", OP_SWP, OP_SWP, -40, 40, 1 }, { "str_str", OP_STR, OP_STR, -40, 40, 1 },
	{ "ldr_str", OP_LDR, OP_STR, -40, 40, 1 }, { "str_ldr", OP_STR, OP_LDR, -40, 40, 1 }, { "ldr_ldr", OP_LDR, OP_LDR, -40, 40, 1 },
	{ "fill_ldr", OP_FILL, OP_LDR, -40, 40, 1 }, { "fill_str", OP_FILL, OP_STR, -40, 40, 1 }, { "fill_stm", OP_FILL, OP_STM, -40, 40, 1 },
	{ "ldm_stm", OP_LDM, OP_STM, -40, 40, 1 }, { "stm_ldm", OP_STM, OP_LDM, -40, 40, 1 }, { "stm_stm", OP_STM, OP_STM, -40, 40, 1 },
	{ "dma_ldr", OP_DMA, OP_LDR, -40, 320, 5 }, { "dma_str", OP_DMA, OP_STR, -40, 320, 5 },
	{ "ldr_dma", OP_LDR, OP_DMA, -320, 40, 5 }, { "fill_dma", OP_FILL, OP_DMA, -320, 40, 5 }, { "dma_dma", OP_DMA, OP_DMA, -40, 40, 1 } };
typedef struct { u32 lo, hi; } Mm;
static void mm(Mm* m, u32 v) { if (v < m->lo) m->lo = v; if (v > m->hi) m->hi = v; }
// 9 / 7: that CPU's access came first; m: the two were mixed (mask: whose words); x: neither fits; -: no trace
static char first_of(int a, int b, const Shot* s, const Shot* t, u32* mask)
{
	bool w9 = a == OP_STR || a == OP_SWP || a == OP_STM, w7 = b == OP_STR || b == OP_SWP || b == OP_STM, l9 = a == OP_LDM || a == OP_FILL;
	u32 all = b == OP_STM || a == OP_STM ? 255 : 1, m;
	if (a == OP_SWP) {
		bool r9 = s->res & 1, r7 = t->res & 1;                       // who read the other's word
		*mask = r9 | r7 << 1 | (s->res >> 8 & 1) << 2 | (s->res >> 16 & 1) << 3;
		return *mask == 10 ? '9' : *mask == 5 ? '7' : 'x';
	}
	if (w9 && w7) { m = s->res >> 16 & all; if ((m | (s->res >> 8 & all)) != all) { *mask = m; return 'x'; } }   // what stays is the second one's
	else if (w7 && (a == OP_LDR || l9)) { m = ~s->res & all; }     // the ARM9 read: words still old
	else if (w9 && (b == OP_LDR || b == OP_LDM)) m = t->res & all;   // the ARM7 read: words already new
	else return '-';
	*mask = m;
	return m == all ? '9' : !m ? '7' : 'm';
}
static void pairs(int i)
{
	char key[32]; snprintf(key, sizeof key, "pair_%s", s_p[i].n);
	if (!step(key)) return;
	Buf b = {0};
	enter();
	for (int p = 0; p < 2; p++) {
		prio(p);
		const int ks = s_p[i].ks * KSTEP;
		for (int row = 0; !g_dead && s_p[i].k0 + (row - 5) * ks <= s_p[i].k1; row++) {     // before: a warm-up, each CPU alone, two controls
			const int k = row < 3 ? 0 : row < 5 ? (row == 3 ? -600 : 600) : s_p[i].k0 + (row - 5) * ks;   // -600: the ARM7 must come out first
			u32 a = row == 2 ? OP_NONE : s_p[i].a, c = row == 1 ? OP_NONE : s_p[i].b, n9 = 0, n7 = 0, nm = 0, nx = 0, mask = 0;
			Mm m9 = { ~0u, 0 }, m7 = { ~0u, 0 };
			for (int r = 0; r < REPS; r++) {
				Shot s, t;
				if (!bo_pair(g, a, c, k, (u32)s_src9, (u32)s_src7, (u32)s_dst9, &s, &t)) break;
				if (s.late | t.late) { s_late++; continue; }
				mm(&m9, (u16)(s.after - s.before)); mm(&m7, (u16)(t.after - t.before));
				s32 x = (s16)s.before, y = (s16)t.before;                // where the accesses really were: the same in every shot
				if (x < s_b9[0]) s_b9[0] = x;
				if (x > s_b9[1]) s_b9[1] = x;
				if (y < s_b7[0]) s_b7[0] = y;
				if (y > s_b7[1]) s_b7[1] = y;
				if (row < 3) continue;
				u32 v = 0;
				char w = first_of(a, c, &s, &t, &v);
				if (w == '9') n9++; else if (w == '7') n7++; else if (w == 'm') { nm++; mask = v; } else if (w == 'x') { nx++; mask = v; }
			}
			if (!row) continue;
			if (row < 3) buf_printf(&b, "%s,%d,%s", s_p[i].n, p, row == 1 ? "alone9" : "alone7"); else buf_printf(&b, "%s,%d,%d", s_p[i].n, p, k);
			buf_printf(&b, ",%lu,%lu,%lu,%lu,%02lx,%ld,%ld,%ld,%ld\n", (unsigned long)n9, (unsigned long)n7, (unsigned long)nm, (unsigned long)nx,
			           (unsigned long)mask, (long)(s32)m9.lo, (long)m9.hi, (long)(s32)m7.lo, (long)m7.hi);
			if (row >= 5) { s_order[0] += n9; s_order[1] += n7; }
			s_order[2] += nm + nx;
		}
	}
	prio(1);
	leave();
	step_end(key, "busorder_pair.csv", &b);
}

// ---- rate ----
static const char* const s_r9[R_N] = { "none", "ldr", "str", "ldm8", "stm8", "fill", "dma", "dmavram", "mix" };
static const char* const s_r7[R_N] = { "none", "ldr", "str", "ldm8", "stm8", "code", "dma", "dmawram", "mix" };
static u32 x100(const Rate* r) { return r->n ? (u32)((u64)r->t * 100 / r->n) : 0; }
static void rates(int a)
{
	char key[32]; snprintf(key, sizeof key, "rate_%s", s_r9[a]);
	if (!step(key)) return;
	Buf b = {0};
	const u32 adr[6] = { (u32)s_fill, (u32)s_src9, (u32)s_dst9, 0x06860000, (u32)s_src7, (u32)s_dst7 };
	enter();
	for (int s = 0; s < 2; s++) {
		bo_sound(g, s, (u32)s_snd);
		for (int p = 0; p < 2; p++) {
			prio(p);
			for (int c = 0; !g_dead && c < R_N; c++) for (int r = 0; r < (REPS + 1) / 2; r++) {
				Rate x, y;
				if (!bo_rate(g, a, c, LEN, adr, &x, &y)) break;
				buf_printf(&b, "%s,%s,%d,%d,%d,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu\n", s_r9[a], s_r7[c], p, s ? 16 : 0, r, (unsigned long)x100(&x),
				           (unsigned long)x100(&y), (unsigned long)x.n, (unsigned long)x.t, (unsigned long)x.max, (unsigned long)y.n, (unsigned long)y.t,
				           (unsigned long)y.max);
			}
		}
	}
	bo_sound(g, 0, 0);
	prio(1);
	leave();
	step_end(key, "busorder_rate.csv", &b);
}

// ---- evdma ----
static const struct { const char* n; u8 m9, m7, up, bg9, bg7, land; } s_d[] = {   // channels at VBlank; bg: the channel under way (4: none)
	{ "all9_down", 15, 0, 0, 4, 4, 0 }, { "all9_up", 15, 0, 1, 4, 4, 0 }, { "all7_down", 0, 15, 0, 4, 4, 0 }, { "all7_up", 0, 15, 1, 4, 4, 0 },
	{ "all_both", 15, 15, 0, 4, 4, 0 },
	{ "9ch0_in_9ch3", 1, 0, 0, 3, 4, 0 }, { "9ch3_in_9ch0", 8, 0, 0, 0, 4, 0 }, { "7ch0_in_7ch3", 0, 1, 0, 4, 3, 0 }, { "7ch3_in_7ch0", 0, 8, 0, 4, 0, 0 },
	{ "9ch0_in_7ch3", 1, 0, 0, 4, 3, 0 }, { "7ch0_in_9ch3", 0, 1, 0, 3, 4, 0 }, { "bg_both", 0, 0, 0, 3, 3, 0 },
	{ "land", 1, 1, 0, 4, 4, 1 } };
static void evdmas(int i)
{
	char key[32]; snprintf(key, sizeof key, "evdma_%s", s_d[i].n);
	if (!step(key)) return;
	Buf b = {0};
	enter();
	for (int p = 0; p < 2; p++) for (int r = 0; !g_dead && r < (REPS + 1) / 2; r++) {
		u32 q9[4] = {0}, q7[4] = {0}, st = (u32)g->st & ~0x00400000u;
		prio(p);
		for (u32 j = 0; j < 64; j++) ((volatile u16*)g->st)[j] = 0;
		g->land = 0; g->id7 = 0x7777;
		REG32(0x04000290) = 0x9999;                                  // the divider's operand: a word on the ARM9's own bus
		EvDma e9 = { s_d[i].m9, 0x04000100, st, 16, 2u << 23 | 4, s_d[i].up, s_d[i].bg9, 512, (u32)s_src9, (u32)s_dst9 };
		EvDma e7 = { s_d[i].m7, 0x04000100, st + 64, 16, 2u << 23 | 4, s_d[i].up, s_d[i].bg7, 512, (u32)s_src7, (u32)s_dst7 };
		if (s_d[i].land) {
			e9.src = 0x04000290; e7.src = 1; e9.dst = e7.dst = (u32)&g->land & ~0x00400000u; e9.cnt = e7.cnt = 1u << 26 | 1;
		}
		bool ok = bo_evdma(g, &e9, &e7, q9, q7);
		if (s_d[i].land) buf_printf(&b, "land,%d,%d,0,0,%lx,,,\n", p, r, (unsigned long)(ok ? g->land : 0));   // left there: the second one's
		for (int c = 0; c < 2; c++) {
			const u32* q = c ? q7 : q9;
			u32 m = s_d[i].land ? 0 : c ? s_d[i].m7 : s_d[i].m9;
			for (int h = 0; ok && h < 4; h++) if (m >> h & 1) {
				buf_printf(&b, "%s,%d,%d,%d,%d", s_d[i].n, p, r, c ? 7 : 9, h);
				for (int u = 0; u < 4; u++) buf_printf(&b, ",%d", (s16)(g->st[c][h][u] - q[3]));
				buf_printf(&b, "\n");
			}
			if (ok && (c ? s_d[i].bg7 : s_d[i].bg9) < 4)                 // the long one: 512 words from VBlank - 1,000; when its CPU went on
				buf_printf(&b, "%s,%d,%d,%d,end,%ld,,,\n", s_d[i].n, p, r, c ? 7 : 9, (long)(s32)q[0]);
			if (!ok || q[1]) buf_printf(&b, "%s,%d,%d,%d,NOTRUN,%lu,,,\n", s_d[i].n, p, r, c ? 7 : 9, (unsigned long)q[1]);
		}
	}
	prio(1);
	leave();
	step_end(key, "busorder_evdma.csv", &b);
}

// ---- evflag, evirq ----
static void evflags(void)
{
	if (!step("evflag")) return;
	Buf b = {0};
	enter();
	for (int k = -6; !g_dead && k < 14; k += KSTEP) {
		u32 a[2] = {0}, c[2] = {0};
		bool ok = bo_flag(g, k, 0x04000004, &a[0], &c[0]) && bo_flag(g, k, 0x04000214, &a[1], &c[1]);
		for (int i = 0; i < 2; i++) {
			const u32* v = i ? c : a;                                     // line 192 begun, DISPSTAT's VBlank and match flags, IF's
			buf_printf(&b, "%d,%d,%d,%lu,%lu,%lu,%lu,%lu\n", i ? 7 : 9, k, ok, (unsigned long)((v[0] >> 16 & 511) == 192),
			           (unsigned long)(v[0] & 1), (unsigned long)(v[0] >> 2 & 1), (unsigned long)(v[1] & 1), (unsigned long)(v[1] >> 2 & 1));
		}
	}
	leave();
	step_end("evflag", "busorder_evflag.csv", &b);
}
static const struct { const char* n; u8 vcm, d9, d7; } s_i[] = {
	{ "vblank", 0, 0, 0 }, { "vblank_match", 1, 0, 0 }, { "match_dma9", 1, 1, 0 }, { "match_dma7", 1, 0, 1 }, { "match_dma_both", 1, 1, 1 } };
static void evirqs(int i)
{
	char key[32]; snprintf(key, sizeof key, "evirq_%s", s_i[i].n);
	if (!step(key)) return;
	Buf b = {0};
	enter();
	for (int r = 0; !g_dead && r < REPS; r++) {
		IrqLog l9 = {0}, l7 = {0};
		EvIrq e9 = { s_i[i].vcm, s_i[i].d9, (u32)s_src9, (u32)s_dst9 }, e7 = { s_i[i].vcm, s_i[i].d7, (u32)s_src7, (u32)s_dst7 };
		if (!bo_evirq(g, &e9, &e7, &l9, &l7)) break;
		for (int c = 0; c < 2; c++) {
			const IrqLog* l = c ? &l7 : &l9;
			for (u32 n = 0; n < l->n && n < 8; n++) buf_printf(&b, "%s,%d,%d,%lu,%03lx,%d\n", s_i[i].n, r, c ? 7 : 9, (unsigned long)n,
			                                                    (unsigned long)l->e[n][0], (s16)l->e[n][1]);
			if (!l->n) buf_printf(&b, "%s,%d,%d,NONE,0,0\n", s_i[i].n, r, c ? 7 : 9);
		}
	}
	leave();
	step_end(key, "busorder_evirq.csv", &b);
}

int main(void)
{
	hw_init("busorder 1: both CPUs, one RAM");
	u32 t0 = now32();
	if (!hw_fat_ok) {
		iprintf("\nNOWHERE TO WRITE. On a Pocket\nthe save must be a blank 1 MiB\nfile.\n");
		for (;;) swiWaitForVBlank();
	}
	static u32 slots[4];
	static Mailbox mb;
	mailboxPrepare(&mb, slots, 4);
	pxiSetMailbox(BO_CH, &mb);
	for (int i = 0; i < 1024; i++) { s_snd[i] = 0x1234567u * i; s_src9[i] = i; s_src7[i] = ~i; }
	DC_FlushAll();
	g = (Page*)((u32)s_page + 0x00400000);                            // the mirror 4 MiB up: uncached here, the same RAM for both
	R_VRAMCNT(3) = 0x80;
	u16 ex = REG16(0x04000204);
	journal();
	iprintf("run %lu%s\n", (unsigned long)s_run, s_old ? ", goes on" : "");
	header("busorder_clock.csv", "when,try,ok,rough,edge9,line9,clean9,edge7,line7,clean7,offset\n");
	header("busorder_pair.csv", "pair,prio7,k,first9,first7,mixed,bad,mask,t9min,t9max,t7min,t7max\n");
	header("busorder_rate.csv", "arm9,arm7,prio7,snd,rep,x100_9,x100_7,n9,t9,max9,n7,t7,max7\n");
	header("busorder_evdma.csv", "case,prio7,rep,cpu,channel,s0,s1,s2,s3\n");
	header("busorder_evflag.csv", "cpu,k,ok,line192,vblank,match,if_vblank,if_match\n");
	header("busorder_evirq.csv", "case,rep,cpu,entry,if,t\n");
	calibrate("start");
	for (unsigned i = 0; i < sizeof s_p / sizeof s_p[0]; i++) pairs(i);
	for (int i = 0; i < R_N; i++) rates(i);
	for (unsigned i = 0; i < sizeof s_d / sizeof s_d[0]; i++) evdmas(i);
	evflags();
	for (unsigned i = 0; i < sizeof s_i / sizeof s_i[0]; i++) evirqs(i);
	if (!g_dead) calibrate("end");
	REG16(0x04000204) = ex;
	Buf b = {0};
	buf_printf(&b, "busorder 1, run %lu, build %s\nsteps %lu of %lu, ARM7 silent %lu, late shots %lu\naccess at T%+ld..%+ld (ARM9), %+ld..%+ld (ARM7)\n"
	           "first: ARM9 %lu, ARM7 %lu, mixed or odd %lu\n%lu cycles\n", (unsigned long)s_run, BUILD_ID, (unsigned long)s_done,
	           (unsigned long)s_steps, (unsigned long)g_err, (unsigned long)s_late, (long)s_b9[0], (long)s_b9[1], (long)s_b7[0], (long)s_b7[1],
	           (unsigned long)s_order[0], (unsigned long)s_order[1], (unsigned long)s_order[2], (unsigned long)(now32() - t0));
	iprintf("\n%s", b.p);
	buf_write(&b, "busorder_info.txt");
	if (!g_dead) hw_append(STEPS, "end\n", 4);
	static u32 v[8];
	v[0] = 0x52545344; v[1] = 2; v[2] = (s_done == s_steps) | 2; v[3] = 0; v[4] = s_done; v[5] = s_steps;   // the simulation's result block
	for (int i = 1; i < 6; i++) if (i != 3) REG32(0x023F0000 + 4 * i) = v[i];
	REG32(0x023F0000) = v[0];
	DC_FlushRange((void*)0x023F0000, 32);
	REG32(0x023F000C) = 1;
	DC_FlushRange((void*)0x023F0000, 32);
	hw_done();
}
