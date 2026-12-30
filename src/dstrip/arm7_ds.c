// dsunits' ARM7 program as it is, but for its main: the two commands its steps of dstrip use (sstop, new_swp).
#define main dsunits_main7
#include "../dsunits/arm7.c"
const u32 g_ds_magic = A7U_MAGIC;
void ds_command(void* p)
{
	A7Block* o = p;
	timers();
	R16(0x04000304) |= 1;                                       // the sound unit's clock: no sound server here to do it
	if (o->cmd == A7U_SOUND) sound(o);
	else if (o->cmd == A7U_SWP) swplock(o);
	o->done = 1;
}
