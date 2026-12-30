# What the tests show

Behavior and timing measured on a real Nintendo DS and DS Lite. "Cycles" are system cycles (33.51 MHz) unless a rule says ARM9
cycles (67.03 MHz). The melonDS column is what melonDS did when the rule was found; newer versions can differ. Names like
`DS_STRIPCLIP` are labels for a rule. "Run N" is the number of a hardware run; the files it left are in `results/ds`.


## ARM9: timing, caches and write buffer

| | On the DS | Measured by | melonDS |
| --- | --- | --- | --- |
| R82 | D-cache hit load 0.54 system cycles (LDR/H/B); LDM8/STM8 hit 4.16/4.19; write-back store hit 1.03 | run 4 (memtime) | 1.53; 5.13; 1.53 |
| R83 | ARM9 C0B0 sequential LDM8:23.13 system cycles per LDM; raw5949/23709ticks for256/1024, ITCM post-index r2–r9 body | run35 | — |
| R84 | ARM9 ordinary I/O reads and io_bg0ofs stores:4.03SYS; run35 store8/16/32 all1061/4157ticks at256/1024 | DSrun35; STR to BG0HOFS again 4.00, dsunits, 2026-12-22 | not the timing target |
| R86 | Line fill on a load miss 23 system cycles (46 ARM9), whichever word missed (0, 3, 4, 7 alike); the line's other word then +2 ARM9 cycles: no critical-word gain | run 4 (memtime), run 22 | 1.52 (no miss cost) |
| R87 | Write-through or missing stores go to the bus: 9.0 (8.0 for 16/8-bit) system cycles; no write-allocate; STR to the C=1 B=1 main RAM region 18 ARM9 cycles | run 4 (memtime), run 22 | 1.52–3.07 |
| R88 | Store then load, same word: 33 system cycles | run 4 (memtime) | 3.03 |
| R89 | ITCM data load/store 1.04 system cycles; ITCM LDM8/STM8 5.16; palette LDR 5.70, STM8 21.2 | run 4 (memtime) | 0.53; 4.13; 5.03/19.1 |
| R90 | I-fetch from main RAM, I-cache warm/cold (4 KiB NOP sled): 2.08 / 2.88 system cycles per NOP | run 4 (memtime) | 0.63 |
| R91 | ALU, SMULBB, Thumb ALU 1 ARM9 cycle; ADD with register shift, MUL, MLA, B not taken 2; MUL dependent, SMULL 3; B taken (ARM and Thumb) 3 | run 22 | 1.32 / 2.32 / 4.32 (taken) |
| R92 | LDR from DTCM 2 cycles, plus a 1-cycle interlock when the next instruction uses it; LDR main-RAM hit then use 3 | run 22 | 2.57; 4.07 |
| R93 | ARM9 STR / STRH to VRAM: about 10 / 8 ARM9 cycles, unbuffered (region 0: uncached, no write buffer); NOPs after a store add fully (STR + 4 NOPs 14) | run 22 | 10.07 / 8.07, 15.07 |
| R94 | ARM9 caches: D 4 KiB, I 8 KiB, 4-way, 32-byte lines (CP15 cache type 0x0F0D2112; 32 / 64 sets). A line fill costs 19 (D) / 22 (I) system cycles more than a hit in this probe | run 36 | cache type the same; no cache timing |
| R95 | Round-robin replacement (CP15 c1 bit 14 = 1, as MKDS 0x0005707D and calico set it): one 2-bit counter per cache, stepped by every line fill in any set; a fill takes the counter's way even when its set has empty ways. Consequences: a line goes after 4 fills of any set (inter-set fills count), and a sweep of consecutive lines keeps one way's worth (D 1 KiB, I 2 KiB): line i and i + 32 (D) / i + 64 (I) land on the same way | run 36 | no cache model |
| R96 | Random replacement (RR = 0): victim way random, empty ways not preferred (a line survives each later fill of its set with ~3/4 probability) | run 36 | no cache model |
| R97 | ARM9 write buffer (C0B1, C1B0 hit or miss, C1B1 miss: all alike): a main-RAM store issues in 1 system cycle and drains about 8 later. Independent work after it overlaps the drain (16 ARM9 cycles hide it all). C0B0 stalls 7–9 per store | run 35 | no buffer: uncached 9, cached 1–1.5, no overlap |
| R98 | Write buffer: 10 back-to-back word stores issue without a stall (1 system cycle each); the 11th waits, and each one after it costs 9 (stall 9K − 82 for K ≥ 11). Drain 9 system cycles per word (STRH/STRB ~8), the same rate as unbuffered: no extra bandwidth. No merging: one word, consecutive words and separate lines cost the same | run 35, run 36 | none |
| R99 | A D-cache line fill behind a pending buffered store waits for the store to drain first (+9, or +7 after 4 NOPs); an uncached I/O read (TM0) waits for the buffer too. DTCM and cache-hit loads don't wait (STR + LDR + 32 NOPs: +1, not +8) | run 35, run 36 | no ordering cost |
| R394 | D-cache dirty granularity: a dirty bit per half-line (words 0-3, 4-7); a write-back (clean, clean+invalidate, eviction) writes only the dirty halves, so a DMA into the clean half of a dirty line survives, while a dirty half overwrites DMA data in its own words | DS 2026-11-14 (hdirty v1): lo and hi 8/8 DMA words kept, control (both halves dirty) 0/8 kept / 8/8 old, for clean, clean+invalidate and eviction; CPU words in RAM 8/8; 0 DMA timeouts | no cache contents: every DMA survives, control too |
| R396 | Data an HBlank DMA writes into BG VRAM at line y's HBlank shows from line y + 1 (the line is drawn before its HBlank) | DS: 184 of 184 lines, a bitmap entry and the backdrop color, dots 0, 128 and 254 (dsunits, 2026-12-22). Before that melonDS-derived | the same |
| R397 | A read of a geometry result register (CLIPMTX_RESULT, VECMTX_RESULT, POS_RESULT, VEC_RESULT, GXSTAT's BOX_TEST bit) never waits for the engine: it costs what it costs on an idle engine and returns the register's value of that moment (the old result while the command that changes it is still queued; the new one once that command is done, whatever is queued after it) | DS 2026-11-14 (gxread v1): 100/100 cases, stall 0 everywhere (backlogs of 0–200 entries, up to 3,787 cycles ahead, a SWAP-held engine), old value behind every backlog, new once the matrix command is done with vertices still queued; BOX_TEST's GXSTAT bit 1 is old while bit 0 is set; repeat 2026-11-21 (identical in all 100 cases) | melonDS: the same (no wait, the value of the moment; one command from idle differs by its batched GX) |
| R402 | ARM9 uncached (C0B0 / C0B1) single main-RAM loads and stores: 9.03 / 9.00 system cycles (8.0x for halfwords and bytes) | run 4 (memtime), run 35 | — |
| R108 | After a CP15 write that removes the running code's execute permission, the instructions already fetched still run: MCR c1 turning the protection unit on (caches off) 3, MCR c5 with the code line in the I-cache 2, with the line being filled (cold) the rest of the 32-byte line (7); the next fetch aborts | run 36 | aborts only at the next branch |

## DMA and memory

| | On the DS | Measured by | melonDS |
| --- | --- | --- | --- |
| R413 | Divider and square root: busy for the same time with every operand; ready 27 / 59 NOPs (67 MHz) after the start for 32- / 64-bit divisions, 17 for a root. INT_MIN / -1 leaves remainder 0 | dsunits, 2026-12-22: 17 operand cases; the differences fit the documented 36 / 68 / 26 clocks | 2 NOPs earlier (25 / 57, 15); overflow keeps the old remainder |
| R128 | The ARM9 keeps running during an ARM9 DMA while it uses only ITCM/DTCM or cache hits (I and D); it's halted when it needs the bus (GBATEK's claim confirmed) | run 22 (dmacpu) | halts the ARM9 for any ARM9 DMA (CPUStop_DMA9) |
| R129 | Every ARM9 bus access waits for the whole running ARM9 DMA, with no interleaving: to the DMA's destination (run 22), and anywhere else in main RAM, its source included: D-cache fill, uncached load, I-cache fill, unbuffered store, I/O read, on main→main, main→VRAM and main→GXFIFO (run 37). ITCM code keeps running | run 22 (dmacpu collide), run 37 (dmaslip) | same (halt) |
| R130 | DMA3 main→GXFIFO (0x04000400) with four packed commands per word: 5.00 system cycles per word (1.25 per command) with the FIFO far from full; with one entry per word (NOP headers) 2.08 a word (run 37): the cost is per FIFO entry, not per word; main→GX command port 2.08, main→I/O (fixed) 2.07/2.06 per unit, the same as melonDS | run 35 | GXFIFO 2.00 |
| R131 | ARM9 STR to the GX FIFO or a command port (0x04000400-5FF) takes 4.00 system cycles like any I/O store, not posted: 4.00 / 4.00 / 5.00 / 6.00 / 8.00 / 12.00 a store with 0 / 1 / 2 / 4 / 8 / 16 NOPs between | dsunits, 2026-12-22: command port, GXFIFO and BG0HOFS alike, FIFO nearly empty **Card line:** dsunits `gxstr` 2026-12-22 (DS hardware): 4.00 / 4.00 / 5.00 / 6.00 / 8.00 / 12.00 system cycles with 0 / 1 / 2 / 4 / 8 / 16 NOPs behind each store, as BG0HOFS. Before: | — |
| R132 | DMA3 immediate per route: main→main 16/18 system cycles per unit, main→VRAM 2.07/3.15, … | run 4 (memtime); all routes with fills and fixed sources, 32 / 16 bits (dsunits, 2026-12-22): main→VRAM 3.15 / 2.07, fixed 11 / 9, fill 3.00 / 2.00; main→main 18 / 16, fixed 18 / 16, fill 3.07 / 2.05; main→palette 3.20 / 2.09, fixed 11 / 9, fill 3.00 / 2.00; main→OAM 2.08 / 2.09, fixed 10 / 9, fill 2.00 / 2.00 | same |
| R133 | HBlank DMA lands after the line's 2D latch: a table written by HBlank DMA to BG0HOFS shows entry y − 1 on line y (main RAM or VRAM source) | run 22 (lat2d) | same |
| R411 | ARM9 DMA start: an immediate DMA makes its first access 9 cycles after the store, the next DMA of a batch follows after 4 (16 with 7 more); HBlank DMA at 1,605 cycles of the line, every line, and up to 21 (one unit) later over a running main-to-main DMA3 | dsunits, 2026-12-22: timer reads by the DMA itself, 4 repeats; HBlank over 184 lines | 12, then 2 and 14; HBlank 1,610-1,613 |
| R412 | Two VRAM banks at one address: a read returns the OR of both, a write reaches both | dsunits, 2026-12-22: read 0FFF9235 from two patterns; both banks hold the word written | the same |

## Interrupts, timers and line timing

| | On the DS | Measured by | melonDS |
| --- | --- | --- | --- |
| R139 | HBlank flag (DISPSTAT bit 1) rises 1,604–1,608 system cycles after the VCOUNT change | run 22 | 1,582 |
| R140 | HBlank IRQ handler (calico dispatch) runs at about 1,640 cycles after the VCOUNT change | run 22 | 1,613 |
| R141 | ARM9 timer measurements only: prescalers run free: a start (or reload) doesn't reset the F/64, F/256, F/1024 phase (TM0 from 0xFFFF overflows 20–84 ticks after the start at F/64, 20–764 at F/1024); an F/1 timer counts from the start (TMCNT_L = reload + 6 on the next read). Cascade: no delay over melonDS's (immediate, within ~1 system cycle; run 36 openq: the read-order boundary at TM2 phase 4 as in melonDS) | run 30 | restarts the prescaler on start |
| R142 | 3D render time per line ≈ 8.0 system ticks per polygon + 0.99 per pixel (polygons under about 4 px wide cost as 4; a span's pixels are those its edges cross within the line, so a sloped edge adds a partly covered pixel), the renderer starting about 43 lines ahead; the cost is per line covered, short peaks are absorbed. Translucency, AA, edge, fog, W-buffer and toon add under 20 % at 75–85 % load; textures add nothing at the limit, even with a new VRAM block for every pixel; a triangle costs as a quad | run 24, run 44 | RDLINES constant 46, never underflows |
| R144 | An overloaded frame (underflow) shows exact lines down to where the renderer falls behind, then each line has only the polygons drawn so far, in list order; not the clear colour | run 24 | every line complete |
| R147 | GX drain time doesn't depend on the DMA's source (main RAM or VRAM) or packing (4 or 1 command per word) while the FIFO stays fed: the extra 8–36 % over melonDS is the commands' own cost on real mixes | run 29 | – |
| R150 | The renderer starts every frame on time, whether or not the last one finished: an overloaded frame doesn't delay the next one (each frame's top lines are exact and the partial lines below repeat frame after frame) | run 24: a static overloaded list rendered for 3 frames before the capture still shows exact top lines; a direct probe (an overloaded list, then a swap to a light one, the frame after captured) is proposed | never late |

## 2D engine

| | On the DS | Measured by | melonDS |
| --- | --- | --- | --- |
| R166 | BG scroll (BG0HOFS) written mid-line takes effect mid-line at the next 8-pixel tile boundary (about 6 cycles per pixel); after about 1,500 cycles into the line, from the next line | run 22 | whole line, latched at HBlank |
| R167 | Palette written mid-line takes effect per pixel, a few pixels after the BG fetch | run 22 | whole line |
| R168 | DISPCNT BG enable takes effect 3 lines later; the edge to 4 lines is at about the line boundary (2,121–2,139 → 3 lines in run 23, 2,122 → 4 in run 22) | run 22 | 2 lines (DispCntLatch) |
| R169 | POWCNT1 bit 15 (display swap: engine A to the upper screen) takes effect per scanline: set at line 96 and cleared at VBlank, each screen shows one engine above line 96 and the other below it; a write during line 0 applies to the whole frame; flipped every VBlank, both screens alternate | swapline v1 on the DS, 2026-11-07 (every write on its line: 96/192, 0/192): hold1 top A / bottom B; hold0 top B / bottom A; line96 top B over A, bottom A over B; line0 one engine per screen (top A); toggle both screens flicker | same (per scanline: `ScreenSwap` read in each `DrawScanline`) |
| R170 | BG0CNT map base takes effect mid-line at tile boundaries; MOSAIC per pixel | run 23 | whole line |
| R171 | WIN0H and the affine reference (BG2X) latch once per line near its end (about 2,050–2,120 cycles): a write in line n shows from n + 1 | run 23; BG2X / BG2Y written at 100-2,050: the next line shows exactly the written value, then + PB / PD a line (dsunits, 2026-12-22) | at HBlank |
| R172 | An OBJ change (OAM) written in line n shows from line n + 2 for OBJ 0. The DS reads OAM live, OBJ by OBJ, while it draws line n + 1 during line n: a late OBJ written early in the line shows on n + 1 | run 23; dsunits, 2026-12-22: OBJ 0 at 50-2,100 cycles: n + 2. OBJ 127 after hidden OBJs: n + 1 at 50, n + 2 from 400; after a full list of shown OBJs: n + 1 up to 1,000, n + 2 from 1,600. OBJ texels: n + 1 at 50, n + 2 from 400. OBJ palette: line n itself at 50-400, n + 1 from 1,000 | n + 1 before HBlank |
| R175 | A VRAMCNT write applies to the very next ARM9 VRAM access (0 NOPs), with no stall; an access to an unmapped VRAM address costs one tick (2 ARM9 cycles) less than one to a mapped bank | run 27 | immediate; mapped and unmapped cost the same |
| R176 | BLDCNT/BLDALPHA/BLDY/WININ/WINOUT, DISPCNT BG disable and forced blank take effect mid-line at the pixel being drawn | run 30 | per line |
| R177 | WIN0H and BG2X latch between 2,068 and 2,076 ticks after the VCOUNT change | run 30 | at HBlank |
| R178 | CPU loads from a displayed VRAM bank are slower during display (LDR +1.2, LDM8 +2.0 per word); other banks aren't | run 30; DMA3 (dsunits, 2026-12-22): the shown bank, 16 / 32 bits, write 2.69 / 4.08 against 2.13 / 3.21 idle, read 2.64 / 5.57 against 2.10 / 4.13; another bank as idle | flat |
| R409 | 2D: where only the backdrop shows, the backdrop is also its own second layer: with BLDCNT bit 5 (first target) and bit 13 (second target) set, alpha blending applies to it, color x (EVA + EVB) / 16 | dsunits, 2026-12-22: scene 28 of 48, the only one with both bits: backdrop (31,23,6) with EVA 0, EVB 2 shows as (4,3,1), all 2,065 bare dots; scene 32 (bit 5 alone) unchanged | no second layer, no blending |
| R410 | OBJ work a line is 1,530 units with DISPCNT bit 23 (H-blank interval free) = 1, 2,124 with 0; a rotated OBJ costs 10 + 2 x its field width (double size included); an OBJ that is not on the line costs 2 | dsunits, 2026-12-22: marker columns with 0-125 normal 64-wide OBJs in front; rotated 32 / 16 wide 74 / 42 units, double-size 64 266; 40 OBJs off the line take 80 units | no limit |
| R179 | GX clipping costs about 4–5× melonDS per clipped polygon; quad strips 1.32×, LOAD_4x3 1.11×; other commands match | run 30; dsunits, 2026-12-22, single lists: a clipped triangle 109 (one side), 100 (two corners outside), 132 (corner), 115 (near or far, one vertex), a clipped quad 124: melonDS within 1 for the sides, 10 to 14 too low for near, far and quads; LOAD_4x3 30.0 and quad strips 18.1 a vertex as melonDS | cheaper |
| R180 | ARM9 timer measurements only: prescaler runs free (not restarted by a start write); TMCNT_L after an F/1 start reads reload + 6 | run 30 | restarted |
| R181 | ARM7: B 3 cycles, STR/STM to WRAM 3 / 6, code from main RAM as measured (run 30) | run 30 | B 2, STR 2, STM4 5 |
| R185 | ARM7 word LDR/STR to VRAM C mapped as ARM7 WRAM:4.06/3.06 ARM7 cycles, identical at VCOUNT192/96; fixed-address64-op loops,4/16 loops,min5 | run30 | — (not used here) |
| R186 | Back-to-back ARM7 main-RAM loads lock the ARM9's line fills out for their whole duration; the ARM7 slows 1 % | run 30 | no arbitration |
| R188 | ARM9 interlocks: shift amount +1, LDRB/LDRH use +2, SMULL use 5, taken B 3 (per-body table in run 30) | run 30 | see run 30 |
| R189 | Fog: density interpolation, ≥ 127 → 128 clamp, shift 0/4/10 indexing, id ≥ 32 clamp, fog alpha and small Z (fog offset 0, entry 0 = 64) as melonDS (all captures equal) | run 30, run 31 | same |
| R191 | Sound capture of a channel at timer T vs capture timer 512: a step at channel sample 256 shows 2 (T 512) to 11 (T 2,048) capture samples late | run 32 | the same on 16 of 17 timers (T 520: 263 vs 262, start phase) |
| R192 | A late 3D line: the clear colour wherever no polygon was drawn (not the previous frame), and the polygons drawn so far in list order, about 12–15 per late line, the last often cut mid-span; late lines come in pairs showing the same polygons (lim3d: lines 4/5, 6/7, 156/157) | run 33, lim3d | never late |
| R193 | GX rejection (near, far, sides, back-face) costs the same for every case (tri strip 14,721, triangles 9,669 per 1,536 vertices); rejected polygons with TEXCOORD + NORMAL are processed in full (≈14.6–15.0K) | run 33; dsunits, 2026-12-22: rejected 19.9, culled 17.0 a triangle | plain ≈ same; with NORMAL its GX DMA stops at once (shortcut) |
| R194 | TMCNT_H: unused bits 3–5 and 8–15 read 0 (only 0–2, 6, 7 stored); an 8-bit write to the low half takes effect (STRB 0xB8 → 0x0080, timer started) | run 34 | all 16 bits kept; byte writes ignored |
| R195 | Sound mixer saturates at ±32767/−32768 (2–16 channels of full-scale DC), no wrap | run 31 | same |
| R196 | Capture source = channel (SNDCAPxCNT bit 1): channel 0/2 after volume and divider, before pan (DC 0x4000: vol 64 → 8192 at pan 0 and 127, vol 127 → 16384, vol 64 div 2 → 2048) | run 31; 8-bit capture of a channel equals melonDS with the DS rules (dsunits, 2026-12-22) | ignores the bit (captures the mixer, so pan shows) |
| R198 | CPU stores to VRAM and palette are slower during display (+0.8 cycle per STRH); loads and OAM aren't | run 23 | equal |

## Geometry engine

| | On the DS | Measured by | melonDS |
| --- | --- | --- | --- |
| R205 | GX command costs, FIFO, SWAP: the DS matches melonDS's exact model within ±1 cycle | gxtime runs 3–8, run 3, run 8; dsunits, 2026-12-22: every matrix command within 0.1 of the model (identity 19.0 in a packed list too); with a triangle after it see R408 | exact model |
| R206 | More GX costs: MTX_MULT_4x4 34.5 / 35.0 / 65.4 / 33.0 in matrix modes 0–3, POS_TEST 7.1, VEC_TEST 5.3 (system cycles, back to back, also with an outside point: 7.12); in a triangle list POS_TEST adds 5.2 after a triangle and 4.0 after each vertex, VEC_TEST 0.6 and 2.8 (a triangle alone 27.7) | run 3 (gxtime `mult44_m0`–`m3`, `pos_test`, `vec_test`), gxtest v1 (`pos_*`, `vec_alone`, `tri_pos`, `vtx_pos`, `tri_vec`, `vtx_vec`); dsunits, 2026-12-22: MTX_MULT_4x4 35.0 / 65.0 in modes 0 / 2 | 35.3 / 64.8, 6.9, 4.8; in a list POS −2.7 / +6.8, VEC −6.4 / +2.7 |
| R207 | NORMAL pipeline: NORMAL back to back costs 9.0 / 9.0 / 10.1 / 11.1 / 12.1 with 0–4 lights; before or after a vertex it adds ≈ 0–1 (triangle with a NORMAL per vertex 28.7 / 30.5 at 1 / 4 lights, plain 27.7); any other command after a NORMAL pays the pipeline: NORMAL + COLOR 10.1 / 13.1 (1 / 4 lights), + TEXCOORD 9.8, + IDENTITY 28.1, + POS_TEST 16.1, + VEC_TEST 14.2 / 16.9 | run 3 (`normal_l0`–`l4`, `tri_nrm_v16_l*`, `vtx_then_normal*`), gxtest v1 (`nrm_*`); dsunits, 2026-12-22: NORMAL alone 9.0 / 12.0 at 1 / 4 lights, hidden behind the polygon up to 3 lights | NormalPipeline 7 (+ lights) paid by the next non-vertex command: 10.0 / 13.1, 10.0, 28.2, 16.1, 14.1 / 16.8 |
| R208 | BOX_TEST costs by outcome: inside 257 (any size, zero to nearly the view volume, also rotated); outside one plane 103 (each of the six, also 1/4096 past); partly visible 125.8–650.9 by what it crosses (across x 519, half out 519, near 523, x and y 634, x, y and z 240, far 126, enclosing the view in x and y 651, a rotated box over a corner 532); a box enclosing the whole view volume 139 and result 0 (not visible: as melonDS); a rotated box by a corner that no plane rejects but misses 380, result 0 | run 3, run 8, gxtest v1 (`box_*`) | 257 always (results as the DS) |
| R209 | A SWAP written during VBlank waits for the next VBlank; its parameter (bit 0 manual sort, bit 1 W-buffer) applies to the polygons after it, so a list is sorted with the bit of the swap before the one that ends it | run 3: DS cap3d v1 against v3, where only the parameter of the swap before differs: `depth_w` 513 px, `persp_80_wbuf` 55, `tex_seam` 54 (bit 1, both directions), `shadow` 2,715 (bit 0, before 0, own 1: sorted by Y); GBATEK agrees. Bit 0 from 1 to 0 is not shown by a capture | bit 1 the same; bit 0 taken from the swap that ends the list |
| R210 | Clipping cost about 70–100 cycles + 8–13 per output vertex, occupying the polygon pipeline | run 8 | — |
| R212 | GXSTAT busy stays set while a polygon is only partly submitted: from the first vertex of a triangle or quad to its last; not after BEGIN alone; in a triangle strip only until the first polygon. COLOR, MTX_MODE and END don't clear it, the missing vertices do, and a waiting SWAP then completes. One vertex and then a new BEGIN lock the engine for good: neither more vertices nor POWCNT1's geometry power bit free it, only a restart | dsunits, 2026-12-22; before that inferred (run 17) | clears |
| R408 | GX polygon pipeline: a vertex costs 4 system cycles, and the vertex that completes a polygon waits until the pipeline has finished the polygon before (27 cycles a triangle, 36 a quad). Matrix commands run beside it: any matrix command before a triangle costs its own cycles + 12 | dsunits, 2026-12-22: triangles 27.0, also with TEXCOORD, COLOR or a NORMAL with up to 3 lights (VTX_16 28.0, TEXCOORD from the vertex 29.0, 4 lights 30.0), quads 36.0, strips 27.3 a vertex, quad strips 18.1, BEGIN before each triangle 36.0, culled 17.0, RESTORE + triangle 48.0, LOAD_4x4 46.0, LOAD_4x3 42.1, a 65-cycle product 77.0, SCALE 47.0, PUSH + POP 65.0, skinned strip 50.4. The rule gives 20 of 21 lists within 0.1 cycle, the quad strip 3 % low (strips with 28 instead of 27; a BEGIN goes on 24 cycles after the last polygon; both fitted) | 1 more for a triangle or quad, 3 more when a command other than a vertex precedes a triangle, culled 20, BEGIN 39 |
| R213 | DS_STRIPCLIP: a clipped strip polygon shares no vertices with the previous or the next polygon | runs 18–20, run 20 | shares when the clipped quad keeps 4 vertices |
| R214 | DS_FARREJ: a strip polygon reusing two vertices whose new vertex is beyond the far plane (bit 12 clear) is rejected | rand3d run 15/run 16, run 21 | keeps a 2-vertex polygon |
| R215 | DS_CLIPRED: the clipper interpolates red without the colour fill (green and blue keep it) | run 21 (clip_col) | with fill |
| R216 | Tri strips share no vertices when either polygon's largest W ≥ about 0x8000 (between 0x7FF0 and 0x8010); history irrelevant | run 22 (wstrip) | always shares |
| R217 | Triangles exactly on the right/bottom edge (x = w) are stored (GBATEK confirmed); 1/4096 past, nothing | run 16 | same |
| R218 | RAM_COUNT keeps counting past 2,048 polygons / 6,144 vertices; the overflow flag is set when the polygon RAM is exactly full (2,048 polygons), not by a full vertex RAM alone (1,536 quads = 6,144 vertices: flag 0, every polygon drawn); polygons past 2,048 are not stored; a full RAM is drawn | run 16, lim3d | stops at the limit, flags past it |
| R219 | Vertex counts can read +2 in a repeat run (counter lags busy) | run 16 | — |

## 3D renderer

| | On the DS | Measured by | melonDS |
| --- | --- | --- | --- |
| R225 | DS_AA0: an AA pixel of coverage 0 over a transparent lower pixel keeps its colour with alpha 0 | cap3d v1 | — |
| R226 | DS_TOON: the toon index is red interpolated without its 0xF fill, >> 4, with a truncated 12-bit X factor | run 3 | with the fill |
| R227 | DS_HILITE: highlight mode uses the fill-less red >> 3, adds the toon colour as c << 1 without + 1 | run 3 | + 1 |
| R228 | DS_LIN17: linear interpolation y0 + ((y1 − y0) · f >> 17), f = floor((k << 17) / len) | run 5 | exact division |
| R229 | DS_LINZ: Z-buffer Z by the DS_LIN17 factor on the full 24-bit difference | run 5 | (dz >> 9) · x · recip |
| R230 | DS_YPERSP: along Y, linear mode needs w bits 0–5 clear; the perspective factor uses the full w, and its numerator (y·w0) << 9 does not wrap at 32 bits (W-buffer: rules3d v19 persp_ybig_wbuf); on a Z-buffered edge with max(w) ≥ 0x8000 the factor uses w >> 8 and the edge is linear when the shifted w are equal (persp_ybig; DS_XPERSP16's rule along X) | run 6, rules3d v19 | other test; w >> 1, never wraps |
| R231 | DS_XPERSP16: the X perspective factor uses w >> 8 when max(w) ≥ 0x8000, Z-buffer only (W-buffer keeps the full w) | run 7, run 20 | full w |
| R232 | DS_AACOV: X-major AA coverage start ((startx << 10) + 0x200) · ylen / xlen, −1 on negative edges | run 7, run 11 | other |
| R233 | DS_AAYCOV: a Y-major edge pixel gets full coverage when the edge crosses into the next pixel within the line | run 7, run 11 | other |
| R234 | DS_TEXRND: linear texcoords round with + 2^12 (X) and + 2^13 (Y) before >> 17 | run 11, run 13 | none |
| R235 | DS_ZFACE: Z-buffer: front-facing over an opaque back-facing pixel passes up to 1 unit behind; back over front must be > 1 unit in front; W-buffer unchanged | run 15, run 17 | equal passes front over back only |
| R237 | Vertices land on whole pixels | run 10 | same |
| R238 | Corner Z offset: at a flat plane's corner pixel the second triangulation's Z is lower by about 0xC0–0x100 (w = 1–32), within the equal tolerance | run 19, run 21 | none |
| R240 | 3D line budget: about 8.0 system ticks per polygon + 0.99 per pixel per line (pixels as covered within the line; textures free, whatever the texel pattern; triangles as quads: run 44), about 42.6 lines of lead; on underflow each late line shows only the polygons drawn so far | run 24, run 44 | never underflows (RDLINES 46) |
| R241 | The 3D render lead does not grow over empty lines: a band later in the frame gets about the frame start's lead (the 48-line line buffer caps it): 1,024 quads on 8 lines leave RDLINES 6 at line 0 and at line 150; 1,280 quads underflow at line 150 | lim3d | never late (RDLINES 46) |
| R242 | A line draws at most 2,047 polygons: with all 2,048 of a full RAM on the same lines, the last is not drawn there (with time to spare: RDLINES 20 and 46); spread over the frame, all 2,048 are | lim3d | draws all 2,048 |

## Sound

| | On the DS | Measured by | melonDS |
| --- | --- | --- | --- |
| R257 | Display capture (DISPCAPCNT: source A/B, blend, VRAM write). The DS writes dot x of a line at about 92 + 6.02 x cycles and reads source B's dot x at about 63 + 6.0 x, 28 cycles before it writes it: a bank blended with itself reads the old picture | dsunits, 2026-12-22 | the whole line at HBlank (source B 1,590-1,594, write 1,623-1,633); the same picture |
| R258 | DS_SPU_CAPTURE: the capture sample is (sum >> 7) / 2, halving toward zero | run 7 | sum >> 8 |
| R259 | Per-channel volume, divider and pan rounding cs·vs·pan >> 10 | run 7 | same |
| R260 | 8-bit capture is (sum >> 15) / 2, halving toward zero: the 16-bit rule 8 bits up (all 5,376 run-30 samples fit one mixer sum with both rules; c16 >> 8 fits 3,840, trunc(c16 / 256) 4,162) | run 30 (sndq S1) | other (off by one step on 25 %) |
| R261 | Capture start timing with timers that don't divide the capture rate: the step at channel sample 256 shows at capture sample 258 (T 512) … 624 (1234), 1035 (2048), 17 timers | run 7, run 32 | the same on 16 of 17 (`Vsound --caplag`); T 520: DS 262, melonDS 263 |
| R415 | SNDCAPxCNT bit 0 (add): with bit 1 set the capture holds channel A + channel B. Channel B then goes through channel A: with A off, B is missing from the mixer and from a mixer capture; with A on (its sample 0 too; volume 0 not measured) the mixer is unchanged | dsunits, 2026-12-22: constant levels: 10,240 = 8,192 + 2,048; mixer 0 instead of 1,024 | bit ignored |
| R416 | A one-shot PCM channel with SOUNDxCNT bit 15 (hold) keeps its last sample after the end, in the mixer and in a channel capture; without the bit it gives 0 | dsunits, 2026-12-22: mixer 4,096, channel capture 8,192; without 0 | 0 with and without |
| R417 | 16 sounding channels slow the rest of main RAM: ARM9 cache misses +4.7 % (channel timer 512) and +22 % (timer 128), main-to-main DMA +3.4 / +15.5 %, main-to-VRAM DMA +4.8 / +21 %; code in the caches unchanged. A captured channel has no breaks under back-to-back DMA3 | dsunits, 2026-12-22: misses 23.0 -> 24.1 -> 28.1 cycles; DMA 18.0 -> 18.6 -> 20.8 and 3.17 -> 3.32 -> 3.83 | no slowdown (the DMA counts are the same with 1 and 16 channels) |

## ARM7

| | On the DS | Measured by | melonDS |
| --- | --- | --- | --- |
| R414 | ARM7: a byte of the usual SPI driver loop takes 148 / 147 cycles (ARM / Thumb code in WRAM) at 2 MHz, 274 / 273 at 1 MHz, 85 / 84 at 4 MHz. From a timer's overflow to the handler's first read of it: 27 cycles from running WRAM code, 32 from halt, always the same | dsunits, 2026-12-22: part a7 | 143 / 142, 272 / 271, 80 / 79; interrupt about 50, moving from run to run |

## ARM7: private WRAM

| | On the DS | Measured by | melonDS |
| --- | --- | --- | --- |
| R398 | ARM9 address operands written by the instruction right before cost nothing: a load / store with a scaled (LSL #2, LSR #1) or unscaled register offset, or a base, written by the previous ALU instruction (or one before it) runs at the independent form's rate (2.06 cycles a 2-instruction body, 3.06 for 3); only an offset loaded by the previous LDR adds the load-use cycle (R92) | scaledoff v1 | 2.60 flat (no interlock either) |
