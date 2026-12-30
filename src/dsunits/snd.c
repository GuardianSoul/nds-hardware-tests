// dsunits, sound part (calico's sound API, as sndq): does a long ARM9 DMA ever starve a sound channel, and what do
// the ARM9's own memory kernels cost while channels play? Capture buffers are whole cache lines (sndq run 31).
#include "dsunits.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NS 4096                        // captured samples (32,768 a second: 125 ms)
#define CT 512                         // capture and channel timer
#define SENT 0x5A5A5A5Au
static s16 s_ramp[1024] __attribute__((aligned(32)));
static s16 s_noise[2048] __attribute__((aligned(32)));
static u32 s_cap[NS / 2] __attribute__((aligned(32)));
static u32 s_zero[8] __attribute__((aligned(32)));
static u32 s_src[8192] __attribute__((aligned(32))), s_dst[8192] __attribute__((aligned(32)));

static void spin(u32 cyc) { u32 t0 = now32(); while (now32() - t0 < cyc) {} }

static void chans(int n, int timer)    // channels 0..n-1 looping over main RAM; inaudible (volume 0) but fetching
{
	for (int c = 0; c < 16; c++) if (c < n)
		soundPreparePcm(c, 0, 64, timer, SoundMode_Repeat, SoundFmt_Pcm16, s_noise, 0, sizeof s_noise / 4);
}

static void starve(void)
{
	static const struct { const char* n; int ch, tm, dma; } cs[] = {
		{ "snd1_idle", 1, 512, 0 }, { "snd1_dma_main", 1, 512, 1 }, { "snd1_dma_vram", 1, 512, 2 },
		{ "snd16_idle", 16, 256, 0 }, { "snd16_dma_main", 16, 256, 1 }, { "snd16_dma_vram", 16, 256, 2 } };
	hw_csv_header("dsunits_snd.csv", "case,index,value\n");
	for (unsigned k = 0; k < sizeof cs / sizeof cs[0]; k++) {
		if (!step(cs[k].n)) continue;
		for (int i = 0; i < NS / 2; i++) s_cap[i] = SENT;
		DC_FlushRange(s_cap, sizeof s_cap);
		soundStop(0x3FFFF);
		// channels 0-3 not under test must run silent at the capture timer (sndcap)
		for (int c = 0; c < 4; c++) soundPreparePcm(c, 0, 64, CT, SoundMode_Repeat, SoundFmt_Pcm16, s_zero, 0, 4);
		if (cs[k].ch > 4) for (int c = 5; c < cs[k].ch; c++)
			soundPreparePcm(c, 0, 64, cs[k].tm, SoundMode_Repeat, SoundFmt_Pcm16, s_noise, 0, sizeof s_noise / 4);
		soundPreparePcm(4, 127 << 4, 0, CT, SoundMode_Repeat, SoundFmt_Pcm16, s_ramp, 0, sizeof s_ramp / 4);   // left only
		soundPrepareCap(0, SoundCapDst_ChBNormal, SoundCapSrc_Mixer, false, SoundCapFmt_Pcm16, s_cap, NS / 2);
		u32 t0 = now32(), dmas = 0, lim = 4u * NS * CT * 2;
		soundStart((cs[k].ch > 4 ? 0xFFFF : 0x1F) | (1u << 16));
		bool ok = true;
		for (;;) {
			if (cs[k].dma) {                 // back to back: 8,192 words each
				if (bus_dma(3, cs[k].dma == 2 ? 0x06820000 : (u32)s_src, (u32)s_dst, (1u << 26) | 8192) == ~0u) { ok = false; break; }
				dmas++;
			} else spin(20000);
			DC_InvalidateRange(&s_cap[NS / 2 - 8], 32);
			if (s_cap[NS / 2 - 1] != SENT) break;
			if (now32() - t0 > lim) { ok = false; break; }
		}
		u32 t = now32() - t0;
		soundStop(0x3FFFF);
		spin(70000);
		DC_InvalidateRange(s_cap, sizeof s_cap);
		// the ramp steps by 32 a sample (wraps every 1,024): any other step is a late or repeated fetch
		const s16* p = (const s16*)s_cap;
		int breaks = 0, first = -1;
		s32 st = 0;
		for (int i = 128; i + 1 < NS; i++) {
			s32 d = p[i + 1] - p[i];
			if (i == 128) st = d;
			if (d != st && !(d < -20000)) { breaks++; if (first < 0) first = i; }
		}
		Buf b = {0};
		buf_printf(&b, "%s_ok,0,%d\n%s_cycles,0,%lu\n%s_dmas,0,%lu\n%s_step,0,%ld\n%s_breaks,0,%d\n%s_first_break,0,%d\n%s_crc,0,%u\n",
		           cs[k].n, ok, cs[k].n, (unsigned long)t, cs[k].n, (unsigned long)dmas, cs[k].n, (long)st, cs[k].n, breaks,
		           cs[k].n, first, cs[k].n, crc16(s_cap, sizeof s_cap, 0xFFFF));
		if (!hw_save_ok) {
			char fn[40]; snprintf(fn, sizeof fn, "dsunits_%s.bin", cs[k].n);
			hw_write(fn, s_cap, sizeof s_cap);
		}
		step_end(cs[k].n, "dsunits_snd.csv", &b);
	}
}

static volatile u32 s_sink;
#define KERN __attribute__((noinline, aligned(32)))   // the same place in a cache line in every build
static KERN u32 k_miss(void)
{
	DC_FlushRange(s_src, sizeof s_src);
	const volatile u32* p = s_src; u32 a = 0, t0 = now32();
	for (int i = 0; i < 1024; i++) a += p[i * 8];
	u32 t = now32() - t0; s_sink = a; return t;
}
static u32 k_dma(void) { return bus_dma(3, (u32)s_src, (u32)s_dst, (1u << 26) | 4096); }
static u32 k_vram(void) { return bus_dma(3, (u32)s_src, 0x06860000, (1u << 26) | 4096); }
static KERN u32 k_alu(void)
{
	u32 a = 1, b = 3, t0 = now32();
	for (int i = 0; i < 4096; i++) { a = a * 5 + b; b ^= a >> 3; }
	u32 t = now32() - t0; s_sink = a + b; return t;
}
static void cost(void)
{
	static const struct { const char* n; int ch, tm; } ld[] = {
		{ "cpu_snd0", 0, 512 }, { "cpu_snd16_t512", 16, 512 }, { "cpu_snd16_t128", 16, 128 } };
	static const struct { const char* n; u32 (*f)(void); } ks[] = {
		{ "miss1024", k_miss }, { "dma_main4096", k_dma }, { "dma_vram4096", k_vram }, { "alu4096", k_alu } };
	for (int l = 0; l < 3; l++) {
		if (!step(ld[l].n)) continue;
		soundStop(0x3FFFF);
		chans(ld[l].ch, ld[l].tm);
		if (ld[l].ch) soundStart(0xFFFF);
		spin(100000);
		Buf b = {0};
		for (unsigned k = 0; k < sizeof ks / sizeof ks[0]; k++) {
			u32 mn = ~0u; u64 sum = 0;
			ks[k].f();
			for (int r = 0; r < 16; r++) { u32 t = ks[k].f(); if (t < mn) mn = t; sum += t; }
			buf_printf(&b, "%s_%s_min,0,%lu\n%s_%s_avg,0,%lu\n", ld[l].n, ks[k].n, (unsigned long)mn, ld[l].n, ks[k].n, (unsigned long)(sum / 16));
		}
		soundStop(0x3FFFF);
		step_end(ld[l].n, "dsunits_snd.csv", &b);
	}
}

void part_snd(void)
{
	soundInit();
	soundPowerOn();
	soundSetMixerConfig(SoundOutSrc_Mixer, SoundOutSrc_Mixer, false, false);
	soundSetMixerVolume(127);
	spin(33514 * 20);
	for (int i = 0; i < 1024; i++) s_ramp[i] = (s16)(i * 32 - 16384);
	g_seed = 0x5EED;
	for (int i = 0; i < 2048; i++) s_noise[i] = (s16)rnd();
	DC_FlushRange(s_ramp, sizeof s_ramp); DC_FlushRange(s_noise, sizeof s_noise); DC_FlushRange(s_zero, sizeof s_zero);
	R_VRAMCNT(1) = 0x80; R_VRAMCNT(3) = 0x80;
	starve();
	cost();
	soundStop(0x3FFFF);
}
