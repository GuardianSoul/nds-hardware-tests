/* wake3d.nds, ARM7 (x.h): ipcrace's part, SPI reads that must always give the same, one sound channel, and the sleep with the lid closed */
#define CPU 1
#define VECTOR 0x0380FFFC
#define FLAGS 0x0380FFF8
#define HALT() (R8(0x04000301) = 0x80)
#include "x.h"
#define LID (R16(0x04000136) & 0x80)
#define SPICNT R16(0x040001C0)
#define SPIDAT R16(0x040001C2)
static u32 spi(u32 cnt, u32 v)
{
    SPICNT = 0x8000 | cnt; SPIDAT = v;
    for (u32 i = 0; SPICNT & 0x80; i++) if (i > 100000) { X[SPIBAD]++; X[SPI_AT] = 0xDEAD0000 | cnt; break; }
    return SPIDAT & 0xFF;
}
static u8 first[24];
static u32 have;
static void spi_all(void)
{
    u8 b[24]; u32 n = 0;
    (void)spi(0x0802, 0x80); b[n++] = spi(0x0002, 0) & 0x7F;          /* (0x800 keeps the chip selected) power manager, registers 0 and 4; the flash's ID and 19 bytes */
    (void)spi(0x0802, 0x84); b[n++] = spi(0x0002, 0);
    (void)spi(0x0900, 0x9F); b[n++] = spi(0x0900, 0); b[n++] = spi(0x0900, 0); b[n++] = spi(0x0100, 0);
    (void)spi(0x0900, 3); (void)spi(0x0900, 0); (void)spi(0x0900, 0); (void)spi(0x0900, 0x08);
    while (n < 23) b[n++] = spi(0x0900, 0);
    b[n++] = spi(0x0100, 0);
    SPICNT = 0; X[SPIS]++;
    for (u32 i = 0; i < 24; i++)
        if (!have) first[i] = b[i];
        else if (first[i] != b[i] && !X[SPIBAD]++) { X[SPI_AT] = i; X[SPI_GOT] = b[i]; X[SPI_WANT] = first[i]; }
    have = 1;
}
static void sound(u32 on)
{
    if (!on) { R32(0x04000400) = 0; return; }
    for (u32 i = 0; i < 64; i++) R16(0x02380000 + 2 * i) = (i < 32 ? i : 63 - i) * 512 - 8192;
    R16(0x04000304) |= 1; R16(0x04000500) = 0x807F;
    R32(0x04000404) = 0x02380000; R16(0x04000408) = 0x10000 - 1190; R16(0x0400040A) = 0; R32(0x0400040C) = 32;
    R32(0x04000400) = 0xA8400000 | 12;
}
static void sleep(void)
{
    u32 c = off(), e = IE_;
    S7 = 1; while (!S9) ;
    sound(0);
    IME_ = 0; IE_ = 1u << 22 | 1u << 20; IF_ = 1u << 22; IME_ = 1;
    while (LID && !(IF_ & 1u << 22)) R8(0x04000301) = R32(0x04000F1C) & 0x30000 ? 0xC0 : 0x80;     /* (as ipcrace) */
    IF_ = 1u << 22; IME_ = 0; IE_ = e; IME_ = 1;
    WAKES++; S7 = 2;
    back(c);
    while (S9) { step(); spi_all(); }
    S7 = 0; sound(1);
}
int main(void)
{
    R16(0x04000134) = 0x8000;
    start();
    IPCSYNC = A7_READY << 8;
    while (CNT_ & 0x100) ;
    (void)R32(0x04100000);
    sound(1); go();
    for (u32 n = 0;; n++)
    {
        if (STOP) continue;
        step();
        if (!(n & 15)) spi_all();
        if (!(R32(0x04000400) >> 31)) { X[SNDBAD]++; sound(1); }
        if (LID) sleep();
    }
}
