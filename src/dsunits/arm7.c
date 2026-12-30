// dsunits, ARM7 side: calico's stock ARM7 (ds7_maine: the same servers in the same order, without maxmod's), plus one
// command at a time from the ARM9 (a7.h). Every wait is bounded; interrupts are off while a command measures.
// Code and data are in WRAM. No firmware writes: the SPI part sends RDSR to the firmware and zeros (no start bit) to
// the touch controller.
#include <calico.h>
#include "a7.h"
#include "swplock.h"

#define R16(a) (*(volatile u16*)(a))
#define R32(a) (*(volatile u32*)(a))
#define LIMIT 2000000u

static u32 now(void)
{
	u16 h = R16(0x04000104), l = R16(0x04000100), h2 = R16(0x04000104);
	if (h != h2) { l = R16(0x04000100); h = h2; }
	return ((u32)h << 16) | l;
}
static void timers(void)
{
	R16(0x04000102) = 0; R16(0x04000106) = 0; R16(0x04000100) = 0; R16(0x04000104) = 0;
	R16(0x04000106) = 0x84; R16(0x04000102) = 0x80;
}
static void spin(u32 c) { u32 t = now(); while (now() - t < c) {} }

// ---- SPI: the usual driver loop, n bytes: store SPIDATA, poll the busy bit, read SPIDATA ----
__attribute__((target("arm"), noinline, aligned(32))) static u32 spi_arm(u32 n)
{
	u32 t0 = now(), b = 0x040001C0, x, lim = 4000000;
	asm volatile("mov %2, #0\n1: strh %2, [%1, #2]\n2: subs %3, %3, #1\n beq 3f\n ldrh %2, [%1]\n tst %2, #0x80\n bne 2b\n"
	             "ldrh %2, [%1, #2]\n mov %2, #0\n subs %0, %0, #1\n bne 1b\n3:" : "+r"(n), "+r"(b), "=&r"(x), "+r"(lim) : : "cc", "memory");
	return lim ? now() - t0 : 0;
}
__attribute__((target("arm"), noinline, aligned(32))) static u32 spi_arm_plain(u32 n)   // no bound inside: the SDK's shape
{
	u32 t0 = now(), b = 0x040001C0, x;
	asm volatile("mov %2, #0\n1: strh %2, [%1, #2]\n2: ldrh %2, [%1]\n tst %2, #0x80\n bne 2b\n"
	             "ldrh %2, [%1, #2]\n mov %2, #0\n subs %0, %0, #1\n bne 1b\n" : "+r"(n), "+r"(b), "=&r"(x) : : "cc", "memory");
	return now() - t0;
}
__attribute__((target("thumb"), noinline, aligned(32))) static u32 spi_thumb(u32 n)
{
	u32 t0 = now();
	register u32 b asm("r4") = 0x040001C0, m asm("r5") = 0x80, k asm("r6") = n;
	asm volatile(".syntax unified\n movs r2, #0\n1: strh r2, [%0, #2]\n2: ldrh r3, [%0]\n tst r3, %1\n bne 2b\n"
	             "ldrh r3, [%0, #2]\n subs %2, #1\n bne 1b\n" : "+l"(b), "+l"(m), "+l"(k) : : "r2", "r3", "cc", "memory");
	return now() - t0;
}
static void spi(A7Block* o)      // v[i]: per case 8 values: time of 8 bytes and of 40 bytes, four tries
{
	static const struct { u8 dev, baud; } cs[] = { { 2, 1 }, { 2, 2 }, { 1, 0 }, { 1, 1 } };   // touch 2, 1 MHz; firmware 4, 2 MHz
	u32 n = 0;
	for (u32 i = 0; i < 100000 && (REG_SPICNT & SPICNT_BUSY); i++) {}
	u16 save = REG_SPICNT;
	for (u32 c = 0; c < 4; c++) for (u32 f = 0; f < 2; f++) for (u32 r = 0; r < 4; r++) {
		REG_SPICNT = cs[c].baud | SPICNT_DEVICE(cs[c].dev) | SPICNT_HOLD | SPICNT_ENABLE;
		REG_SPIDATA = cs[c].dev == 1 ? 5 : 0;                       // RDSR: its status repeats for as long as CS is held
		u32 i = 0;
		while (REG_SPICNT & SPICNT_BUSY) if (++i > 100000) { REG_SPICNT = 0; o->n = n; return; }
		if (!f && !r && !spi_arm(8)) { REG_SPICNT = 0; o->n = n; return; }   // the bounded loop first: this device answers
		u32 a = f ? spi_thumb(8) : spi_arm_plain(8), b = f ? spi_thumb(40) : spi_arm_plain(40);
		o->u.v[n++] = (s32)a; o->u.v[n++] = (s32)b;
		REG_SPICNT = cs[c].baud | SPICNT_DEVICE(cs[c].dev) | SPICNT_ENABLE;   // the last byte releases the chip select
		REG_SPIDATA = 0;
		for (i = 0; (REG_SPICNT & SPICNT_BUSY) && i < 100000; i++) {}
	}
	REG_SPICNT = save & ~SPICNT_HOLD;
	o->n = n;
}

// ---- interrupt entry: TM0 overflows to 0 and interrupts; the handler's first instructions read TM0 ----
u32 g_irq_t;
__attribute__((target("arm"), naked, aligned(32))) static void irq_probe(void)
{
	asm volatile("mov r0, #0x04000000\n add r1, r0, #0x100\n ldrh r2, [r1]\n"   // TM0: the third instruction
	             "ldr r3, =g_irq_t\n str r2, [r3]\n mov r2, #0x08\n add r1, r0, #0x210\n str r2, [r1, #4]\n bx lr\n .ltorg");
}
__attribute__((target("arm"), noinline, aligned(32))) static void irq_run(u32 cpsr_on)
{
	asm volatile("mrs r3, cpsr\n bic r2, r3, #0x80\n msr cpsr_c, r2\n .rept 600\n mov r0, r0\n .endr\n msr cpsr_c, r3" : : : "r2", "r3", "cc", "memory");
}
__attribute__((target("arm"), noinline, aligned(32))) static void irq_halt(u32 x)
{
	asm volatile("mrs r4, cpsr\n bic r2, r4, #0x80\n msr cpsr_c, r2\n swi 0x060000\n mov r0, r0\n msr cpsr_c, r4"
	             : : : "r0", "r1", "r2", "r3", "r4", "r12", "lr", "cc", "memory");
}
static void irq(A7Block* o)      // v: 32 from running code, then 32 from halt (the timer started 1 cycle later each time)
{
	u32 ie = R32(0x04000210), ime = R32(0x04000208), vec = R32(0x0380FFFC), n = 0;
	R32(0x04000208) = 0;
	R32(0x04000210) = 0x08;
	R32(0x0380FFFC) = (u32)irq_probe;
	for (int h = 0; h < 2; h++) for (u32 i = 0; i < 32; i++) {
		R16(0x04000102) = 0;
		R32(0x04000214) = 0x08;
		g_irq_t = 0xFFFF;
		R16(0x04000100) = (u16)-(300 + i);          // after the start; then it is reloaded with ...
		R32(0x04000208) = 1;
		R16(0x04000102) = 0xC0;
		R16(0x04000100) = 0;                        // ... 0 at the overflow, so TM0 is the time since it
		if (h) irq_halt(0); else irq_run(0);
		R32(0x04000208) = 0;
		o->u.v[n++] = (s32)g_irq_t;
	}
	R16(0x04000102) = 0;
	R32(0x0380FFFC) = vec;
	R32(0x04000214) = 0x08;
	R32(0x04000210) = ie;
	R32(0x04000208) = ime;
	timers();
	o->n = n;
}

// ---- sound capture with constant levels: add bit, 8-bit channel source, hold bit ----
#define CT 512
#define NCAP 64
static s16 s_lev[2][16] __attribute__((aligned(32), section(".main.d")));
static s16 s_zero[16] __attribute__((aligned(32), section(".main.d")));
static u32 s_buf[2][NCAP / 2 + 8] __attribute__((aligned(32), section(".main.d")));
static void chan(u32 c, const s16* p, u32 vol, u32 mode, u32 hold)
{
	REG_SOUNDxCNT(c) = 0;
	REG_SOUNDxSAD(c) = (u32)p; REG_SOUNDxTMR(c) = (u16)-CT; REG_SOUNDxPNT(c) = 0; REG_SOUNDxLEN(c) = 8;
	REG_SOUNDxCNT(c) = vol | (hold ? SOUNDxCNT_HOLD : 0) | SOUNDxCNT_PAN(64) | SOUNDxCNT_MODE(mode) | SOUNDxCNT_FMT(SoundFmt_Pcm16) | SOUNDxCNT_ENABLE;
}
static s16 last(const void* p, bool eight, s16* flat)
{
	#define AT(i) (eight ? (s16)((const volatile s8*)p)[i] : ((const volatile s16*)p)[i])
	s16 v = AT(NCAP - 1);
	*flat = 1;
	for (u32 i = NCAP - 24; i < NCAP; i++) if (AT(i) != v) *flat = 0;
	return v;
}
#define OS(m) ((m) == 2 || (m) == 3 || (m) == 7 || (m) == 8)
// A stop by hand, or a change to a channel that has ended; 80,000 cycles (156 samples) after the start, then as long again
static void touch(u32 c, u32 mode)
{
	u32 v = REG_SOUNDxCNT(c);
	if (mode == 4 || mode == 9) REG_SOUNDxCNT(c) = (v & ~SOUNDxCNT_ENABLE) | SOUNDxCNT_HOLD;
	if (mode == 5 || mode == 6) REG_SOUNDxCNT(c) = v & ~(SOUNDxCNT_ENABLE | SOUNDxCNT_HOLD);
	if (mode == 7) REG_SOUNDxCNT(c) = v & ~SOUNDxCNT_HOLD;
	if (mode == 8) REG_SOUNDxCNT(c) = (v & ~127u) | 64;
	spin(80000);
	if (mode == 6) REG_SOUNDxCNT(c) |= SOUNDxCNT_HOLD;
	if (mode == 9) REG_SOUNDxCNT(c) &= ~SOUNDxCNT_HOLD;
	if (mode == 6 || mode == 9) spin(80000);
}
static void sound(A7Block* o)
{
	u16 cnt = REG_SOUNDCNT;
	REG_SNDCAPCNT = 0;
	REG_SOUNDCNT = SOUNDCNT_VOL(127) | SOUNDCNT_ENABLE;
	for (u32 k = 0; k < o->n && k < 64; k++) {
		const A7Snd c = o->u.snd[k];
		u32 a = c.unit * 2, b = a + 1, x = b ^ 2;       // x: the other unit's clock channel, silent
		for (u32 i = 0; i < 16; i++) { s_lev[0][i] = c.a; s_lev[1][i] = c.b; REG_SOUNDxCNT(i) = 0; }
		for (u32 u = 0; u < 2; u++) for (u32 i = 0; i < NCAP / 2; i++) s_buf[u][i] = 0x5A5A5A5A;
		if (c.a_mode != 1) chan(a, s_lev[0], c.va, OS(c.a_mode) ? SoundMode_OneShot : SoundMode_Repeat, c.a_mode == 3 || c.a_mode == 7 || c.a_mode == 8);
		chan(b, s_lev[1], c.vb, SoundMode_Repeat, 0);
		chan(x, s_zero, 0, SoundMode_Repeat, 0);
		spin(80000);                                     // past a one-shot's 16 samples (16 x 1,024 cycles)
		if (c.a_mode >= 4) touch(a, c.a_mode);
		bool eight = c.cfg & 8;
		u32 w = c.unit ^ 1;
		soundPrepareCapDirect(c.unit, c.cfg | 4, s_buf[c.unit], eight ? NCAP / 4 : NCAP / 2);
		soundPrepareCapDirect(w, 4, s_buf[w], NCAP / 2);
		REG_SNDCAPCNT |= 0x8080;
		u32 t = now();
		while ((REG_SNDCAPCNT & 0x8080) && now() - t < LIMIT) {}
		if (REG_SNDCAPCNT & 0x8080) { REG_SNDCAPCNT = 0; o->n = k; break; }
		spin(4000);
		o->res[k].v = last(s_buf[c.unit], eight, &o->res[k].flat);
		o->res[k].w = last(s_buf[w], false, &o->res[k].wflat);
		REG_SNDCAPCNT = 0;
	}
	for (u32 i = 0; i < 16; i++) REG_SOUNDxCNT(i) = 0;
	REG_SOUNDCNT = cnt;
}

// ---- the SWP lock against the ARM9 (swp.c): ready, wait for its go, run the loop ----
static void swplock(A7Block* o)
{
	volatile u32* w = (volatile u32*)o->u.v[0];
	u32 n = (u32)o->u.v[1], mode = (u32)o->u.v[2], role = (u32)o->u.v[3], r[SR_N] = {0}, t = now();
	w[SW_READY7] = 1;
	while (!w[SW_GO] && now() - t < LIMIT) {}
	if (w[SW_GO]) {
		t = now();
		swp_loop(w, SWP_ID7, n, mode, role, r);
		r[SR_CYCLES] = now() - t;
	}
	for (u32 i = 0; i < SR_N; i++) o->u.v[i] = (s32)r[i];
}

// ---- main-RAM traffic for the ARM9's DMA (a7load.c): blocks of straight code, the timer read between two blocks ----
#define BLK(NAME, SEC, BODY) __attribute__((target("arm"), naked, noinline, aligned(32) SEC)) static void NAME(u32 p) \
	{ asm volatile(BODY "\n bx lr" : : : "r1", "memory"); }
#define MAIN_CODE , section(".main")
BLK(ld_idle,   , ".rept 64\n mov r1, r1\n .endr")
BLK(ld_spaced, , ".rept 16\n ldr r1, [r0]\n .rept 12\n mov r1, r1\n .endr\n .endr")
BLK(ld_code, MAIN_CODE, ".rept 64\n mov r1, r1\n .endr")
BLK(ld_back,   , ".rept 64\n ldr r1, [r0]\n .endr")
static void load(A7Block* o)
{
	static void (*const f[A7LD_MODES])(u32) = { ld_idle, ld_spaced, ld_code, ld_back };
	static const u8 per[A7LD_MODES] = { 64, 16, 64, 64 };
	u32 mode = (u32)o->u.v[1], len = (u32)o->u.v[2], p = (u32)o->u.v[3], n = 0, t;
	if (mode >= A7LD_MODES || len > LIMIT) return;       // its rows then show no accesses
	*(volatile u32*)o->u.v[0] = 1;
	spin(A7LD_LEAD);
	((volatile u32*)o->u.v[0])[1] = 1;
	u32 t0 = now();
	do { f[mode](p); n += per[mode]; t = now() - t0; } while (t < len);
	((volatile u32*)o->u.v[0])[1] = 2;
	o->u.v[0] = (s32)n; o->u.v[1] = (s32)t;
	o->n = 2;
}

int main(void)
{
	envReadNvramSettings();
	keypadStartExtServer();
	lcdSetIrqMask(DISPSTAT_IE_ALL, DISPSTAT_IE_VBLANK);
	irqEnable(IRQ_VBLANK);
	rtcInit();
	rtcSyncTime();
	pmInit();
	blkInit();
	touchInit();
	touchStartServer(80, MAIN_THREAD_PRIO);
	soundStartServer(MAIN_THREAD_PRIO - 0x10);
	micStartServer(MAIN_THREAD_PRIO - 0x18);
	wlmgrStartServer(MAIN_THREAD_PRIO - 8);
	static u32 slots[4];
	static Mailbox mb;
	mailboxPrepare(&mb, slots, 4);
	pxiSetMailbox(A7U_CH, &mb);
#ifdef WITH_PERFTIME   // pocketops.nds: perftime's ARM7 part in its own thread (perftime/chain7.c)
	void perf7_start(void);
	perf7_start();
#endif
	while (pmMainLoop()) {
		u32 msg;
		while (mailboxTryRecv(&mb, &msg)) {
			A7Block* o = (A7Block*)msg;
			if ((msg >> 22) != (0x02000000 >> 22) || o->magic != A7U_MAGIC) { pxiSend(A7U_CH, 0); continue; }
			bool sp = o->cmd == A7U_SPI;
			if (sp) spiLock();                          // the touch server's transfers end first
			ArmIrqState st = armIrqLockByPsr();
			timers();
			if (sp) spi(o);
			else if (o->cmd == A7U_IRQ) irq(o);
			else if (o->cmd == A7U_SOUND) sound(o);
			else if (o->cmd == A7U_SWP) swplock(o);
			else if (o->cmd == A7U_LOAD) load(o);
			o->done = 1;
			armIrqUnlockByPsr(st);
			if (sp) spiUnlock();
			pxiSend(A7U_CH, 1);
		}
		threadIrqWait(true, IRQ_VBLANK);
	}
	return 0;
}
