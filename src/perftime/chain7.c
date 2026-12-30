// pocketops.nds: perftime's ARM7 program (arm7.c, its object unchanged) as a thread beside dsunits' ARM7 servers. The
// Makefile points its start and message calls here; the timed code does not pass through this file. arm7time's ARM7
// program runs the same way in a second thread (its start calls only: it uses no SPI).
#include <calico.h>

int perf7_main(void);
int a7time_main(void);
static Thread s_thread, s_thread2;
alignas(8) static u8 s_stack[2048], s_stack2[2048];

// dsunits/arm7.c has started these already
void perf7_envReadNvramSettings(void) {}
void perf7_keypadStartExtServer(void) {}
void perf7_rtcInit(void) {}
void perf7_rtcSyncTime(void) {}
void perf7_pmInit(void) {}
void perf7_blkInit(void) {}
bool perf7_loop(void) { return true; }            // pmMainLoop belongs to the main thread
// A command holds the SPI bus from its arrival to its answer: the touch server's transfer ends first.
bool perf7_recv(Mailbox* mb, u32* out)
{
	if (!mailboxTryRecv(mb, out)) return false;
	spiLock();
	return true;
}
void perf7_send(u32 packet)
{
	spiUnlock();
	pxiSendPacket(packet);
}
static int run(void* arg) { return perf7_main(); }
static int run2(void* arg) { return a7time_main(); }
void perf7_start(void)
{
	threadPrepare(&s_thread, run, NULL, &s_stack[sizeof s_stack], MAIN_THREAD_PRIO);
	threadAttachLocalStorage(&s_thread, NULL);
	threadStart(&s_thread);
	threadPrepare(&s_thread2, run2, NULL, &s_stack2[sizeof s_stack2], MAIN_THREAD_PRIO);
	threadAttachLocalStorage(&s_thread2, NULL);
	threadStart(&s_thread2);
}
