// dstrip3, the ARM7's program: calico's start-up and the SD card's service, no sound, touch, microphone or wireless servers, and the commands
// of void.h. It lives in the ARM7's own RAM (wramarb/linker.py), so that the ARM9 can have all of the shared WRAM.
#include <calico.h>
#define V_KERNELS
#include "void.h"
static u32 s_w[4] __attribute__((aligned(32))) = { 0xB1B2B3B4, 0xB5B6B7B8, 0xB9BABBBC, 0xBDBEBFC0 };
static volatile u32 s_k[2] = { V_K0, V_K1 };
static void spin(u32 n) { u32 t = v_now(); while (v_now() - t < n) {} }

#define CNT(c) IO32(0x04000400 + 16 * (c))
static void chan(u32 c, u32 sad, u32 pnt, u32 len, u32 cnt)
{
	IO32(0x04000404 + 16 * c) = sad;
	IO16(0x04000408 + 16 * c) = (u16)-V_CAPT; IO16(0x0400040A + 16 * c) = pnt; IO32(0x0400040C + 16 * c) = len;
	CNT(c) = cnt;
}
static void sound(VPage* g)                            // channel 0 plays once; unit 0 captures the channel itself, clocked by the silent channel 1
{
	u16 cnt = IO16(0x04000500);
	IO16(0x04000304) |= 1;
	IO16(0x04000508) = 0;
	for (u32 c = 0; c < 16; c++) CNT(c) = 0;
	IO16(0x04000500) = 0x807F;
	spin(3000);
	chan(1, (u32)g->zero, 0, 4, 1u << 27 | 1u << 29 | 1u << 31);
	chan(0, g->sad, g->pnt, g->len, 0);
	spin(8192);
	IO32(0x04000510) = (u32)g->cap; IO16(0x04000514) = V_NCAP / 2;
	IO8(0x04000508) = 0x86;                            // one-shot, 16 bits, from channel 0
	CNT(0) = 1u << 31 | g->fmt << 29 | 2u << 27 | 127;
	u32 t0 = v_now();
	while ((IO8(0x04000508) & 0x80) && v_now() - t0 < 4 * V_NCAP * V_CAPT * 2) {}
	g->ended = !(IO8(0x04000508) & 0x80);
	spin(4000);                                        // the capture's last words
	IO8(0x04000508) = 0;
	for (u32 c = 0; c < 16; c++) CNT(c) = 0;
	IO16(0x04000500) = cnt;
}
static void command(VPage* g)
{
	const u32 from[4] = { 0, (u32)g->m, (u32)s_w, 0x06000000 };
	u32 at = from[g->base] ^ g->addr;
	g->at = at;
#ifdef V_HANG                                          // a check of the journal (not in the ROM for the DS): the bus never answers here
	if (at == V_HANG) for (;;) {}
#endif
	if (g->cmd == V_LOAD) {
		for (int v = 0; v < 2; v++) {
			v_loads(v_kern, at, v, &s_k[v], g->val[0][v]);
			v_loads((const u32*)g->code, at, v, &s_k[v], g->val[1][v]);
		}
		g->t64 = v_time(v_kern, at);
	} else if (g->cmd == V_STORE) {
		volatile u32* p = (volatile u32*)from[g->base];
		u32 old = *p;
		*(volatile u32*)at = 0xD1D2D3D4;
		g->back[0] = *p;
		g->back[1] = *(volatile u32*)at;
		*p = old;
	} else if (g->cmd == V_SND) sound(g);
	g->done = V_MAGIC;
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
	pxiSetMailbox(PxiChannel_User0, &mb);
	while (pmMainLoop()) {
		u32 msg;
		while (mailboxTryRecv(&mb, &msg)) {
			VPage* g = (VPage*)msg;
			if (msg >> 24 != 2 || g->magic != V_MAGIC) continue;
			ArmIrqState st = armIrqLockByPsr();
			command(g);
			armIrqUnlockByPsr(st);
		}
		threadIrqWait(true, IRQ_VBLANK);
	}
	return 0;
}
