// busorder, the ARM7's program: calico's start-up and the SD card's service, no sound, touch, microphone or wireless servers. The ARM9
// opens a session over PXI (the page's address); from then on the ARM7 only does what the page says, with interrupts off, in its WRAM.
// It leaves the session when it is told to or when nothing has come for two seconds.
#include <calico.h>
#include "busorder.h"
#define SLED 1
#define SLEDSH 2
#define NEARDATA
#define SEC_MAIN , section(".main")
#define DMA_VBL (1u << 28)
#define IRQ_VEC (*(volatile u32*)0x0380FFFC)
#define IRQ_BIOS_ON
#define IRQ_BIOS_OFF
#include "core.h"

static u32 s_wram[DMA_RATE] __attribute__((aligned(32)));

static void sound(u32 on, u32 src)                              // 16 channels, 16 bits, volume 0, each a sample every 256 cycles
{
	IO16(0x04000304) |= 1;
	for (u32 c = 0; c < 16; c++) IO32(0x04000400 + 16 * c) = 0;
	IO16(0x04000500) = on ? 0x8000 : 0;
	for (u32 c = 0; on && c < 16; c++) {
		IO32(0x04000404 + 16 * c) = src;
		IO16(0x04000408 + 16 * c) = -128; IO16(0x0400040A + 16 * c) = 0; IO32(0x0400040C + 16 * c) = 1024;
		IO32(0x04000400 + 16 * c) = 0xA8000000u;
	}
}
static void session(Page* g)
{
	u32 seq = g->seq, t0 = now();
	g->magic = ~BO_MAGIC;                                   // here
	for (;;) {
		while (g->seq == seq) if (now() - t0 > 2 * 33513982u) return;
		seq = g->seq;
		u32 cmd = g->cmd, t = g->t, r[3];
		if (cmd == C_TIME) g->r[0] = now();
		else if (cmd == C_EDGE) { u32 l, c; g->r[0] = line_edge(&l, &c); g->r[1] = l; g->r[2] = c; }
		else if (cmd == C_SHOT) {
			Shot s;
			shot(g->op, t, g->p, g->val, g->sad, g->dad, &s);
			g->r[0] = s.before; g->r[1] = s.after; g->r[2] = s.late; g->r[3] = t;
			for (u32 i = 0; i < 8; i++) g->r[4 + i] = s.v[i];
		}
		else if (cmd == C_RATE) {
			Rate o;
			rate(g->op, t, g->len, g->p, g->sad, g->op == R_DMAV ? (u32)s_wram : g->dad, &o);
			g->r[0] = o.n; g->r[1] = o.t; g->r[2] = o.max; g->r[3] = o.first;
		}
		else if (cmd == C_SOUND) sound(g->op, g->sad);
		else if (cmd == C_EVDMA) {
			EvDma e = *(EvDma*)&g->ed;
			if (e.src == 1) { s_wram[0] = g->id7; e.src = (u32)s_wram; }
			ev_dma(t, &e, r);
			for (u32 i = 0; i < 3; i++) g->r[i] = r[i];
		}
		else if (cmd == C_EVIRQ) {
			EvIrq e = *(EvIrq*)&g->ei;
			ev_irq(t, &e);
			g->r[0] = s_log.n;
			for (u32 i = 0; i < 8; i++) { g->r[1 + 2 * i] = s_log.e[i][0]; g->r[2 + 2 * i] = s_log.e[i][1]; }
		}
		else if (cmd == C_FLAG) { Shot s; ev_flag(t, (s32)g->val, g->p, &s); g->r[0] = s.v[0]; g->r[1] = s.late; }
		g->ack = seq;
		t0 = now();
		if (cmd == C_EXIT) return;
	}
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
	IO16(0x04000106) = 0x84; IO16(0x04000102) = 0x80;       // never touched again: its distance to the ARM9's stays
	static u32 slots[4];
	static Mailbox mb;
	mailboxPrepare(&mb, slots, 4);
	pxiSetMailbox(BO_CH, &mb);
	while (pmMainLoop()) {
		u32 msg;
		while (mailboxTryRecv(&mb, &msg)) {
			Page* g = (Page*)msg;
			if (msg >> 24 != 2 || g->magic != BO_MAGIC) continue;
			ArmIrqState st = armIrqLockByPsr();
			session(g);
			armIrqUnlockByPsr(st);
		}
		threadIrqWait(true, IRQ_VBLANK);
	}
	return 0;
}
