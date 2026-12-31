// dstrip2: four questions about DMA and 3D drawing in one run. It runs every part by itself, no key, and ends with DONE.
// The DS: an address that counts down costs a new burst for every unit; CNT = 0 in the last cycles before an HBlank DMA runs its units as 16 bits;
// no time is lost between two channels; the 3D rules are in RULES.md, R447 to R451.
//   dir    DMAs whose address counts down or stands still (dma.c)
//   cnt    CNT written while an HBlank DMA starts (dma.c)
//   route  two channels at one VBlank on different routes (dma.c)
//   pics   nine pictures, one for each 3D rule in question, three times each (pics.c, panels.c)
// Everything goes to /hwref/dstrip2, each step's rows before the next one starts. If the DS hangs: off and on again; the run goes on behind the
// step that hung. A finished run shows DONE again and measures nothing; another build starts a new one.
#include "d2.h"
#include <stdio.h>
#include <string.h>

#ifndef BUILD_ID
#define BUILD_ID "?"
#endif
#define STEPS "d2_steps.txt"
#define TITLE "dstrip2: the second DS trip"
static const struct { const char* n; void (*f)(void); } s_part[] = { { "dir", part_dir }, { "cnt", part_cnt }, { "route", part_route }, { "pics", part_pics } };
#define NP (int)(sizeof s_part / sizeof s_part[0])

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
	static const char* const old[] = { "d2_dir.csv", "d2_cnt.csv", "d2_route.csv", "d2_pics.csv", "d2_rows.csv", "d2_info.txt" };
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
	snprintf(l, sizeof l, "# dstrip2 run %lu build %s\n%s", (unsigned long)s_run, BUILD_ID, cols);
	hw_csv_header(file, l);                             // only into an empty file
}

int main(void)
{
	hw_init(TITLE);
	if (!hw_fat_ok) {
		iprintf("\nNOWHERE TO WRITE. On a Pocket\nthe save must be a blank 1 MiB\nfile.\n");
		for (;;) swiWaitForVBlank();
	}
	int st = journal();
	for (int i = 0; st != 2 && i < NP; i++) {
		iprintf("part %d of %d: %s\n", i + 1, NP, s_part[i].n);
		u32 t0 = now32();
		s_part[i].f();
		Buf b = {0};
		buf_printf(&b, "part %s: %lu ms\n", s_part[i].n, (unsigned long)((now32() - t0) / 33514));
		buf_append(&b, "d2_info.txt");
	}
	hw_init(TITLE);
	if (st != 2) {
		Buf b = {0};
		buf_printf(&b, "dstrip2 1, run %lu\nbuild %s\n%s, %lu of %lu steps skipped\n", (unsigned long)s_run, BUILD_ID, st ? "went on" : "in one go",
		           (unsigned long)s_skip, (unsigned long)s_steps);
		iprintf("%s", b.p);
		buf_append(&b, "d2_info.txt");
		if (!log_line("end", "")) iprintf("\nTHE CARD TOOK NO MORE DATA AT THE\nEND. Copy the folder anyway.\n");
	}
	iprintf("\n\n  ######   #####   #   #  #####\n  #     # #     #  ##  #  #\n  #     # #     #  # # #  ####\n  #     # #     #  #  ##  #\n  ######   #####   #   #  #####\n\n"
	        "Finished%s. Switch the DS off\nand copy the folder\n/hwref/dstrip2 from the card.\n", st == 2 ? " already" : "");
	for (;;) swiWaitForVBlank();
}
