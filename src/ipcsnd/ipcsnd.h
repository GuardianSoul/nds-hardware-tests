// ipcsnd: what both CPUs' programs share (main.c has the probe's description).
#pragma once
#define IS_CH PxiChannel_User0
#define IS_MAGIC 0x49534E44u
#define SEC 33513982u
#define IO8(a) (*(volatile u8*)(a))
#define IO16(a) (*(volatile u16*)(a))
#define IO32(a) (*(volatile u32*)(a))
#define FCNT IO16(0x04000184)                      // IPCFIFOCNT
#define F_ON 0xC008u                               // enable, clear the error flag, clear the own send FIFO; no interrupts
#define F_RUN 0xC000u                              // the same without the clear
#define F_OFF 0x4000u

#define NCAP 512u                                  // captured samples, one every CAPT * 2 = 1,024 cycles
#define CAPT 512u
#define GUARD 8u                                   // words before and after a sample's own
#define MARK 0x4000                                // the marker channel's level; half of it from the moment busy goes off

// commands to the ARM7, one at a time through the page: the ARM9 raises seq, the ARM7 does it and copies seq to ack
enum { C_CNT, C_PUSH, C_READ, C_SND, C_EXIT };
enum { FMT_PCM8, FMT_PCM16, FMT_ADPCM };
typedef struct { u32 on, fmt, pnt, len, timer, loop, hold, mixer; } Snd;      // on 0: the channel is never started; len and pnt in words
typedef volatile struct {
	u32 magic, seq, ack, cmd, n, val;
	Snd s;
	u32 r[24];                                     // the ARM7's answer
	u32 zero[4], mark[4];
	u32 smp[GUARD + 8 + GUARD] __attribute__((aligned(32)));
	s16 cap[2][NCAP] __attribute__((aligned(32)));
	u32 end[8];                                    // behind the captures: must stay as it was
} Page;                                            // in main RAM, uncached on the ARM9

static inline u32 now(void)
{
	u32 h = IO16(0x04000104), l = IO16(0x04000100), h2 = IO16(0x04000104);
	if (h != h2) { l = IO16(0x04000100); h = h2; }
	return h << 16 | l;
}
// the FIFO, the same on both CPUs; r[0..n-1] the words read, r[20] IPCFIFOCNT behind them
static inline u32 fifo_op(u32 cmd, u32 n, u32 val, volatile u32* r)
{
	u32 k = 0;
	if (cmd == C_CNT) FCNT = val;
	else if (cmd == C_PUSH) for (u32 i = 0; i < n; i++) IO32(0x04000188) = val + i;
	else for (; k < n && k < 20; k++) r[k] = IO32(0x04100000);
	return FCNT;
}
