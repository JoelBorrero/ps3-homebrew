/* The ticker on LV2's threads (engine/ps3/extra/ticker.c), for the ps3-emulator lane. Its thread calls a function that
 * counts. Four times: the main thread waits for 100 calls and does nothing else; it holds the lock for 100 ms and the count
 * stands still; it stops the ticker and there are no more calls. A clock is only the time limit of the wait, 30 s, and
 * no time is printed, so the output is the same on a slow machine.
 * Byte order: plain integers in the machine's own order. */
#include <stdio.h>

#include <ppu-asm.h>
#include <ppu-types.h>
#include <sys/process.h>
#include <sys/systime.h>

#include "ticker.h" /* engine/ps3/extra/ticker.h */

SYS_PROCESS_PARAM(1001, 0x100000)

#define PAUSE_US 4000 /* as Kart Racer */
#define HOLD_US 100000
#define LIMIT_S 30

static volatile unsigned calls;

static void count(void) { calls = calls + 1; }

static u64 seconds(void) { return __gettime() / sysGetTimebaseFrequency(); }

static const char *yes(int ok) { return ok ? "yes" : "NO"; }

int main(void) {
  ticker_lock(); /* nothing runs yet: both do nothing */
  ticker_unlock();
  ticker_stop();
  printf("ticker: without a function refused: %s\n", yes(ticker_start(NULL, PAUSE_US) == -1));
  for (int round = 1; round <= 4; round++) {
    calls = 0;
    printf("ticker: round %d starts: %s\n", round, yes(ticker_start(count, PAUSE_US) == 0));
    if (round == 1) printf("ticker: a second one refused: %s\n", yes(ticker_start(count, PAUSE_US) == -1));
    const u64 start = seconds();
    while (calls < 100 && seconds() - start < LIMIT_S) sysUsleep(1000);
    printf("ticker: 100 calls on its own: %s\n", yes(calls >= 100));
    ticker_lock();
    const unsigned held = calls;
    sysUsleep(HOLD_US);
    printf("ticker: none while the lock is held: %s\n", yes(calls == held));
    ticker_unlock();
    ticker_stop();
    const unsigned last = calls;
    sysUsleep(HOLD_US);
    printf("ticker: none after the stop: %s\n", yes(calls == last));
  }
  printf("ticker: done\n");
  fflush(stdout);
  sysProcessExit(0);
  return 0;
}
