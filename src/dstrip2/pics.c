// dstrip2, the pictures: panels.c draws them, each three times: after a frame that leaves no mask bit behind, after itself, and after itself and a
// frame of plain polygons. Every picture goes to a file; its lines' checksums go to d2_rows.csv (a Pocket's save keeps only those).
#include "d2.h"
#include "panels.h"
#include <stdio.h>
#include <stdlib.h>
#define CAPB ((vu16*)0x06820000)
static bool list(void (*draw)(void), u32 next)                // draws a frame; `next`: SWAP_BUFFERS' flags, for the frame after it
{
	draw();
	return gxp_wait_idle() && gxp_swap(next);
}
static bool shot(const Panel* p, int run, u32* count)
{
	R_DISP3DCNT = p->disp3d | 3u << 12;
	REG16(0x04000340) = p->ref;
	bool ok = gxp_swap(1) && list(frame_reset, p->swap);
	if (run) ok = ok && list(p->draw, run == 2 ? 1 : p->swap);
	if (run == 2) ok = ok && list(frame_plain, p->swap);
	if (ok) { p->draw(); ok = gxp_wait_idle(); }
	*count = gxp_ramcount();
	ok = ok && gxp_swap(p->swap);                             // back at the start of VBlank: the next picture on the screen is this one
	if (ok) {
		gxp_capture_start(1);
		for (u32 t0 = now32(); !gxp_capture_done();) if (now32() - t0 > SEC / 10) { R_DISPCAP = 0; return false; }
	}
	return ok;
}
void part_pics(void)
{
	header("d2_rows.csv", "picture,run,line,crc16\n");
	header("d2_pics.csv", "picture,run,ok,polygons,vertices,timeouts\n");
	R_VRAMCNT(0) = R_VRAMCNT(1) = 0x80;
	R_VRAMCNT(4) = 0x80;
	for (int i = 0; i < 128; i++) ((vu16*)0x06800000)[i] = (u16)(((i * 2 & 31) << 3 | 1) | ((i * 2 + 1) & 31) << 11 | 1 << 8);   // A5I3: the alpha is the column
	for (int i = 0; i < 8; i++) ((vu16*)0x06880000)[i] = i == 1 ? 0x7FFF : 0;
	R_VRAMCNT(0) = 0x83;                                        // texture
	R_VRAMCNT(4) = 0x83;                                        // texture palette
	R_DISPCNT = 1u << 16 | 1u << 3 | 1u << 8;
	REG32(0x04000350) = 63u << 24 | 31u << 16;
	REG32(0x04000354) = 0x7FFF;
	gxp_reset_geometry();
	gxp_put(0x60, 255u << 16 | 191u << 24);
	u16* m = malloc(256 * 192 * 2);
	for (int k = 0; m && k < g_panels; k++) for (int r = 0; r < 3; r++) {
		char key[24], file[24];
		snprintf(key, sizeof key, "pic_%s%d", g_panel[k].name, r);
		snprintf(file, sizeof file, "d2_%s%d.bin", g_panel[k].name, r);
		if (!step(key)) continue;
		if (!r) iprintf("picture %d of %d: %s\n", k + 1, g_panels, g_panel[k].name);
		u32 count = 0;
		bool ok = shot(&g_panel[k], r, &count);
		Buf a = {0}, b = {0};
		buf_printf(&a, "%s,%d,%d,%lu,%lu,%lu\n", g_panel[k].name, r, ok, (unsigned long)(count & 0xFFF), (unsigned long)(count >> 16 & 0x1FFF), (unsigned long)gxp_timeouts);
		buf_append(&a, "d2_pics.csv");
		if (ok) {
			for (int i = 0; i < 256 * 192; i++) m[i] = CAPB[i];
			for (int y = 0; y < 192; y++) {
				u16 c = 0xFFFF;
				const u8* q = (const u8*)&m[256 * y];
				for (int i = 0; i < 512; i++) { c = (u16)(c << 8 | c >> 8); c ^= q[i]; c ^= (c & 0xFF) >> 4; c ^= (u16)(c << 12); c ^= (u16)((c & 0xFF) << 5); }
				buf_printf(&b, "%s,%d,%d,%04x\n", g_panel[k].name, r, y, c);
			}
			hw_write(file, m, 256 * 192 * 2);
		} else iprintf("NO PICTURE\n");
		step_end(key, "d2_rows.csv", &b);
	}
	free(m);
	R_DISPCNT = 1u << 16;
}
