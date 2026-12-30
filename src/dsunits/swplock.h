// The SWP lock test's loop, the same C on both CPUs (swp.c, arm7.c), modeled on the SDK's lock words: SWP the flag, write the
// owner, add 1 to a counter with a plain load and store, clear owner and flag with plain stores.
// If the other CPU cannot get between a SWP's read and write, the counter ends at the entries of both and no wait times out.
#pragma once
enum { SW_FLAG, SW_OWNER, SW_COUNT, SW_STOP, SW_READY7, SW_GO, SW_DONE9, SW_DONE7, SW_WORDS };   // words of the shared page
enum { SWP_LOCK, SWP_SPLIT, SWP_NONE };   // the lock; a load and a store in place of its SWP; no lock (the last two: controls)
enum { SWP_WAIT, SWP_TRY };               // wait for the lock, n entries; or one try a round, until the other CPU is done
enum { SR_ENTRIES, SR_ROUNDS, SR_FAILS, SR_HELD, SR_TIMEOUT, SR_FLAG, SR_OWNER, SR_CYCLES, SR_N };   // one CPU's result
#define SWP_ID9 0x40u
#define SWP_ID7 0x80u
#define SWP_WAIT_MAX 20000u               // failed tries in a row: far beyond any wait for a lock that somebody holds
__attribute__((target("arm"), noinline, aligned(32))) static void swp_loop(volatile u32* w, u32 id, u32 n, u32 mode, u32 role, u32* r)
{
	u32 entries = 0, rounds = 0, fails = 0, held = 0;
	const u32 other = id == SWP_ID9 ? SW_DONE7 : SW_DONE9, max = role == SWP_TRY ? n * 64 : n;
	r[SR_TIMEOUT] = r[SR_FLAG] = r[SR_OWNER] = 0;
	for (; rounds < max && !w[SW_STOP]; rounds++) {
		if (role == SWP_TRY && w[other]) break;
		if (mode != SWP_NONE) {
			u32 old, k = 0;
			for (;;) {
				if (mode == SWP_LOCK) asm volatile("swp %0, %1, [%2]" : "=&r"(old) : "r"(id), "r"(w + SW_FLAG) : "memory");
				else { old = w[SW_FLAG]; w[SW_FLAG] = id; }
				if (!old) break;
				fails++;
				if (role == SWP_TRY) break;
				if (++k >= SWP_WAIT_MAX || fails >= 1000000) {   // flag set and owner 0: a release got lost
					r[SR_FLAG] = w[SW_FLAG]; r[SR_OWNER] = w[SW_OWNER]; r[SR_TIMEOUT] = 1;
					w[SW_STOP] = id;
					goto end;
				}
				if (w[SW_STOP]) goto end;
			}
			if (old) goto gap;
			w[SW_OWNER] = id;
		}
		w[SW_COUNT] = w[SW_COUNT] + 1;
		entries++;
		if (mode != SWP_NONE) {
			if (w[SW_OWNER] != id) held++;                       // the other CPU was in too
			w[SW_OWNER] = 0;
			w[SW_FLAG] = 0;
		}
gap:
		for (u32 g = rounds & 15; g; g--) asm volatile("");      // a changing gap: the two loops drift through every phase
	}
end:
	r[SR_ENTRIES] = entries; r[SR_ROUNDS] = rounds; r[SR_FAILS] = fails; r[SR_HELD] = held;
	w[id == SWP_ID9 ? SW_DONE9 : SW_DONE7] = 1;
}
