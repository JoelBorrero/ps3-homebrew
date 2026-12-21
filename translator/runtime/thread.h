/* thread.h: the host thread layer of the runtime (ticket 031; docs/translator.md, "Threads (031)"). Included by
 * runtime.c only when RT_THREADS is defined. Everything the runtime needs from the platform's threads is here: plain
 * mutexes, condition variables, starting and joining a host thread, yielding, and one pointer per host thread (the
 * guest thread it runs). thread.c implements it with POSIX threads for the hosts; on the PS3 (ppu-gcc defines
 * __lv2ppu__; __PPU__ is not enough, since any PowerPC GCC defines it for -mcpu=cell), thread_ps3.c implements it on
 * LV2's own calls with the types below (ticket 033). Every function stops the program (exit 3) if the platform
 * fails, except rt_th_start, which reports it. */
#ifndef RT_THREAD_H
#define RT_THREAD_H

#if defined(__lv2ppu__)
#include <sys/mutex.h> /* first: sys/cond.h needs its ppu-lv2.h */
#include <sys/cond.h>
#include <sys/thread.h>

/* (033) An LV2 mutex, created on first use when statically initialised: state 0 not created, 1 being created, 2
 * ready (id valid). */
typedef struct {
  int state;
  sys_mutex_t id;
} rt_th_mutex;
/* (033) LV2 binds a condition variable to one mutex when it creates it, so it is created by its first wait: bound 0
 * (no LV2 object yet) or 1 (id is bound to the LV2 mutex `mutex`). gen counts destroys and rebinds; waiters counts
 * the threads in a wait. */
typedef struct {
  unsigned bound, gen, waiters;
  sys_cond_t id;
  sys_mutex_t mutex;
} rt_th_cond;
typedef sys_ppu_thread_t rt_th_thread;
#define RT_TH_MUTEX_INIT {0, 0}
#define RT_TH_COND_INIT {0, 0, 0, 0, 0}
#else
#include <pthread.h>

typedef pthread_mutex_t rt_th_mutex;
typedef pthread_cond_t rt_th_cond;
typedef pthread_t rt_th_thread;
#define RT_TH_MUTEX_INIT PTHREAD_MUTEX_INITIALIZER
#define RT_TH_COND_INIT PTHREAD_COND_INITIALIZER
#endif

static void rt_th_mutex_init(rt_th_mutex *m);
static void rt_th_mutex_destroy(rt_th_mutex *m);
static void rt_th_lock(rt_th_mutex *m);
static void rt_th_unlock(rt_th_mutex *m);
static void rt_th_cond_init(rt_th_cond *c);
static void rt_th_cond_destroy(rt_th_cond *c);
static void rt_th_wait(rt_th_cond *c, rt_th_mutex *m);
static void rt_th_signal(rt_th_cond *c);
static void rt_th_broadcast(rt_th_cond *c);
/* Starts fn(arg) on a new host thread; 0 on success, -1 when the platform cannot start one. */
static int rt_th_start(rt_th_thread *t, void *(*fn)(void *), void *arg);
static void rt_th_join(rt_th_thread t);
static void rt_th_yield(void);
/* The calling host thread's pointer: NULL until rt_th_set_current sets it. */
static void *rt_th_current(void);
static void rt_th_set_current(void *p);

#endif
