// dstrip3: OAM rewritten over the end of a line, CNT = 0 at an HBlank DMA, matrix reads, and addresses where nothing is, in one run. It runs every
// part by itself, no key, and ends with DONE. What the DS gave is in RULES.md: R125, R172, R397, R445.
//   oam       an immediate DMA rewrites all of engine A's OAM and runs over the end of a line (oam.c)
//   cnt       what an HBlank DMA writes when its CNT becomes 0 as it starts (cnt.c)
//   mrd       what the ARM9 pays for a read of the vector matrix (mrd.c)
//   void7, void9, void_snd   addresses where nothing is, for both CPUs and for sound (void.c, arm7.c)
// Everything goes to /hwref/dstrip3, each step's rows before the next one starts. If the DS hangs: off and on again; the run goes on behind the
// step that hung. A finished run shows DONE again and measures nothing; another build starts a new one.
#include "d3.h"
#include <stdio.h>
#include <string.h>

#ifndef BUILD_ID
#define BUILD_ID "?"
#endif
#define STEPS "d3_steps.txt"
#define TITLE "dstrip3: OAM, DMA, empty"
static const struct { const char* n; void (*f)(void); } s_part[] = { { "oam", part_oam }, { "cnt", part_cnt }, { "mrd", part_mrd }, { "void9", part_void9 },
	{ "void_snd", part_voidsnd }, { "void7", part_void7 } };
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
	static const char* const old[] = { "d3_oam.csv", "d3_cnt.csv", "d3_mrd.csv", "d3_void.csv", "d3_store.csv", "d3_bios.csv", "d3_vsnd.csv", "d3_info.txt" };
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
	snprintf(l, sizeof l, "# dstrip3 run %lu build %s\n%s", (unsigned long)s_run, BUILD_ID, cols);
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
		buf_append(&b, "d3_info.txt");
	}
	hw_init(TITLE);
	if (st != 2) {
		Buf b = {0};
		buf_printf(&b, "dstrip3 1, run %lu\nbuild %s\n%s, %lu of %lu steps skipped\n", (unsigned long)s_run, BUILD_ID, st ? "went on" : "in one go",
		           (unsigned long)s_skip, (unsigned long)s_steps);
		iprintf("%s", b.p);
		buf_append(&b, "d3_info.txt");
		if (!log_line("end", "")) iprintf("\nTHE CARD TOOK NO MORE DATA AT THE\nEND. Copy the folder anyway.\n");
	}
	iprintf("\n\n  ######   #####   #   #  #####\n  #     # #     #  ##  #  #\n  #     # #     #  # # #  ####\n  #     # #     #  #  ##  #\n  ######   #####   #   #  #####\n\n"
	        "Finished%s. Switch the DS off\nand copy the folder\n/hwref/dstrip3 from the card.\n", st == 2 ? " already" : "");
	for (;;) swiWaitForVBlank();
}
