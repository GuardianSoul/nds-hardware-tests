// busorder's ARM7 program as it is, but for its main: dstrip's calls its session.
#define main busorder_main7
#include "../busorder/arm7.c"
const u32 g_bo_magic = BO_MAGIC;
void bo_session(void* p) { session((Page*)p); }
