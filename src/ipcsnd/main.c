// ipcsnd: three rules on which emulators and cores differ.
// The DS: a read of an empty FIFO gives the entry before the read index, the last word received; PCM loops of 1, 2 and 3 words play (a
// one-shot that short is silent and stays busy); a one-shot's last sample plays on for its whole time after busy has gone off.
//   ipc   what a read of an empty receive FIFO gives: after 1, 3 and 17 words, after a clear, both directions. Before each case all 16
//         entries are filled with known words and read, so every candidate rule has its own answer
//   loop  a looping sample of 1, 2, 3 (and 4, the control) words, PCM8 and PCM16: does it play? By capture of the channel
//   once  a one-shot's end: does its last sample still play after the busy bit has gone off? A second capture marks that moment
// No question to the user, no key, no wait without an end. Nothing is skipped because of an older result: every start is a new run (its
// number and the build stand at the top of every file) and replaces the files. Only a run that stopped halfway goes on, without the step
// it stopped in.
#include "../common/hwref.h"
#include "ipcsnd.h"
#include "../common/mpu_map.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STEPS "ipcsnd_steps.txt"
#ifndef BUILD_ID
#define BUILD_ID "?"
#endif
#define REPS 2

static u32 s_page[1024] __attribute__((aligned(4096)));
_Static_assert(sizeof(Page) <= sizeof s_page, "the page is 4 KiB");
static Page* g;
static bool g_dead;
static u32 s_run = 1, s_steps, s_done, s_silent;
static HwUncachedMap s_map;
static ArmIrqState s_irq;
static u16 s_fc;

// ---- the journal ----
static char* s_old;                   // what the last run left, only when it stopped halfway
static void journal(void)
{
	char head[96];
	FILE* f = fopen(HWREF_DIR "/" STEPS, "rb");
	if (f) {
		s_old = calloc(1, 4096);
		if (s_old) fread(s_old, 1, 4095, f);
		fclose(f);
		char id[32] = "";
		unsigned long n = 0;
		if (s_old && sscanf(s_old, "run %lu build %31s", &n, id) == 2) s_run = n + 1;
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
	buf_printf(&b, "# ipcsnd run %lu build %s\n%s", (unsigned long)s_run, BUILD_ID, cols);
	buf_write(&b, file);
}

// ---- a session: the ARM7 listens to the page, calico's FIFO traffic rests. The SD card needs it back, so there is one for each step ----
static bool answer(void)
{
	u32 t0 = now();
	while (g->ack != g->seq) if (now() - t0 > SEC) { g_dead = true; s_silent++; return false; }
	return true;
}
static bool ask(u32 cmd, u32 n, u32 val)
{
	if (g_dead) return false;
	g->cmd = cmd; g->n = n; g->val = val;
	g->seq++;
	return answer();
}
static bool enter(void)
{
	if (g_dead) return false;
	if (!hw_uncached_begin(&s_map, (u32)g, CP15_PU_4K)) { g_dead = true; return false; }
	memset((void*)g, 0, sizeof *g);
	g->magic = IS_MAGIC;
	pxiSend(IS_CH, (u32)g);
	for (u32 t0 = now(); g->magic != ~IS_MAGIC;) if (now() - t0 > SEC) { g_dead = true; s_silent++; hw_uncached_end(&s_map); return false; }
	for (u32 t0 = now(); (FCNT & 0x101) != 0x101 && now() - t0 < SEC / 100;) {}      // what was still under way: calico takes it
	s_irq = armIrqLockByPsr();
	s_fc = FCNT;
	return true;
}
static void leave(void)
{
	ask(C_EXIT, 0, 0);
	FCNT = (s_fc & 0x8404) | 0x4008;                             // calico's, with an empty FIFO
	armIrqUnlockByPsr(s_irq);
	hw_uncached_end(&s_map);
}

// ---- ipc: the FIFO's words, and what each rule would give for a read when it is empty ----
static struct { u32 e[16], rp, wp, n, zero, last; } m;            // zero: a clear wrote 0 into entry 0 (as in melonDS)
static u32 s_tx, s_wrong;                                         // the CPU that sends; words that came out wrong
static u32 s_r[24];
static u32 on(u32 cpu, u32 cmd, u32 n, u32 val)
{
	if (cpu == 9) return fifo_op(cmd, n, val, s_r);
	if (!ask(cmd, n, val)) return 0;
	for (int i = 0; i < 24; i++) s_r[i] = g->r[i];
	return s_r[20];
}
static void push(u32 n, u32 v)
{
	on(s_tx, C_PUSH, n, v);
	for (u32 i = 0; i < n && m.n < 16; i++) { if (!m.wp) m.zero = 0; m.e[m.wp] = v + i; m.wp = (m.wp + 1) & 15; m.n++; }
}
static void take(u32 n)
{
	on(16 - s_tx, C_READ, n, 0);
	for (u32 i = 0; i < n; i++) { m.last = m.e[m.rp]; if (s_r[i] != m.last) s_wrong++; m.rp = (m.rp + 1) & 15; m.n--; }
}
static void clear(void) { on(s_tx, C_CNT, 0, F_ON); m.rp = m.wp = m.n = 0; m.zero = 1; }
static const char* const s_ic[] = { "fill", "w1", "w3", "w17", "full17", "clr", "w3_clr", "unread_clr", "clr_w1", "off" };
#define NIC (sizeof s_ic / sizeof s_ic[0])
static void ipc(u32 tx)
{
	char key[16]; snprintf(key, sizeof key, "ipc_%lu", (unsigned long)tx);
	if (!step(key)) return;
	Buf b = {0};
	u32 hit[4] = {0}, all = 0;
	if (enter()) {
		s_tx = tx;
		on(9, C_CNT, 0, F_ON); on(7, C_CNT, 0, F_ON);
		for (int r = 0; r < REPS; r++) for (u32 c = 0; !g_dead && c < NIC; c++) {
			const u32 v = 0xA0000000u | tx << 24 | (u32)(r + 1) << 16 | c << 8;       // each word stands once in the run
			s_wrong = 0;
			clear();
			on(16 - tx, C_CNT, 0, F_RUN);
			push(16, v | 0xF0); take(16);                                 // every entry known, read and write index 0
			switch (c) {
			case 1: push(1, v); take(1); break;
			case 2: push(3, v); take(3); break;
			case 3: for (int i = 0; i < 17; i++) { push(1, v + i); take(1); } break;
			case 4: push(17, v); take(16); break;                        // the 17th meets a full FIFO
			case 5: clear(); break;
			case 6: push(3, v); take(3); clear(); break;
			case 7: push(3, v); take(2); clear(); break;
			case 8: push(3, v); take(3); clear(); push(1, v + 8); take(1); break;
			case 9: push(3, v); take(1); on(16 - tx, C_CNT, 0, F_OFF); break;          // words are left, but the receiver's side is off
			}
			u32 cn = on(16 - tx, C_READ, 3, 0);
			const u32 h[4] = { m.zero && !m.rp ? 0 : m.e[m.rp], m.e[m.rp], m.e[(m.rp - 1) & 15], m.last };
			buf_printf(&b, "%lu,%s,%d,%lu", (unsigned long)tx, s_ic[c], r, (unsigned long)s_wrong);
			for (int i = 0; i < 3; i++) buf_printf(&b, ",%08lx", (unsigned long)s_r[i]);
			buf_printf(&b, ",%04lx", (unsigned long)cn);
			for (int i = 0; i < 4; i++) buf_printf(&b, ",%08lx", (unsigned long)h[i]);
			if (c != 9) { all++; for (int i = 0; i < 4; i++) hit[i] += s_r[0] == h[i]; }
			if (c == 9) { on(16 - tx, C_CNT, 0, F_RUN); s_wrong = 0; take(2); buf_printf(&b, ",%lu\n", (unsigned long)s_wrong); }   // still there?
			else buf_printf(&b, ",\n");
		}
		leave();
	}
	iprintf("IPC %lu>%lu, %lu empty reads:\n next %lu, next(old) %lu,\n before %lu, last word %lu\n", (unsigned long)tx, (unsigned long)(16 - tx),
	        (unsigned long)all, (unsigned long)hit[0], (unsigned long)hit[1], (unsigned long)hit[2], (unsigned long)hit[3]);
	step_end(key, "ipcsnd_ipc.csv", &b);
}

// ---- sound: the capture as runs of equal samples ----
#define MAXRUN 56
static struct { s16 v; u16 n; } s_rn[MAXRUN];
static u32 s_nr, s_cut, s_mk, s_mkbad, s_ok;
static bool play(const Snd* s)
{
	for (u32 u = 0; u < 2; u++) for (u32 i = 0; i < NCAP; i++) g->cap[u][i] = 0x5A5A;
	for (int i = 0; i < 8; i++) g->end[i] = 0x5A5A5A5A;
	*(Snd*)&g->s = *s;
	if (!ask(C_SND, 0, 0)) return false;
	s_nr = s_cut = s_mkbad = 0; s_mk = NCAP;
	for (u32 i = 0; i < NCAP; i++) {
		s16 v = g->cap[0][i], k = g->cap[1][i];
		if (s_nr && s_rn[s_nr - 1].v == v) s_rn[s_nr - 1].n++;
		else if (s_nr < MAXRUN) { s_rn[s_nr].v = v; s_rn[s_nr++].n = 1; }
		else { s_cut = 1; }
		if (k == MARK / 2) { if (s_mk == NCAP) s_mk = i; }
		else if (k != MARK || s_mk != NCAP) s_mkbad++;
		if (s_cut && s_mk < i) break;
	}
	s_ok = g->r[0];
	for (int i = 0; i < 8; i++) if (g->end[i] != 0x5A5A5A5A) s_ok = 0;
	return true;
}
// The sample's own values are positive and all different; the words around it are negative
static void sample(u32 fmt)
{
	for (int i = 0; i < 4; i++) { g->zero[i] = 0; g->mark[i] = MARK * 0x10001u; }
	volatile u8* p = (volatile u8*)g->smp;
	u16 h[(2 * GUARD + 8) * 2];
	u8* q = (u8*)h;
	for (int i = 0; i < (int)sizeof h; i++) q[i] = 0;
	if (fmt == FMT_PCM16) for (int i = 0; i < (int)(sizeof h / 2); i++) {
		int k = i - (int)GUARD * 2;
		h[i] = k >= 0 && k < 16 ? 0x0800 + k * 0x0611 : 0x8100 + i * 0x0123;
	}
	else for (int i = 0; i < (int)sizeof h; i++) {
		int k = i - (int)GUARD * 4;
		q[i] = fmt == FMT_ADPCM ? 0 : k >= 0 && k < 32 ? 8 + k * 3 : 0x80 + i;
	}
	if (fmt == FMT_ADPCM) h[GUARD * 2 + 1] = 60;                    // from 0, table index 60, nibbles 0: up by less each time
	for (u32 i = 0; i < sizeof h / 2; i++) ((volatile u16*)p)[i] = h[i];
}
static void row(Buf* b, const char* part, const Snd* s, int r)
{
	static const char* const f[] = { "pcm8", "pcm16", "adpcm" };
	buf_printf(b, "%s,%s,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%d,%lu,%lu,%ld,%lu,%lu,%lu,%lu,", part, f[s->fmt], (unsigned long)s->on, (unsigned long)s->loop,
	           (unsigned long)s->pnt, (unsigned long)s->len, (unsigned long)s->timer, (unsigned long)s->hold, (unsigned long)s->mixer, r,
	           (unsigned long)s_ok, (unsigned long)g->r[1], (long)(s32)g->r[2], (unsigned long)g->r[3], (unsigned long)s_mk, (unsigned long)s_mkbad,
	           (unsigned long)s_cut);
	for (u32 i = 0; i < s_nr; i++) buf_printf(b, "%s%d:%d", i ? " " : "", s_rn[i].v, s_rn[i].n);
	buf_printf(b, "\n");
}
static void loops(u32 fmt)
{
	static const u8 pl[][2] = { { 0, 1 }, { 0, 2 }, { 0, 3 }, { 0, 4 }, { 1, 1 }, { 1, 2 }, { 2, 1 }, { 3, 1 } };     // loop start and length, words
	static const u16 tm[] = { 4096, 1024 };
	const char* key = fmt == FMT_PCM8 ? "loop_pcm8" : "loop_pcm16";
	if (!step(key)) return;
	Buf b = {0};
	u32 snd[5] = {0};                                               // by total length: captures that were not silent
	if (enter()) {
		sample(fmt);
		for (u32 t = 0; t < 2; t++) for (int r = 0; !g_dead && r < REPS; r++) for (u32 i = 0; i < 8; i++) {
			Snd s = { 1, fmt, pl[i][0], pl[i][1], tm[t], 1, 0, 0 };
			if (!play(&s)) break;
			row(&b, "loop", &s, r);
			if (s_nr > 1) snd[pl[i][0] + pl[i][1]]++;
		}
		Snd s = { 0, fmt, 0, 4, 1024, 1, 0, 0 };                      // never started: what silence looks like
		if (play(&s)) row(&b, "loop", &s, 0);
		leave();
	}
	iprintf("%s sound in: 1 word %lu/4,\n 2 %lu/8, 3 %lu/12, 4 %lu/8\n", fmt ? "PCM16" : "PCM8", (unsigned long)snd[1], (unsigned long)snd[2],
	        (unsigned long)snd[3], (unsigned long)snd[4]);
	step_end(key, "ipcsnd_snd.csv", &b);
}
static void once(u32 fmt)
{
	static const char* const keys[] = { "once_pcm8", "once_pcm16", "once_adpcm" };
	static const u8 pl[][2] = { { 0, 4 }, { 1, 4 }, { 0, 3 } };        // 3 words: the DS plays no one-shot this short
	if (!step(keys[fmt])) return;
	Buf b = {0};
	u32 lo = ~0u, hi = 0;
	if (enter()) {
		sample(fmt);
		for (u32 i = 0; i < 3; i++) for (u32 t = 0; t < 2; t++) for (u32 h = 0; h < 2; h++) for (u32 x = 0; x < 2; x++)
			for (int r = 0; !g_dead && r < REPS; r++) {
				Snd s = { 1, fmt, pl[i][0], pl[i][1], t ? 1024 : 4096, 0, h, x };
				if (i == 2 && (h || x)) continue;
				if (!play(&s)) break;
				row(&b, "once", &s, r);
				if (i == 2 || t || h || x || s_nr < 2 || s_cut || s_mk == NCAP) continue;
				u32 e = NCAP - (s_rn[s_nr - 1].v ? 0 : s_rn[s_nr - 1].n), d = e > s_mk ? e - s_mk : 0;       // sound after busy off
				if (d < lo) lo = d;
				if (d > hi) hi = d;
			}
		leave();
	}
	iprintf("%s: %ld..%ld of 8 after busy\n", keys[fmt], (long)(s32)lo, (long)hi);
	step_end(keys[fmt], "ipcsnd_snd.csv", &b);
}

int main(void)
{
	hw_init("ipcsnd 1: empty FIFO, short\nloops, a one-shot's end");
	u32 t0 = now();
	if (!hw_fat_ok) {
		iprintf("\nNOWHERE TO WRITE. On a Pocket\nthe save must be a blank 1 MiB\nfile.\n");
		for (;;) swiWaitForVBlank();
	}
	DC_FlushAll();
	g = (Page*)((u32)s_page + 0x00400000);                            // the mirror 4 MiB up: uncached here, the same RAM for both
	journal();
	iprintf("run %lu%s\n", (unsigned long)s_run, s_old ? ", goes on" : "");
	header("ipcsnd_ipc.csv", "tx,case,rep,wrong,got0,got1,got2,cnt,next,next_old,before,last,off_wrong\n");
	header("ipcsnd_snd.csv", "part,fmt,on,loop,pnt,len,timer,hold,mixer,rep,ok,busy_end,t_busy,gap,mark,mark_bad,cut,runs\n");
	ipc(9); ipc(7);
	loops(FMT_PCM8); loops(FMT_PCM16);
	once(FMT_PCM8); once(FMT_PCM16); once(FMT_ADPCM);
	Buf b = {0};
	buf_printf(&b, "ipcsnd 1, run %lu, build %s\nsteps %lu of %lu, ARM7 silent %lu\n%lu ms\n", (unsigned long)s_run, BUILD_ID,
	           (unsigned long)s_done, (unsigned long)s_steps, (unsigned long)s_silent, (unsigned long)((now() - t0) / (SEC / 1000)));
	iprintf("%s", b.p);
	buf_write(&b, "ipcsnd_info.txt");
	if (!g_dead) hw_append(STEPS, "end\n", 4);
	hw_done();
}
