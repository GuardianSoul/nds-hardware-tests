// dstrip: many questions in one run. It runs every part by itself, no key, and ends with DONE. The DS's answers stand in each part's file.
//   ipcsnd, busorder   as they are (their own files, their own journal)
//   gx                 BOX_TEST partly in view, geometry commands to one cycle (gx.c)
//   zedge              the depth down a polygon's edge, 13 pictures (zedge.c)
//   code, ime          uncached code (code.c); an interrupt right behind a store that forbids it (ime.c)
//   dsunits            17 more steps of it: cache operations, VCOUNT match, HBlank DMA switched on late, SWP, a stopped DMA, the hold bit
//   sleep              last: what stands still in sleep mode (sleep.c)
// Everything goes to /hwref/dstrip, each step's rows before the next one starts. If the DS hangs: off and on again; the run goes on behind the
// step that hung. A part that did not come through in four starts is left out. A finished run shows DONE again and measures nothing; another
// build starts a new one.
#include "trip.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef BUILD_ID
#define BUILD_ID "?"
#endif
#define STEPS "trip_steps.txt"
int hwref_main_ipcsnd(void);
int hwref_main_busorder(void);
int hwref_main_dsunits(void);
static int own(void (*f)(void), const char* title) { hw_init(title); f(); return 0; }
static int run_gx(void) { return own(part_gx, "geometry commands, boxes"); }
static int run_zedge(void) { return own(part_zedge, "depth along an edge"); }
static int run_code(void) { return own(part_code, "code in main RAM, no cache"); }
static int run_ime(void) { return own(part_ime, "interrupts behind a store"); }
static int run_sleep(void) { return own(part_sleep, "sleep mode"); }
static const struct { const char* n; int (*f)(void); } s_part[] = {
	{ "ipcsnd", hwref_main_ipcsnd }, { "busorder", hwref_main_busorder }, { "gx", run_gx }, { "zedge", run_zedge }, { "code", run_code }, { "ime", run_ime },
	{ "dsunits", hwref_main_dsunits }, { "sleep", run_sleep } };
#define NP (int)(sizeof s_part / sizeof s_part[0])
#define STARTS 4

static char s_log[8192];                                // the journal as it was at the start
static u32 s_run = 1, s_steps, s_skip;
static int count(const char* line)
{
	int n = 0;
	size_t l = strlen(line);
	for (const char* p = s_log; (p = strstr(p, line)); p += l) if ((p == s_log || p[-1] == '\n') && p[l] == '\n') n++;
	return n;
}
static bool log_line(const char* a, const char* b)
{
	char l[64];
	int n = snprintf(l, sizeof l, "%s%s\n", a, b);
	return hw_append(STEPS, l, n);
}
static int journal(void)                                // 0 a new run, 1 goes on, 2 finished
{
	char id[32] = "";
	unsigned long n = 0;
	FILE* f = fopen(HWREF_DIR "/" STEPS, "rb");
	if (f) { s_log[fread(s_log, 1, sizeof s_log - 1, f)] = 0; fclose(f); }
	bool mine = sscanf(s_log, "run %lu build %31s", &n, id) == 2 && !strcmp(id, BUILD_ID);
	if (mine) { s_run = n; return count("end") ? 2 : 1; }
	s_run = n + 1;
	s_log[0] = 0;
	// whatever another build left: the parts would take it for their own
	static const char* const old[] = { "ipcsnd_steps.txt", "busorder_steps.txt", "dsunits_v1_steps.txt", "dsunits_new.csv", "dsunits_a7.csv", "dsunits_cmo.csv",
		"dsunits_info.txt", "trip_gxcmd.csv", "trip_gxend.csv", "trip_box.csv", "trip_mtx.csv", "trip_rnd.csv", "trip_zedge.csv", "trip_code.csv", "trip_ime.csv", "trip_sleep.csv", "trip_info.txt" };
	for (unsigned i = 0; i < sizeof old / sizeof old[0]; i++) {
		char p[96];
		snprintf(p, sizeof p, HWREF_DIR "/%s", old[i]);
		if ((f = fopen(p, "rb"))) { fclose(f); remove(p); }
	}
	char h[64];
	int l = snprintf(h, sizeof h, "run %lu build %s\n", (unsigned long)s_run, BUILD_ID);
	hw_write(STEPS, h, l);
	return 0;
}
bool step(const char* key)
{
	char l[64];
	s_steps++;
	snprintf(l, sizeof l, "start %s", key);
	if (count(l)) { s_skip++; return false; }
	return log_line("start ", key);
}
void step_end(const char* key, const char* file, Buf* rows) { if (buf_append(rows, file)) log_line("done ", key); }
void header(const char* file, const char* cols)
{
	char l[256];
	snprintf(l, sizeof l, "# dstrip run %lu build %s\n%s", (unsigned long)s_run, BUILD_ID, cols);
	hw_csv_header(file, l);                             // only into an empty file
}

int main(void)
{
	static jmp_buf jb;
	static bool out[NP];
	hw_init("dstrip: the DS trip");
	if (!hw_fat_ok) {
		iprintf("\nNOWHERE TO WRITE. On a Pocket\nthe save must be a blank 1 MiB\nfile.\n");
		for (;;) swiWaitForVBlank();
	}
	int st = journal();
	hw_chain = &jb;
	for (volatile int i = 0; st != 2 && i < NP; i++) {
		char a[32], d[32];
		snprintf(a, sizeof a, "part %s", s_part[i].n);
		snprintf(d, sizeof d, "finished %s", s_part[i].n);
		if (count(d)) continue;
		if (count(a) >= STARTS) { out[i] = true; continue; }
		log_line(a, "");
		if (!setjmp(jb)) s_part[i].f();
		u32 ms = now32() / 33514;                       // hw_init sets the timer to 0: this start's time only
		snprintf(d, sizeof d, "finished %s", s_part[i].n);
		log_line(d, "");
		Buf b = {0};
		buf_printf(&b, "part %s: %lu ms\n", s_part[i].n, (unsigned long)ms);
		buf_append(&b, "trip_info.txt");
		R_POWCNT1 |= 1u << 15;
		swiWaitForVBlank();
	}
	hw_chain = NULL;
	hw_init("dstrip: the DS trip");
	if (st != 2) {
		Buf b = {0};
		bool any = false;
		buf_printf(&b, "dstrip 1, run %lu\nbuild %s\n%s, %lu steps skipped\nparts left out:", (unsigned long)s_run, BUILD_ID, st ? "went on" : "in one go",
		           (unsigned long)s_skip);
		for (int i = 0; i < NP; i++) if (out[i]) { any = true; buf_printf(&b, " %s", s_part[i].n); }
		buf_printf(&b, "%s\n", any ? "" : " none");
		iprintf("%s", b.p);
		buf_append(&b, "trip_info.txt");
		if (!log_line("end", "")) iprintf("\nTHE CARD TOOK NO MORE DATA AT THE\nEND. Copy the folder anyway.\n");
	}
	iprintf("\n\n  ######   #####   #   #  #####\n  #     # #     #  ##  #  #\n  #     # #     #  # # #  ####\n  #     # #     #  #  ##  #\n  ######   #####   #   #  #####\n\n"
	        "Finished%s. Switch the DS off\nand copy the folder\n/hwref/dstrip from the card.\n", st == 2 ? " already" : "");
	for (;;) swiWaitForVBlank();
}
