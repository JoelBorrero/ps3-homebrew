/* thread.h: the host thread layer of the runtime (ticket 031; docs/translator.md, "Threads (031)"). Included by
 * runtime.c only when RT_THREADS is defined. Everything the runtime needs from the platform's threads is here: plain
 * mutexes, condition variables, starting and joining a host thread, yielding, and one pointer per host thread (the
 * guest thread it runs). thread.c implements it with POSIX threads for the hosts; the PS3 backend (a later ticket)
 * replaces thread.c and the types below. Every function stops the program (exit 3) if the platform fails, except
 * rt_th_start, which reports it. */
#ifndef RT_THREAD_H
#define RT_THREAD_H

#include <pthread.h>

typedef pthread_mutex_t rt_th_mutex;
typedef pthread_cond_t rt_th_cond;
typedef pthread_t rt_th_thread;
#define RT_TH_MUTEX_INIT PTHREAD_MUTEX_INITIALIZER
#define RT_TH_COND_INIT PTHREAD_COND_INITIALIZER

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
