// dsunits: the block the ARM9 hands to dsunits' ARM7 (arm7.c) over PXI user channel 0. The packet is the block's address.
#pragma once
#define A7U_CH PxiChannel_User0
#define A7U_MAGIC 0x55543741u
#define A7U_N 512
enum { A7U_SPI = 1, A7U_IRQ, A7U_SOUND, A7U_SWP, A7U_LOAD };   // SWP: v = page, n, mode, role; back: SR_* (swplock.h)
// A7U_LOAD (a7load.c): v = ready word, mode, system cycles, address; back: accesses, cycles. It sets the ready word, waits A7LD_LEAD
// cycles in WRAM and then uses main RAM for that long, by its own timer.
enum { A7LD_IDLE, A7LD_SPACED, A7LD_CODE, A7LD_BACK, A7LD_MODES };   // WRAM only; a load every 21 cycles; code in main RAM; load after load
#define A7LD_LEAD 4000u
// One sound case. Unit u captures channel 2u (a) with channel 2u + 1 (b) beside it; the other unit records the mixer.
typedef struct {
	s16 a, b;          // constant 16-bit levels
	u8 unit, cfg;      // cfg: SNDCAPxCNT bits 0-3 (add, channel source, one-shot, 8 bits)
	u8 va, vb;         // volumes 0-127
	u8 a_mode;         // 0 looping, 1 off, 2 a one-shot that has ended, 3 the same with the hold bit;
	                   // looping, then stopped by hand: 4 with the hold bit in the same write, 5 without it, 6 without it and the bit set
	                   // later; an ended one-shot with the hold bit: 7 the bit cleared, 8 the volume changed to 64; 9: 4, then the bit cleared;
	                   // 10: the control, left playing
	u8 pad[3];
} A7Snd;
typedef struct { s16 v, flat, w, wflat; } A7SndRes;   // the unit's and the mixer's last sample; flat: 1 = the last 24 are equal
typedef struct {
	u32 magic, cmd, n, done;
	union { A7Snd snd[64]; s32 v[A7U_N]; } u;
	A7SndRes res[64];
} A7Block;
#ifdef ARM9
A7Block* a7_block(void);        // fill it, then
void a7_send(int cmd, int n);
bool a7_wait(u32 limit);        // the ARM7's answer within `limit` system cycles; the block then holds it
#endif
