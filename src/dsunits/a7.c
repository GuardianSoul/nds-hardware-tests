// dsunits, the ARM7's cases: SPI byte time, interrupt entry, and the capture unit's add, 8-bit and hold rules (arm7.c).
#include "dsunits.h"
#include "a7.h"
#include <stdio.h>
#include <string.h>

static A7Block s_b __attribute__((aligned(32)));
static Mailbox s_mb;
static u32 s_slots[4];
A7Block* a7_block(void) { return &s_b; }
void a7_send(int cmd, int n)
{
	static bool ready;
	u32 r;
	if (!ready) { mailboxPrepare(&s_mb, s_slots, 4); pxiSetMailbox(A7U_CH, &s_mb); ready = true; }
	while (mailboxTryRecv(&s_mb, &r)) {}
	s_b.magic = A7U_MAGIC; s_b.cmd = cmd; s_b.n = n; s_b.done = 0;
	armDCacheFlush(&s_b, sizeof s_b);
	pxiSend(A7U_CH, (u32)&s_b & 0x023FFFFF);
}
bool a7_wait(u32 limit)
{
	u32 r;
	for (u32 t0 = now32(); !mailboxTryRecv(&s_mb, &r);) if (now32() - t0 > limit) return false;   // also the stock ARM7
	armDCacheInvalidate(&s_b, sizeof s_b);
	return r && s_b.done;
}
static bool ask(int cmd, int n) { a7_send(cmd, n); return a7_wait(2u * 33513982u); }

static void spi(void)
{
	if (!step("a7_spi")) return;
	static const char* const cn[] = { "touch_2MHz", "touch_1MHz", "firmware_4MHz", "firmware_2MHz" };
	Buf b = {0};
	bool ok = ask(A7U_SPI, 0);
	buf_printf(&b, "a7_spi_ok,0,%d\n", ok && s_b.n == 64);
	for (int c = 0; ok && s_b.n == 64 && c < 8; c++) {
		s32 mn = 1 << 30, mx = 0;
		for (int r = 0; r < 4; r++) {
			s32 d = (s_b.u.v[c * 8 + 2 * r + 1] - s_b.u.v[c * 8 + 2 * r]) * 100 / 32;
			if (d < mn) mn = d;
			if (d > mx) mx = d;
		}
		buf_printf(&b, "a7_spi_%s_%s_x100_per_byte,min,%ld\na7_spi_%s_%s_x100_per_byte,max,%ld\n", cn[c / 2], c & 1 ? "thumb" : "arm", (long)mn,
		           cn[c / 2], c & 1 ? "thumb" : "arm", (long)mx);
	}
	step_end("a7_spi", "dsunits_a7.csv", &b);
}
static void irq(void)
{
	if (!step("a7_irq")) return;
	Buf b = {0};
	bool ok = ask(A7U_IRQ, 0);
	buf_printf(&b, "a7_irq_ok,0,%d\n", ok && s_b.n == 64);
	for (int h = 0; ok && h < 2; h++) {
		s32 mn = 1 << 30, mx = 0, sum = 0;
		for (int i = 0; i < 32; i++) { s32 v = s_b.u.v[h * 32 + i]; if (v < mn) mn = v; if (v > mx) mx = v; sum += v; }
		const char* n = h ? "a7_irq_halt" : "a7_irq_running";
		buf_printf(&b, "%s,min,%ld\n%s,max,%ld\n%s,avg_x100,%ld\n", n, (long)mn, n, (long)mx, n, (long)(sum * 100 / 32));
	}
	step_end("a7_irq", "dsunits_a7.csv", &b);
}

static char s_name[64][28];
static int s_n;
static void add(const char* n, A7Snd c) { snprintf(s_name[s_n], sizeof s_name[0], "%s", n); s_b.u.snd[s_n++] = c; }
static void sound(const char* key)
{
	Buf b = {0};
	int n = s_n;
	bool ok = ask(A7U_SOUND, n);
	buf_printf(&b, "%s_ok,0,%d\n", key, ok && (int)s_b.n == n);
	for (int i = 0; ok && i < (int)s_b.n; i++) {
		const A7SndRes* r = &s_b.res[i];
		buf_printf(&b, "%s_%s,capture,%d\n%s_%s,mixer,%d\n", key, s_name[i], r->v, key, s_name[i], r->w);
		if (!r->flat || !r->wflat) buf_printf(&b, "%s_%s,not_flat,%d\n", key, s_name[i], !r->flat + 2 * !r->wflat);
	}
	step_end(key, "dsunits_a7.csv", &b);
	s_n = 0;
}
static void sounds(void)
{
	char n[28];
	if (step("sadd")) {              // the add bit, with channel A / B playing, at 0 or off
		static const struct { const char* n; s16 a, b; u8 mode; } v[] = {
			{ "ab", 0x2000, 0x0800, 0 }, { "a", 0x2000, 0, 0 }, { "b", 0, 0x0800, 0 }, { "boff", 0, 0x0800, 1 } };
		for (int u = 0; u < 2; u++) for (int c = 0; c < 4; c++) for (int k = 0; k < 4; k++) {
			snprintf(n, sizeof n, "u%d_add%d_ch%d_%s", u, c & 1, c >> 1, v[k].n);
			add(n, (A7Snd){ .a = v[k].a, .b = v[k].b, .unit = (u8)u, .cfg = (u8)c, .va = 127, .vb = 127, .a_mode = v[k].mode });
		}
		sound("sadd");
	}
	if (step("scap8")) {             // 8-bit capture of the channel: run 39's odd levels
		static const s16 lv[] = { 1, -1, 3, -3, 255, -255, 257, -257 };
		for (int u = 0; u < 2; u++) for (int w = 0; w < 2; w++) for (int k = 0; k < 8; k++) {
			snprintf(n, sizeof n, "u%d_v%d_l%d", u, w ? 64 : 127, lv[k]);
			add(n, (A7Snd){ .a = lv[k], .unit = (u8)u, .cfg = 2 | 8, .va = w ? 64 : 127 });
		}
		sound("scap8");
	}
	if (step("shold")) {             // after a one-shot sample's end, without and with the hold bit
		for (int u = 0; u < 2; u++) for (int c = 0; c < 2; c++) for (int h = 0; h < 2; h++) {
			snprintf(n, sizeof n, "u%d_%s_hold%d", u, c ? "channel" : "mixer", h);
			add(n, (A7Snd){ .a = 0x2000, .unit = (u8)u, .cfg = (u8)(2 * c), .va = 127, .a_mode = (u8)(2 + h) });
		}
		sound("shold");
	}
	if (step("sstop")) {             // a looping channel stopped by hand, and a held level changed afterwards (R416)
		static const char* const m[] = { "stop_hold", "stop", "stop_then_hold", "held_then_clear", "held_then_vol64", "stop_hold_then_clear",
			"playing" };
		for (int u = 0; u < 2; u++) for (int c = 0; c < 2; c++) for (int k = 0; k < 7; k++) {
			snprintf(n, sizeof n, "u%d_%s_%s", u, c ? "ch" : "mix", m[k]);
			add(n, (A7Snd){ .a = 0x2000, .unit = (u8)u, .cfg = (u8)(2 * c), .va = 127, .a_mode = (u8)(4 + k) });
		}
		sound("sstop");
	}
}
void part_a7(void)
{
	hw_csv_header("dsunits_a7.csv", "case,index,value\n");
#ifndef DSTRIP                       // its ARM7 has no sound server (dstrip/arm7_ds.c switches the unit on)
	soundInit();
	soundPowerOn();
#endif
	for (u32 t0 = now32(); now32() - t0 < 33514 * 20;) {}
	spi();
	sounds();
	irq();                       // swaps the ARM7's interrupt vector for a moment: last
}
