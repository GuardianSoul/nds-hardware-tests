// busorder, the ARM9's timed part: ITCM code, its data in ITCM and DTCM (the stack), so main RAM sees only the access under test.
#include "run.h"
#define SLED 2
#define SLEDSH 3
#define CPU9
#define NEARDATA __attribute__((section(".itcm")))
#define SEC_MAIN
#define DMA_VBL (1u << 27)
extern volatile u32 __irq_vector[];
#define IRQ_VEC (__irq_vector[0])
// calico takes the ARM9's interrupts at address 0 itself; for the test they go through the BIOS, as in games (control register, bit 13)
#define IRQ_BIOS_ON u32 ctl; asm volatile("mrc p15, 0, %0, c1, c0, 0" : "=r"(ctl)); asm volatile("mcr p15, 0, %0, c1, c0, 0" :: "r"(ctl | 1u << 13))
#define IRQ_BIOS_OFF asm volatile("mcr p15, 0, %0, c1, c0, 0" :: "r"(ctl))
#include "core.h"

#define FLUSH_LINE(a) asm volatile("mcr p15, 0, %0, c7, c6, 1" :: "r"(a) : "memory")
u32 g_off NEARDATA, g_err NEARDATA;
bool g_dead NEARDATA;
static u32 s_edge NEARDATA, s_line NEARDATA;       // a line's start on this CPU's timer, and which line

static void send(Page* g, u32 cmd, u32 t) { g->cmd = cmd; g->t = t + g_off; g->seq++; }
static bool answer(Page* g)
{
	u32 t0 = now(), s = g->seq;
	while (g->ack != s) {
		if (now() - t0 > 33513982u) { g_dead = true; g_err++; return false; }
		for (u32 t = now(); now() - t < 60;) {}
	}
	return true;
}
bool bo_calibrate(Page* g, u32* info)
{
	if (g_dead) return false;
	ArmIrqState st = armIrqLockByPsr();
	g_off = 0;
	u32 t1 = now();
	send(g, C_TIME, 0);
	bool ok = true;
	for (u32 s = g->seq; g->ack != s;) if (now() - t1 > 33513982u) { g_dead = true; g_err++; ok = false; break; }
	u32 t2 = now(), l9, l7, c9 = 0;
	if (ok) {
		s32 rough = (s32)(g->r[0] - t1 - (t2 - t1) / 2);
		send(g, C_EDGE, 0);
		u32 e9 = line_edge(&l9, &c9);
		ok = answer(g);
		if (ok) {
			u32 e7 = g->r[0]; l7 = g->r[1];
			s32 d = (s32)(e7 - e9) - (s32)((l7 + 263 - l9) % 263 * LINE_CYC);
			while (d - rough > (s32)FRAME_CYC / 2) d -= FRAME_CYC;     // whole frames apart
			while (rough - d > (s32)FRAME_CYC / 2) d += FRAME_CYC;
			if (d - rough > 400 || rough - d > 400) d = rough;         // no clean edge on one of them
			g_off = (u32)d; s_edge = e9; s_line = l9;
			u32 v[8] = { (u32)rough, e9, l9, c9, e7, l7, g->r[2], (u32)d };
			for (int i = 0; i < 8; i++) info[i] = v[i];
			ok = c9 && v[6];
		}
	}
	armIrqUnlockByPsr(st);
	return ok;
}
static u32 next_vblank(u32 lead)                                  // on this CPU's timer; the lines never drift against it
{
	u32 t = s_edge + (192 + 263 - s_line) % 263 * LINE_CYC, n = now() + lead;
	t += (n - t) / FRAME_CYC * FRAME_CYC;
	while ((s32)(t - n) < 0) t += FRAME_CYC;
	return t;
}

#define LEAD 2500                                                 // the ARM7 has read its order and waits for its time long before this
bool bo_pair(Page* g, u32 op9, u32 op7, s32 k, u32 dma9, u32 dma7, u32 dst, Shot* a, Shot* b)
{
	if (g_dead) return false;
	ArmIrqState st = armIrqLockByPsr();
	u32 p = (u32)g->line;
	for (u32 i = 0; i < 8; i++) g->line[i] = 0xAA00 + i;
	if (op9 == OP_FILL) { p -= 0x00400000; FLUSH_LINE(p); }
	g->op = op7; g->p = (u32)g->line; g->val = 0x7000; g->sad = dma7; g->dad = dst + 1024;
	u32 t = now() + LEAD;
	send(g, C_SHOT, t + k);
	shot(op9, t, p, 0x9000, dma9, dst, a);
	bool ok = answer(g);
	b->before = g->r[0]; b->after = g->r[1]; b->late = g->r[2];
	a->before -= t; b->before -= g->r[3]; a->after -= t; b->after -= g->r[3];
	a->res = b->res = 0;                                          // bit i: word i holds the other CPU's value (res of the reader) ...
	for (u32 i = 0; i < 8; i++) {
		b->v[i] = g->r[4 + i];
		if (a->v[i] == 0x7000 + i) a->res |= 1u << i;
		if (b->v[i] == 0x9000 + i) b->res |= 1u << i;
		u32 w = g->line[i];                                        // ... 8 + i: main RAM ends with the ARM9's, 16 + i: with the ARM7's
		if (w == 0x9000 + i) a->res |= 0x100u << i;
		if (w == 0x7000 + i) a->res |= 0x10000u << i;
	}
	armIrqUnlockByPsr(st);
	return ok;
}
bool bo_rate(Page* g, u32 op9, u32 op7, u32 len, const u32* adr, Rate* a, Rate* b)   // adr: fills, DMA source, target, VRAM; the ARM7's source, target
{
	if (g_dead) return false;
	ArmIrqState st = armIrqLockByPsr();
	g->op = op7; g->len = len; g->p = (u32)g->own7; g->sad = adr[4]; g->dad = adr[5];
	u32 t = now() + LEAD;
	send(g, C_RATE, t);
	rate(op9, t, len, op9 == R_CODE ? adr[0] : (u32)g->own9, adr[1], op9 == R_DMAV ? adr[3] : adr[2], a);
	bool ok = answer(g);
	b->n = g->r[0]; b->t = g->r[1]; b->max = g->r[2]; b->first = g->r[3];
	armIrqUnlockByPsr(st);
	return ok;
}
bool bo_sound(Page* g, u32 on, u32 src)
{
	if (g_dead) return false;
	g->op = on; g->sad = src;
	send(g, C_SOUND, 0);
	return answer(g);
}
static void put(volatile void* d, const void* s, u32 n) { for (u32 i = 0; i < n / 4; i++) ((volatile u32*)d)[i] = ((const u32*)s)[i]; }
bool bo_evdma(Page* g, const EvDma* e9, const EvDma* e7, u32* r9, u32* r7)
{
	if (g_dead) return false;
	ArmIrqState st = armIrqLockByPsr();
	put(&g->ed, e7, sizeof *e7);
	EvDma e = *e9;                                                // from main RAM to the stack: not while the DMA runs
	u32 t = next_vblank(9000);
	send(g, C_EVDMA, t);
	ev_dma(t, &e, r9);
	bool ok = answer(g);
	for (u32 i = 0; i < 3; i++) r7[i] = g->r[i];
	r9[3] = (u16)t; r7[3] = (u16)(t + g_off);
	armIrqUnlockByPsr(st);
	return ok;
}
bool bo_evirq(Page* g, const EvIrq* e9, const EvIrq* e7, IrqLog* l9, IrqLog* l7)
{
	if (g_dead) return false;
	ArmIrqState st = armIrqLockByPsr();
	put(&g->ei, e7, sizeof *e7);
	EvIrq e = *e9;
	u32 t = next_vblank(12000);
	send(g, C_EVIRQ, t);
	ev_irq(t, &e);
	bool ok = answer(g);
	*l9 = s_log;
	l7->n = g->r[0];
	for (u32 i = 0; i < 8; i++) {
		l7->e[i][0] = g->r[1 + 2 * i]; l7->e[i][1] = (u16)(g->r[2 + 2 * i] - t - g_off);
		l9->e[i][1] = (u16)(l9->e[i][1] - t);
	}
	armIrqUnlockByPsr(st);
	return ok;
}
bool bo_flag(Page* g, s32 k, u32 reg, u32* v9, u32* v7)
{
	if (g_dead) return false;
	ArmIrqState st = armIrqLockByPsr();
	Shot s;
	g->val = (u32)k; g->p = reg;
	u32 t = next_vblank(9000);
	send(g, C_FLAG, t);
	ev_flag(t, k, reg, &s);
	bool ok = answer(g) && !s.late && !g->r[1];
	*v9 = s.v[0]; *v7 = g->r[0];
	armIrqUnlockByPsr(st);
	return ok;
}
void bo_exit(Page* g) { if (!g_dead) { send(g, C_EXIT, 0); answer(g); } }
