#pragma once
typedef void (*CmoFn)(u32 arg, u32 n);
// State of the lines under test. OTHER: absent, but the whole cache holds other clean lines. ALL_*: all 128 lines of the
// cache valid (for set/way). DIRTY1: word 0 stored (one half); DIRTY2: words 0 and 4 (both halves).
// OTHER_DIRTY: absent, and the whole cache holds other lines with both halves stored: a load has to write one back.
enum { CMO_ABSENT, CMO_OTHER, CMO_I_PRESENT, CMO_CLEAN, CMO_DIRTY1, CMO_DIRTY2, CMO_ALL_CLEAN, CMO_ALL_DIRTY, CMO_OTHER_DIRTY };
u32 cmo_run(CmoFn k, u32 arg, u32 n, int st, u32 p, u32 other);
void cmo_icall(u32 p, u32 n);
