// dstrip, the ARM7's program: calico's start-up and the SD card's service, no sound, touch, microphone or wireless servers. A message from the
// ARM9 is a page's address; the page's first word says whose: busorder's or ipcsnd's session, one of dsunits' commands, or the sleep below.
#include <calico.h>
#include "sleep.h"
#define R16(a) (*(volatile u16*)(a))
#define R32(a) (*(volatile u32*)(a))
#define SEC 33513982u
void bo_session(void* page);
void is_session(void* page);
void ds_command(void* page);
extern const u32 g_bo_magic, g_is_magic, g_ds_magic;

static u32 now(void)
{
	u32 h = R16(0x04000104), l = R16(0x04000100), h2 = R16(0x04000104);
	if (h != h2) { l = R16(0x04000100); h = h2; }
	return h << 16 | l;
}
#define IRQ_WAKE (1u << 7 | 1u << 12 | 1u << 22)                // the clock; a key; the lid
static bool edge(u32* t)
{
	u32 t0 = now();
	R32(0x04000214) = 1u << 7;
	while (!(R32(0x04000214) & 1u << 7)) if (now() - t0 > 2 * SEC) return false;
	*t = now();
	return true;
}
static u32 clock_time(void) { u8 v[4] = {0}; rtcReadRegister(3, v, 3); return (v[0] & 0x3Fu) << 16 | v[1] << 8 | v[2]; }
static void sleep(SlPage* g)
{
	u8 st2 = 0, v;
	u32 e[4] = {0}, x = 0;
	u16 rc = R16(0x04000134), kc = R16(0x04000132);
	rtcReadRegister(1, &st2, 1);
	g->regs[0] = rc; g->regs[1] = st2; g->regs[3] = kc;
	g->rtc0 = clock_time();
	v = (st2 & 0xF0) | 1; rtcWriteRegister(1, &v, 1);           // interrupt 1 at the chosen frequency ...
	v = 1; rtcWriteRegister(4, &v, 1);                          // ... 1 Hz
	R16(0x04000134) = 0x8100;
	bool ok = edge(&x);                                         // the first may be a short one
	for (int i = 0; ok && i < 4; i++) ok = edge(&e[i]);
	for (int i = 0; i < 4; i++) g->edge[i] = e[i];
	for (int i = 0; ok && i < 3; i++) { u32 d = e[i + 1] - e[i]; ok = d > SEC - SEC / 20 && d < SEC + SEC / 20; }
	if (ok) {
		g->ok = 1;
		g->phase = SL_READY;
		for (u32 t0 = now(); !g->go;) if (now() - t0 > SEC) { ok = false; break; }
	}
	if (ok) {                                                   // a frame behind the last interrupt; the order of calico's own pmEnterSleep
		u32 ie = R32(0x04000210), ime = R32(0x04000208);
		R32(0x04000208) = 0;
		u8 pm = pmicReadRegister(PmicReg_Control);
		g->regs[2] = pm;
		pmicWriteRegister(PmicReg_Control, 0x10);               // backlights and sound off, the light blinks
		R16(0x04000132) = 0x43FF;                               // any key
		R32(0x04000214) = IRQ_WAKE;
		R32(0x04000210) = IRQ_WAKE;
		R32(0x04000208) = 1;
		g->vc_in = R16(0x04000006);
		g->phase = SL_IN;
		u32 t0 = now();
		while (now() - t0 < 2000) {}                            // the ARM9 has seen it
		g->t_in = now();
		svcSleep();
		g->t_out = now();
		g->phase = SL_OUT;
		g->vc_out = R16(0x04000006);
		R32(0x04000208) = 0;
		g->ifl = R32(0x04000214) & IRQ_WAKE;
		R16(0x04000132) = kc;
		R32(0x04000214) = IRQ_WAKE;
		R32(0x04000210) = ie;
		R32(0x04000208) = ime;
		pmicWriteRegister(PmicReg_Control, pm);
		if (edge(&x)) g->t_next = x;
		g->ok = 3;
	}
	v = 0; rtcWriteRegister(4, &v, 1);
	rtcWriteRegister(1, &st2, 1);
	R16(0x04000134) = rc;
	R32(0x04000214) = 1u << 7;
	g->rtc1 = clock_time();
	g->phase = SL_END;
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
	R16(0x04000102) = 0; R16(0x04000106) = 0; R16(0x04000100) = 0; R16(0x04000104) = 0;
	R16(0x04000106) = 0x84; R16(0x04000102) = 0x80;
	static u32 slots[4];
	static Mailbox mb;
	mailboxPrepare(&mb, slots, 4);
	pxiSetMailbox(PxiChannel_User0, &mb);
	while (pmMainLoop()) {
		u32 msg;
		while (mailboxTryRecv(&mb, &msg)) {
			if (msg >> 24 != 2) continue;
			u32 m = *(volatile u32*)msg;
			ArmIrqState st = armIrqLockByPsr();
			if (m == g_bo_magic) bo_session((void*)msg);
			else if (m == g_is_magic) is_session((void*)msg);
			else if (m == g_ds_magic) ds_command((void*)msg);
			else if (m == SL_MAGIC) sleep((SlPage*)msg);
			armIrqUnlockByPsr(st);
			if (m == g_ds_magic) pxiSend(PxiChannel_User0, 1);
		}
		threadIrqWait(true, IRQ_VBLANK);
	}
	return 0;
}
