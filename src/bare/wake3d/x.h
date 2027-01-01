/* wake3d.nds, both CPUs: ipcrace's traffic (../ipcrace/race.h) and beside it what a game does after a wake. For a DS, an emulator or a core. */
#include "../ipcrace/race.h"
#define X ((volatile u32 *)0x023F0200)
enum { DMAS, DMAIRQ, KIND, X_CNT, X_GX, X_IF, X_IE, X_LIST, X_POLY, GXBAD, MEMBAD, M_AT, M_GOT, M_WANT, SPIBAD, SPI_AT, SPI_GOT, SPI_WANT, SPIS, SNDBAD, X_SAD, MEMS, TEXLINE };
