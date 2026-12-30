// dstrip, interrupts right behind a store that forbids them. The ARM9 stores 0 to IME (or 0 to IE, or takes the request back in IF) at every
// ARM9 clock around the moment timer 2 asks for an interrupt. Does it still come behind the store, and how many instructions behind?
// The DS: at most one instruction behind it, and with a DMA running right behind it.
#include "trip.h"
#include <stdio.h>
void part_ime(void)
{
	static const struct { const char* n; u32 reg, val; } c[] = { { "ime", 0x04000208, 0 }, { "ie", 0x04000210, 0 }, { "if", 0x04000214, 0x20 } };
	static u32 dst[64] __attribute__((aligned(32)));
	header("trip_ime.csv", "store,dma,k,rep,at,after\n");
	for (int i = 0; i < 6; i++) {
		char key[16];
		bool dma = i >= 3;
		snprintf(key, sizeof key, "irq_%s%s", c[i % 3].n, dma ? "_dma" : "");
		if (!step(key)) continue;
		Buf b = {0};
		s32 far = 0;
		REG32(0x040000D4) = 0x02000000; REG32(0x040000D8) = (u32)dst;
		DC_FlushRange(dst, sizeof dst);
		for (int k = 0; k <= IME_K; k++) for (int r = 0; r < 2; r++) {
			u32 after;
			s32 at = ime_try(k, c[i % 3].reg, c[i % 3].val, dma, &after);
			buf_printf(&b, "%s,%d,%d,%d,%ld,%lu\n", c[i % 3].n, dma, k, r, (long)at, (unsigned long)after);
			if (at > far) far = at;
		}
		DC_InvalidateRange(dst, sizeof dst);
		iprintf("%s: %s, up to %ld\n", key, far > 0 ? "comes behind it" : "never behind it", (long)far);
		step_end(key, "trip_ime.csv", &b);
	}
}
