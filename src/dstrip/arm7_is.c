// ipcsnd's ARM7 program as it is, but for its main: dstrip's calls its session.
#define main ipcsnd_main7
#include "../ipcsnd/arm7.c"
const u32 g_is_magic = IS_MAGIC;
void is_session(void* p) { session((Page*)p); }
