/* thread.c: thread.h on POSIX threads (ticket 031). Included at the end of runtime.c only when RT_THREADS is
 * defined; runtime.c defines _XOPEN_SOURCE for it. The calling thread's pointer is a pthread key. */
#include <sched.h>

static pthread_key_t rt_th_key;
static pthread_once_t rt_th_key_once = PTHREAD_ONCE_INIT;

_Noreturn static void rt_th_fail(const char *what, int err)
{
  fprintf(stderr, "recomp: host %s failed (error %d)\n", what, err);
  rt_fatal();
}

static void rt_th_mutex_init(rt_th_mutex *m)
{
  int e = pthread_mutex_init(m, NULL);
  if (e)
    rt_th_fail("pthread_mutex_init", e);
}

static void rt_th_mutex_destroy(rt_th_mutex *m)
{
  int e = pthread_mutex_destroy(m);
  if (e)
    rt_th_fail("pthread_mutex_destroy", e);
}

static void rt_th_lock(rt_th_mutex *m)
{
  int e = pthread_mutex_lock(m);
  if (e)
    rt_th_fail("pthread_mutex_lock", e);
}

static void rt_th_unlock(rt_th_mutex *m)
{
  int e = pthread_mutex_unlock(m);
  if (e)
    rt_th_fail("pthread_mutex_unlock", e);
}

static void rt_th_cond_init(rt_th_cond *c)
{
  int e = pthread_cond_init(c, NULL);
  if (e)
    rt_th_fail("pthread_cond_init", e);
}

static void rt_th_cond_destroy(rt_th_cond *c)
{
  int e = pthread_cond_destroy(c);
  if (e)
    rt_th_fail("pthread_cond_destroy", e);
}

static void rt_th_wait(rt_th_cond *c, rt_th_mutex *m)
{
  int e = pthread_cond_wait(c, m);
  if (e)
    rt_th_fail("pthread_cond_wait", e);
}

static void rt_th_signal(rt_th_cond *c)
{
  int e = pthread_cond_signal(c);
  if (e)
    rt_th_fail("pthread_cond_signal", e);
}

static void rt_th_broadcast(rt_th_cond *c)
{
  int e = pthread_cond_broadcast(c);
  if (e)
    rt_th_fail("pthread_cond_broadcast", e);
}

static int rt_th_start(rt_th_thread *t, void *(*fn)(void *), void *arg)
{
  return pthread_create(t, NULL, fn, arg) ? -1 : 0;
}

static void rt_th_join(rt_th_thread t)
{
  int e = pthread_join(t, NULL);
  if (e)
    rt_th_fail("pthread_join", e);
}

static void rt_th_yield(void)
{
  sched_yield();
}

static void rt_th_key_make(void)
{
  int e = pthread_key_create(&rt_th_key, NULL);
  if (e)
    rt_th_fail("pthread_key_create", e);
}

static void *rt_th_current(void)
{
  pthread_once(&rt_th_key_once, rt_th_key_make);
  return pthread_getspecific(rt_th_key);
}

static void rt_th_set_current(void *p)
{
  int e;
  pthread_once(&rt_th_key_once, rt_th_key_make);
  e = pthread_setspecific(rt_th_key, p);
  if (e)
    rt_th_fail("pthread_setspecific", e);
}
