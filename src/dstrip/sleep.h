// dstrip, sleep: the page both CPUs share, uncached on the ARM9.
#pragma once
#define SL_MAGIC 0x534C5031u
enum { SL_EDGES, SL_READY, SL_IN, SL_OUT, SL_END };     // phase: looking for the clock's interrupts; found; the ARM7 goes to sleep; back; over
typedef volatile struct {
	u32 magic, phase, go;
	u32 ok;                    // 1 the clock's interrupts came once a second, 2 it slept
	u32 edge[4];               // the ARM7's timer at them, awake
	u32 t_in, t_out, t_next;   // before the sleep (a frame or two behind edge[3]), after it, at the next interrupt
	u32 ifl;                   // IE & IF at the wake
	u32 rtc0, rtc1;            // hour, minute, second, before the first edge and after the last
	u32 vc_in, vc_out;
	u32 regs[4];               // for the record: RCNT, the clock's status 2, PMIC control, KEYCNT
} SlPage;
