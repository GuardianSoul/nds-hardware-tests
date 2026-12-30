// dsunits, the SWP lock between the CPUs (swplock.h). Part of dsunits / dsnew (step new_swp), and alone as swplock.nds, the one
// ROM for the DS and for the core's simulation: there a round of 2,000 entries comes first and leaves the result block at 0x023F0000
// with its done mark, so a simulation can stop; a DS goes on with the long rounds and the files.
// Result block: magic 52545344, n = 32, mask, done, value[32]: for each of the six cases below
//   counter, entries of both CPUs, time-outs (1 ARM9, 2 ARM7, 4 no answer), flag << 8 | owner at the time-out, held by both;
// value 30 = entries asked for, 31 = 1 when the page was mapped uncached. The five mask bits of a case are set when it is as it must
// be: a lock case clean and complete, a control case NOT clean. Mask FFFFFFFF = the SWP is one step, and the test could have seen it.
#include "dsunits.h"
#include "a7.h"
#include "swplock.h"
#include "../common/mpu_map.h"
#include <stdio.h>
#include <string.h>

#define FILE_NEW "dsunits_new.csv"
#define SEC 33513982u
static const struct { const char* n; u8 mode, r9, r7; } s_cs[6] = {
	{ "swp_both_wait",   SWP_LOCK,  SWP_WAIT, SWP_WAIT },
	{ "swp_arm7_tries",  SWP_LOCK,  SWP_WAIT, SWP_TRY },
	{ "swp_arm9_tries",  SWP_LOCK,  SWP_TRY,  SWP_WAIT },
	{ "none",            SWP_NONE,  SWP_WAIT, SWP_WAIT },     // the controls
	{ "split_both_wait", SWP_SPLIT, SWP_WAIT, SWP_WAIT },
	{ "split_arm7_tries",SWP_SPLIT, SWP_WAIT, SWP_TRY } };
static u32 s_page[1024] __attribute__((aligned(4096)));       // the shared page, 4 KiB: one MPU region
typedef struct { u32 count, flag, owner, r9[SR_N], r7[SR_N]; bool ok; } Res;

static vu32* page(void)                                       // both CPUs use the mirror 4 MiB up, as for the SDK's lock words
{
	DC_FlushRange(s_page, sizeof s_page);
	DC_InvalidateRange(s_page, sizeof s_page);
	return (vu32*)((u32)s_page + 0x00400000);
}
static void one(vu32* w, int c, u32 n, Res* o)
{
	memset(o, 0, sizeof *o);
	for (int i = 0; i < SW_WORDS; i++) w[i] = 0;
	A7Block* a = a7_block();
	a->u.v[0] = (s32)(u32)w; a->u.v[1] = (s32)n; a->u.v[2] = s_cs[c].mode; a->u.v[3] = s_cs[c].r7;
	a7_send(A7U_SWP, 4);
	o->ok = true;
	for (u32 t0 = now32(); o->ok && !w[SW_READY7];) o->ok = now32() - t0 < SEC;
	if (o->ok) {
		ArmIrqState st = armIrqLockByPsr();
		w[SW_GO] = 1;
		u32 t = now32();
		swp_loop(w, SWP_ID9, n, s_cs[c].mode, s_cs[c].r9, o->r9);
		o->r9[SR_CYCLES] = now32() - t;
		armIrqUnlockByPsr(st);
		for (u32 t0 = now32(); o->ok && !w[SW_DONE7];) o->ok = now32() - t0 < 2 * SEC;
	}
	if (!a7_wait(o->ok ? SEC : 2 * SEC)) o->ok = false;       // no answer: the stock ARM7, or stuck
	if (o->ok) for (int i = 0; i < SR_N; i++) o->r7[i] = (u32)a->u.v[i];
	o->count = w[SW_COUNT]; o->flag = w[SW_FLAG]; o->owner = w[SW_OWNER];
}

#ifdef DSUNITS_SWP
#define SMALL 2000u
static bool clean(int c, u32 n, const Res* o)                 // every entry counted, nobody in together, no time-out, no work left
{
	bool full = (s_cs[c].r9 != SWP_WAIT || o->r9[SR_ENTRIES] == n) && (s_cs[c].r7 != SWP_WAIT || o->r7[SR_ENTRIES] == n);
	return o->count == o->r9[SR_ENTRIES] + o->r7[SR_ENTRIES] && full && !o->r9[SR_HELD] && !o->r7[SR_HELD] &&
	       !o->r9[SR_TIMEOUT] && !o->r7[SR_TIMEOUT] && !o->flag;
}
static void small_round(void)
{
	static struct { u32 magic, n, mask, done, value[32]; } b;
	HwUncachedMap map;
	vu32* w = page();
	bool mapped = hw_uncached_begin(&map, (u32)w, CP15_PU_4K);
	b.n = 32; b.value[30] = SMALL; b.value[31] = mapped; b.mask = 1u << 30 | (u32)mapped << 31;
	for (int c = 0; mapped && c < 6; c++) {
		Res o;
		one(w, c, SMALL, &o);
		u32* v = b.value + 5 * c;
		const u32* t = o.r9[SR_TIMEOUT] ? o.r9 : o.r7;
		v[0] = o.count; v[1] = o.r9[SR_ENTRIES] + o.r7[SR_ENTRIES];
		v[2] = o.r9[SR_TIMEOUT] | o.r7[SR_TIMEOUT] << 1 | (o.ok ? 0 : 4);
		v[3] = t[SR_FLAG] << 8 | t[SR_OWNER]; v[4] = o.r9[SR_HELD] + o.r7[SR_HELD];
		if (o.ok && clean(c, SMALL, &o) == (c < 3)) b.mask |= 31u << (5 * c);
		if (!o.ok) break;
	}
	if (mapped) hw_uncached_end(&map);
	vu32* d = (vu32*)0x023F0000;
	for (unsigned i = 1; i < sizeof b / 4; i++) if (i != 3) d[i] = ((u32*)&b)[i];
	d[0] = 0x52545344;
	DC_FlushRange((void*)d, sizeof b);
	d[3] = 1;                                                 // last: a simulation stops here
	DC_FlushRange((void*)d, sizeof b);
	iprintf("\x1b[4;0H2,000 entries: %08lx %s\n", (unsigned long)b.mask, b.mask == 0xFFFFFFFF ? "PASS" : "see the values");
	for (int c = 0; c < 6; c++)
		iprintf("%-16s%6lu/%lu t%lu\n", s_cs[c].n, (unsigned long)b.value[5 * c], (unsigned long)b.value[5 * c + 1],
		        (unsigned long)b.value[5 * c + 2]);
}
#endif

void part_swp(void)
{
#ifdef DSUNITS_SWP
	small_round();
#endif
	hw_csv_header(FILE_NEW, "case,index,value\n");
	if (!step("new_swp")) return;
	Buf b = {0};
	HwUncachedMap map;
	vu32* w = page();
	bool mapped = hw_uncached_begin(&map, (u32)w, CP15_PU_4K), ok = true;
	buf_printf(&b, "swplock,mapped,%d\n", mapped);
	for (int c = 0; mapped && ok && c < 6; c++) for (int k = 0; ok && k < REPS_OR(4); k++) {
		static const char* const rn[SR_N] = { "entries", "rounds", "fails", "held", "timeout", "flag", "owner", "cycles" };
		Res o;
		one(w, c, 12000, &o);
		ok = o.ok;
		buf_printf(&b, "%s,ok%d,%d\n%s,count%d,%lu\n%s,flag_owner%d,%lu\n", s_cs[c].n, k, ok, s_cs[c].n, k, (unsigned long)o.count,
		           s_cs[c].n, k, (unsigned long)(o.flag << 8 | o.owner));
		for (int i = 0; i < SR_N; i++)
			buf_printf(&b, "%s,%s9_%d,%lu\n%s,%s7_%d,%lu\n", s_cs[c].n, rn[i], k, (unsigned long)o.r9[i], s_cs[c].n, rn[i], k, (unsigned long)o.r7[i]);
	}
	if (mapped) buf_printf(&b, "swplock,unmapped,%d\n", hw_uncached_end(&map));
	step_end("new_swp", FILE_NEW, &b);
}
