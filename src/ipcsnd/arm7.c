// ipcsnd, the ARM7's program: calico's start-up and the SD card's service, no sound, touch, microphone or wireless servers. The ARM9
// opens a session over PXI (the page's address); from then on both CPUs leave calico's FIFO alone, interrupts are off, and the ARM7 only
// does what the page says. It leaves the session when it is told to or when nothing has come for two seconds, and puts the FIFO back.
#include <calico.h>
#include "ipcsnd.h"

#define CNT(c) IO32(0x04000400 + 16 * (c))
static void spin(u32 n) { u32 t = now(); while (now() - t < n) {} }
static void chan(u32 c, u32 src, u32 timer, u32 pnt, u32 len, u32 cnt)
{
	IO32(0x04000404 + 16 * c) = src & ~0x00400000u;
	IO16(0x04000408 + 16 * c) = (u16)-timer; IO16(0x0400040A + 16 * c) = pnt; IO32(0x0400040C + 16 * c) = len;
	CNT(c) = cnt;
}
// Channel 0 plays the sample; unit 0 captures it. Channels 1 and 3 are silent: their timers clock the capture units. Channel 2 plays a
// constant that unit 1 captures at the same rate: its volume goes to half in the store after the read that saw channel 0's busy bit off,
// so the second capture shows at which sample of the first that was.
// r: 0 the captures ended, 1 busy at the end, 2 cycles from the start to busy off (~0: it stayed on), 3 cycles from the read before it
static void sound(Page* g)
{
	const Snd s = *(Snd*)&g->s;
	const u32 loop = 1u << 27 | 1u << 29 | 1u << 31;            // PCM16, looping
	u16 cnt = IO16(0x04000500);
	IO16(0x04000304) |= 1;
	IO16(0x04000508) = 0;
	for (u32 c = 0; c < 16; c++) CNT(c) = 0;
	IO16(0x04000500) = 0x807F;
	spin(3000);
	chan(1, (u32)g->zero, CAPT, 0, 4, loop);
	chan(3, (u32)g->zero, CAPT, 0, 4, loop);
	chan(2, (u32)g->mark, CAPT, 0, 4, loop | 127u << 16 | 127);     // all to the right, which unit 1 would take from the mixer
	chan(0, (u32)&g->smp[GUARD], s.timer, s.pnt, s.len, 0);
	spin(8192);
	IO32(0x04000510) = (u32)g->cap[0] & ~0x00400000u; IO16(0x04000514) = NCAP / 2;
	IO32(0x04000518) = (u32)g->cap[1] & ~0x00400000u; IO16(0x0400051C) = NCAP / 2;
	IO16(0x04000508) = 0x8600 | 0x84 | (s.mixer ? 0 : 2);           // both one-shot, 16 bits; unit 1 always from its channel
	u32 t0 = now(), t1 = t0, busy = ~0u, gap = 0, t;
	if (s.on) CNT(0) = 1u << 31 | s.fmt << 29 | (s.loop ? 1u : 2u) << 27 | (s.hold ? 1u << 15 : 0) | 127;   // all to the left
	for (;;) {
		t = now();
		if (busy == ~0u && s.on && !(IO8(0x04000403) & 0x80)) { IO8(0x04000420) = 64; busy = t - t0; gap = t - t1; }
		t1 = t;
		if (!(IO16(0x04000508) & 0x8080) || t - t0 > 2 * NCAP * CAPT * 2) break;
	}
	g->r[0] = !(IO16(0x04000508) & 0x8080);
	g->r[1] = CNT(0) >> 31; g->r[2] = busy; g->r[3] = gap;
	spin(4000);                                                     // the captures' last words
	IO16(0x04000508) = 0;
	for (u32 c = 0; c < 16; c++) CNT(c) = 0;
	IO16(0x04000500) = cnt;
}
static void session(Page* g)
{
	u32 seq = g->seq, t0 = now();
	u16 fc = FCNT;                                                  // calico's
	g->r[0] = fc;
	g->magic = ~IS_MAGIC;                                           // here
	for (;;) {
		while (g->seq == seq) if (now() - t0 > 2 * SEC) goto out;
		seq = g->seq;
		u32 cmd = g->cmd;
		if (cmd == C_SND) sound(g);
		else if (cmd < C_SND) g->r[20] = fifo_op(cmd, g->n, g->val, g->r);
		else FCNT = (fc & 0x8404) | 0x4008;
		g->ack = seq;
		t0 = now();
		if (cmd == C_EXIT) return;
	}
out:
	FCNT = (fc & 0x8404) | 0x4008;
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
	IO16(0x04000102) = 0; IO16(0x04000106) = 0; IO16(0x04000100) = 0; IO16(0x04000104) = 0;
	IO16(0x04000106) = 0x84; IO16(0x04000102) = 0x80;
	static u32 slots[4];
	static Mailbox mb;
	mailboxPrepare(&mb, slots, 4);
	pxiSetMailbox(IS_CH, &mb);
	while (pmMainLoop()) {
		u32 msg;
		while (mailboxTryRecv(&mb, &msg)) {
			Page* g = (Page*)msg;
			if (msg >> 24 != 2 || g->magic != IS_MAGIC) continue;
			ArmIrqState st = armIrqLockByPsr();
			session(g);
			armIrqUnlockByPsr(st);
		}
		threadIrqWait(true, IRQ_VBLANK);
	}
	return 0;
}
