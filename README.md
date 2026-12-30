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
| `scaledoff` | ARM9 address operands written by the instruction before (no result files here) |
| `arm7time` | ARM7 cycles per operation, and both CPUs in main RAM |
| `wramarb` | ARM7 work RAM while the sound channels read from it |
| `busload` | How much CPU, DMA, 3D and display slow each other down |
| `dmacpu`, `dmaslip` | What the ARM9 can do while a DMA runs |
| `vramcnt` | When a new VRAM mapping takes effect |
| `tmcnt` | What the timer control registers read back |
| `openq` | Timer cascades, and code permission changes |
| `perftime` | SPI, WiFi register and sound timing seen from the ARM7 |
| `lat2d` | When 2D register writes take effect within a line |
| `load2d` | How much 2D work fits in a line |
| `gxtime`, `gxtest`, `gxlatency` | Cycles per geometry command |
| `gxread` | Reading a geometry result while the engine is busy |
| `gxwords` | DMA to the geometry FIFO, per word |
| `gxcount` | Polygon and vertex counts |
| `cap3d` | 29 3D scenes, captured exactly |
| `rules3d` | 3D drawing rules, one picture per question |
| `rand3d` | Random 3D scenes |
| `load3d`, `late3d`, `rdtimeline`, `stress3d` | How much 3D fits in a line, and what a late line shows |
| `sndcap`, `sndq`, `capsrc` | Sound mixer and capture |
| `dsunits` | Many small questions: divider, DMA start, capture, sprites, sound, interrupts |

Pictures (`.bin`, 98,304 bytes) are 256 x 192 pixels, 16 bits each, little endian: RGB555 and bit 15. Sound captures are
signed 16-bit samples, little endian.

## Building

Needs [devkitARM](https://devkitpro.org) with libnds 2 and libfat:

```
make -C src            # every test, into roms/
make -C src cputime    # one test
```

## License

GPL-3.0, see `LICENSE`. The ready-built ROMs contain libnds, calico, libfat and newlib from devkitPro, under their own
licenses.
