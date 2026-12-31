// dstrip2, the ARM7's program: calico's start-up and the SD card's service, no sound, touch, microphone or wireless servers. It lives in the ARM7's
// own RAM (wramarb/linker.py), so that the ARM9 can have all of the shared WRAM.
#include <calico.h>
int main(void)
{
	envReadNvramSettings();
	keypadStartExtServer();
	lcdSetIrqMask(DISPSTAT_IE_ALL, DISPSTAT_IE_VBLANK);
	irqEnable(IRQ_VBLANK);
	rtcInit();
	rtcSyncTime();
	pmInit();
	blkInit();
	while (pmMainLoop()) threadIrqWait(true, IRQ_VBLANK);
	return 0;
}
