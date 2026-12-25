/* A function that a thread of its own calls; see ticker.h. PSL1GHT's LV2 calls: sysThread*, sysMutex*, sysUsleep.
 * Byte order: nothing here is read or written as bytes. */
#include "ticker.h"

#include <stddef.h>
#include <stdio.h>

#include <ppu-types.h>
#include <sys/mutex.h>
#include <sys/systime.h>
#include <sys/thread.h>

#define PRIORITY 500 /* the main thread has 1001 (SYS_PROCESS_PARAM); a lower number goes first */
#define STACK 0x10000

static int runs;
static sys_mutex_t mutex;
static sys_ppu_thread_t thread;
static void (*function)(void);
static unsigned pause_length;
static int stopping; /* only between lock and unlock */

static void report(const char *call, s32 rc) {
  printf("ticker: error %s %08x\n", call, (unsigned)rc);
  fflush(stdout);
}

static void loop(void *unused) {
  (void)unused;
  for (;;) {
    sysMutexLock(mutex, 0);
    const int stop = stopping;
    if (!stop) function();
    sysMutexUnlock(mutex);
    if (stop) break;
    sysUsleep(pause_length);
  }
  sysThreadExit(0);
}

int ticker_start(void (*run)(void), unsigned pause_us) {
  static char name[] = "ticker";
  if (runs || run == NULL) return -1;
  sys_mutex_attr_t attr;
  sysMutexAttrInitialize(attr);
  attr.attr_protocol = SYS_MUTEX_PROTOCOL_PRIO_INHERIT; /* who has the lock goes as fast as who waits for it */
  s32 rc = sysMutexCreate(&mutex, &attr);
  if (rc != 0) {
    report("sysMutexCreate", rc);
    return -1;
  }
  function = run;
  pause_length = pause_us;
  stopping = 0;
  rc = sysThreadCreate(&thread, loop, NULL, PRIORITY, STACK, THREAD_JOINABLE, name);
  if (rc != 0) {
    report("sysThreadCreate", rc);
    sysMutexDestroy(mutex);
    return -1;
  }
  runs = 1;
  return 0;
}

void ticker_lock(void) {
  if (runs) sysMutexLock(mutex, 0);
}

void ticker_unlock(void) {
  if (runs) sysMutexUnlock(mutex);
}

void ticker_stop(void) {
  if (!runs) return;
  sysMutexLock(mutex, 0);
  stopping = 1;
  sysMutexUnlock(mutex);
  u64 result;
  s32 rc = sysThreadJoin(thread, &result);
  if (rc != 0) report("sysThreadJoin", rc);
  runs = 0;
  rc = sysMutexDestroy(mutex);
  if (rc != 0) report("sysMutexDestroy", rc);
}
