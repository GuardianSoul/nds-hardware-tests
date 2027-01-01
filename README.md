# Nintendo DS hardware tests

Small homebrew programs that measure how a real Nintendo DS behaves and how long things take, together with the results
from a real DS and DS Lite. They are made for people who write a DS core or an emulator and want to compare it with the hardware.

- `roms/`: the tests, ready to run
- `results/ds/`: what the DS gave, one folder per test
- `RULES.md`: what the results show, one rule per row
- `compare.py`: compares your run with the DS
- `src/`: the source

The programs were written for the [Nintendo DS core for the Analogue Pocket](https://github.com/GuardianSoul/openfpga-NintendoDS).

## Running a test

1. Copy a `.nds` file to a flashcart (or an emulator with an SD card image). The tests save through DLDI.
2. Start it. Most need no buttons, and the bottom screen shows `DONE` at the end.
3. Copy the folder `/hwref/` from the SD card and compare it:

```
python3 compare.py path/to/hwref -v
```

Without an SD card, the programs try to write the same files to a 1 MiB FLASH save.

A few tests try things that can lock up a DS. If one stops, switch the DS off and start the test again: those tests note
where they were and skip that step. Switching off is safe, but don't do it while files are being written.

A difference is not always a fault: addresses, dates and random cache replacement change between runs. Look at the rows.

## The tests

| Test | What it measures |
| --- | --- |
| `cputime` | ARM9 cycles per operation: ALU, multiply, branches, load-use waits, timers |
| `memtime` | ARM9 loads, stores, line fills and DMA per memory region |
| `cacheorg` | Size, ways and replacement of the ARM9 caches |
| `hdirty` | Whether the data cache writes back half a line or a whole one |
| `wbuf` | The ARM9 write buffer: depth and drain time |
| `arm9ldm` | ARM9 load-multiple from main RAM, by register count and address |
| `iophase` | Cycles between two ARM9 I/O accesses |
| `mathprobe` | Square root and division edge cases, by Jello |
| `scaledoff` | ARM9 address operands written by the instruction before (no result files here) |
| `arm7time` | ARM7 cycles per operation, and both CPUs in main RAM |
| `arm7fetch` | ARM7 code in main RAM: straight on and branches, by alignment |
| `arm7thumb` | ARM7 Thumb instructions, and the timers' prescaler |
| `a7mulphase`, `a7mulmix` | ARM7 multiply, by the size of the number |
| `wramarb` | ARM7 work RAM while the sound channels read from it |
| `busload` | How much CPU, DMA, 3D and display slow each other down |
| `dmacpu`, `dmaslip` | What the ARM9 can do while a DMA runs |
| `vramcnt` | When a new VRAM mapping takes effect |
| `tmcnt` | What the timer control registers read back |
| `timerphase` | Whether two timers tick together |
| `rtcprobe` | The clock chip: wrong dates, 12-hour mode, by Jello. Sets the clock for a moment and puts it back |
| `openq` | Timer cascades, and code permission changes |
| `perftime` | SPI, WiFi register and sound timing seen from the ARM7 |
| `lat2d` | When 2D register writes take effect within a line |
| `load2d` | How much 2D work fits in a line |
| `objwork` | What a sprite costs, and how many fit in a line |
| `swapline` | When a swap of the two screens takes effect (a test for the eye, A goes on) |
| `gxtime`, `gxtest`, `gxlatency` | Cycles per geometry command |
| `gxread` | Reading a geometry result while the engine is busy |
| `gxwords` | DMA to the geometry FIFO, per word |
| `gxcount` | Polygon and vertex counts |
| `clipfac` | How the clipper computes a new vertex |
| `cap3d` | 29 3D scenes, captured exactly |
| `rules3d` | 3D drawing rules, one picture per question |
| `rand3d` | Random 3D scenes |
| `load3d`, `late3d`, `rdtimeline`, `stress3d` | How much 3D fits in a line, and what a late line shows |
| `lim3d` | A full polygon RAM, and a heavy band low on the screen |
| `sndcap`, `sndq`, `capsrc` | Sound mixer and capture |
| `soundlabels` | Capture of a channel against capture of the mixer |
| `dsunits` | Many small questions: divider, DMA start, capture, sprites, sound, interrupts |
| `dstrip` | One run of 73 s: both CPUs in main RAM at once, DMAs at one VBlank, BOX_TEST and geometry commands to the cycle, depth down an edge, empty IPC FIFO, short sound loops, cache operations, VCOUNT match, uncached code, sleep. Both screens go dark for a moment near the end. Results in `/hwref/dstrip/` |
| `dstrip2` | One run of 46 s: DMA addresses that count down, CNT written as an HBlank DMA starts, two DMA channels at one VBlank, and nine pictures for 3D rules: shadow masks, facing, equal depth, edges below alpha 31. Results in `/hwref/dstrip2/` |
| `dstrip3` | One run of 42 s: all sprites replaced by a DMA over the end of a line, CNT = 0 as an HBlank DMA starts, the cost of matrix reads, and what both CPUs and the sound channels read where nothing is. Results in `/hwref/dstrip3/` |

These three write no files: they show the result on the screen. They have not run on a real DS yet, so there are no DS results
for them. The last column is what should show, and what an emulator shows.

| Test | What it checks | Expected |
| --- | --- | --- |
| `cleardef` | Whether 3D shows when a program never sets the depth of the background (`CLEAR_DEPTH`). Umihara Kawase Shun Second Edition relies on this | At once: a red and a blue triangle on green, without text. Only green: every polygon counts as behind the background. On a flashcart its menu may have set the register before, so a right picture proves less there |
| `ipcrace` | Whether an interrupt of the IPC FIFO ever gets lost while both CPUs send without a pause, also over a sleep. Close and open the lid while it runs | After 45 s `ALL GOOD SO FAR. GOES ON` in green; `LOST`, `WRONG` and `LOCK BAD` stay 0, and `WAKES` counts each time the lid was closed. Red text, or seconds that stand still: a fault |
| `wake3d` | Whether 3D, display lists by DMA, textures, memory, SPI and sound go on as they should after a sleep. After the green text, close and open the lid ten times or more, some seconds apart | After 45 s `ALL GOOD SO FAR. GOES ON` in green; the eight rows from `IRQ LOST` to `SOUND STOPPED` stay 0, and `LISTS SENT` is the same as `THEIR INTERRUPTS`. Red text, or seconds that stand still: a fault |

Pictures (`.bin`, 98,304 bytes) are 256 x 192 pixels, 16 bits each, little endian: RGB555 and bit 15. Sound captures are
signed 16-bit samples, little endian.

## Building

Needs [devkitARM](https://devkitpro.org) with libnds 2 and libfat:

```
make -C src            # every test, into roms/
make -C src cputime    # one test
```

## Thanks

Jello wrote the probes in `mathprobe` and `rtcprobe`.

## License

GPL-3.0, see `LICENSE`. The ready-built ROMs contain libnds, calico, libfat and newlib from devkitPro, under their own
licenses.
