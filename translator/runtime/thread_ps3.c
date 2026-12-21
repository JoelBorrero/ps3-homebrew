/* thread_ps3.c: thread.h on the PS3's LV2 calls (ticket 033; docs/translator.md, "On the PS3 (033)"). Included at
 * the end of runtime.c instead of thread.c when RT_THREADS is defined and ppu-gcc builds it (__lv2ppu__). It uses only
 * PSL1GHT's LV2 calls (liblv2: sysThread*, sysMutex*, sysCond*), not PSL1GHT's POSIX threads library.
 *
 * - Mutexes are LV2 mutexes: not recursive, FIFO. A statically initialised one (RT_TH_MUTEX_INIT) is created on
 *   first use; its state word makes that safe (0 not created, 1 being created, 2 ready), and a thread that finds it
 *   being created yields until it is ready. Every thread runs at its creator's priority, so the creator is never
 *   starved by a yielding thread of higher priority.
 * - LV2 binds a condition variable to one mutex when it creates it, so a condition variable is created by its first
 *   wait, bound to that wait's mutex; a wait with another mutex, while no thread waits, destroys and re-creates it.
 *   It records the LV2 id of its mutex (never the rt_th_mutex, whose memory can be reused).
 * - LV2 refuses to destroy a mutex that condition variables are still bound to (EPERM): a semaphore's mutex is
 *   destroyed before its condition variable. Such a mutex goes on a pending list and is destroyed when the last
 *   condition variable bound to it is destroyed or rebound.
 * - The calling thread's pointer is a _Thread_local variable (newlib on this toolchain keeps its own per-thread
 *   state in TLS too, and liblv2's sysThreadCreate sets TLS up for each thread).
 * Every LV2 error stops the program (exit 3), except a failed sysThreadCreate, which rt_th_start reports. */
#include <lv2/thread.h>
#include <setjmp.h>

/* For pthread.c's -Werror build on the PS3: newlib declares longjmp without noreturn, and pthread.c's _Noreturn
 * rt_c_pthread_exit ends with one ("'noreturn' function does return"). GCC merges the attribute into newlib's
 * declaration. It lives here because this is the only PS3-only file included before pthread.c. */
void longjmp(jmp_buf env, int val) __attribute__((noreturn));

#define RT_TH_CELL_ESRCH ((s32)0x80010005) /* LV2's "no such object" */
#define RT_TH_CELL_EPERM ((s32)0x80010009) /* sysMutexDestroy: condition variables are still bound to the mutex */
#define RT_TH_STACK (256 * 1024)           /* each host thread's stack (the guest's stack is in the guest heap) */
#define RT_TH_PENDING 32                   /* mutexes waiting for their condition variables to go */

_Noreturn static void rt_th_fail(const char *what, int err)
{
  fprintf(stderr, "recomp: host %s failed (error 0x%08x)\n", what, (unsigned)err);
  rt_fatal();
}

_Noreturn static void rt_th_stop(const char *what)
{
  fprintf(stderr, "recomp: %s\n", what);
  rt_fatal();
}

static void rt_th_create_mutex(sys_mutex_t *id)
{
  sys_mutex_attr_t attr;
  s32 e;
  sysMutexAttrInitialize(attr); /* not shared (0x200), not recursive, not adaptive */
  attr.attr_protocol = SYS_MUTEX_PROTOCOL_FIFO;
  e = sysMutexCreate(id, &attr);
  if (e)
    rt_th_fail("sysMutexCreate", e);
}

/* Makes sure m's LV2 mutex exists: the first thread to find it not created creates it, the others yield until the
 * id is written (acquire loads, release store of 2). */
static void rt_th_ready(rt_th_mutex *m)
{
  int s = __atomic_load_n(&m->state, __ATOMIC_ACQUIRE);
  if (s == 2)
    return;
  if (s == 0 && __atomic_compare_exchange_n(&m->state, &s, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)) {
    sys_mutex_t id;
    rt_th_create_mutex(&id);
    m->id = id;
    __atomic_store_n(&m->state, 2, __ATOMIC_RELEASE);
    return;
  }
  while (__atomic_load_n(&m->state, __ATOMIC_ACQUIRE) != 2)
    sysThreadYield();
}

static void rt_th_mutex_init(rt_th_mutex *m)
{
  sys_mutex_t id;
  rt_th_create_mutex(&id);
  m->id = id;
  __atomic_store_n(&m->state, 2, __ATOMIC_RELEASE);
}

static void rt_th_lock(rt_th_mutex *m)
{
  s32 e;
  rt_th_ready(m);
  e = sysMutexLock(m->id, 0);
  if (e)
    rt_th_fail("sysMutexLock", e);
}

static void rt_th_unlock(rt_th_mutex *m)
{
  s32 e = sysMutexUnlock(m->id);
  if (e)
    rt_th_fail("sysMutexUnlock", e);
}

/* The lock of the pending list and of every condition variable's creation, rebinding and destruction. */
static rt_th_mutex rt_th_admin = RT_TH_MUTEX_INIT;
static sys_mutex_t rt_th_pending[RT_TH_PENDING];
static int rt_th_npending;

/* With rt_th_admin held: destroys the pending mutex id, if it is on the list and no condition variable is bound to
 * it any more (LV2 keeps that count, and says EPERM while it is not 0). */
static void rt_th_retry_pending(sys_mutex_t id)
{
  int i;
  s32 e;
  for (i = 0; i < rt_th_npending && rt_th_pending[i] != id; i++)
    ;
  if (i == rt_th_npending)
    return;
  e = sysMutexDestroy(id);
  if (e == RT_TH_CELL_EPERM)
    return;
  if (e)
    rt_th_fail("sysMutexDestroy", e);
  rt_th_pending[i] = rt_th_pending[--rt_th_npending];
}

static void rt_th_mutex_destroy(rt_th_mutex *m)
{
  s32 e;
  if (__atomic_load_n(&m->state, __ATOMIC_ACQUIRE) != 2)
    return; /* never used: no LV2 mutex */
  rt_th_lock(&rt_th_admin);
  e = sysMutexDestroy(m->id);
  if (e == RT_TH_CELL_EPERM) {
    if (rt_th_npending == RT_TH_PENDING)
      rt_th_stop("too many destroyed mutexes still have condition variables bound to them");
    rt_th_pending[rt_th_npending++] = m->id;
  } else if (e) {
    rt_th_fail("sysMutexDestroy", e);
  }
  rt_th_unlock(&rt_th_admin);
  __atomic_store_n(&m->state, 0, __ATOMIC_RELEASE);
}

static void rt_th_cond_init(rt_th_cond *c)
{
  rt_th_cond unbound = RT_TH_COND_INIT;
  *c = unbound;
}

/* With rt_th_admin held: destroys c's LV2 condition variable (it must be bound), then the mutex it was bound to if
 * that one is pending. gen changes first, so a signal that then finds the old id gone knows why. */
static void rt_th_drop(rt_th_cond *c)
{
  s32 e;
  sys_mutex_t mutex = __atomic_load_n(&c->mutex, __ATOMIC_RELAXED);
  __atomic_store_n(&c->gen, __atomic_load_n(&c->gen, __ATOMIC_RELAXED) + 1, __ATOMIC_SEQ_CST);
  __atomic_store_n(&c->bound, 0, __ATOMIC_SEQ_CST);
  e = sysCondDestroy(__atomic_load_n(&c->id, __ATOMIC_RELAXED));
  if (e)
    rt_th_fail("sysCondDestroy", e);
  rt_th_retry_pending(mutex);
}

static void rt_th_cond_destroy(rt_th_cond *c)
{
  rt_th_lock(&rt_th_admin);
  if (__atomic_load_n(&c->bound, __ATOMIC_ACQUIRE))
    rt_th_drop(c);
  rt_th_unlock(&rt_th_admin);
}

/* Binds c to the LV2 mutex id, creating (or re-creating) its LV2 condition variable. The caller holds that mutex. */
static void rt_th_bind(rt_th_cond *c, sys_mutex_t id)
{
  rt_th_lock(&rt_th_admin);
  if (!__atomic_load_n(&c->bound, __ATOMIC_ACQUIRE) || __atomic_load_n(&c->mutex, __ATOMIC_RELAXED) != id) {
    sys_cond_attr_t attr;
    sys_cond_t cid;
    s32 e;
    if (__atomic_load_n(&c->bound, __ATOMIC_ACQUIRE)) {
      if (__atomic_load_n(&c->waiters, __ATOMIC_SEQ_CST))
        rt_th_stop("a condition variable waited on with a second mutex while threads wait with the first");
      rt_th_drop(c);
    }
    sysCondAttrInitialize(attr); /* 0x200: not shared, whatever the macro's name says */
    e = sysCondCreate(&cid, id, &attr);
    if (e)
      rt_th_fail("sysCondCreate", e);
    __atomic_store_n(&c->id, cid, __ATOMIC_RELAXED);
    __atomic_store_n(&c->mutex, id, __ATOMIC_RELAXED);
    __atomic_store_n(&c->bound, 1, __ATOMIC_SEQ_CST);
  }
  rt_th_unlock(&rt_th_admin);
}

static void rt_th_wait(rt_th_cond *c, rt_th_mutex *m)
{
  s32 e;
  if (!__atomic_load_n(&c->bound, __ATOMIC_ACQUIRE) || __atomic_load_n(&c->mutex, __ATOMIC_RELAXED) != m->id)
    rt_th_bind(c, m->id);
  /* The count changes only while m is held: sysCondWait releases m and takes it back before it returns. */
  __atomic_add_fetch(&c->waiters, 1, __ATOMIC_SEQ_CST);
  e = sysCondWait(__atomic_load_n(&c->id, __ATOMIC_RELAXED), 0);
  __atomic_sub_fetch(&c->waiters, 1, __ATOMIC_SEQ_CST);
  if (e)
    rt_th_fail("sysCondWait", e);
}

/* Signal (all = 0) or broadcast. An unbound condition variable has no waiters. An ESRCH after the variable was
 * destroyed or rebound meanwhile (gen changed) is not an error either: it had no waiters then. */
static void rt_th_wake(rt_th_cond *c, int all)
{
  unsigned gen = __atomic_load_n(&c->gen, __ATOMIC_SEQ_CST);
  sys_cond_t id;
  s32 e;
  if (!__atomic_load_n(&c->bound, __ATOMIC_SEQ_CST))
    return;
  id = __atomic_load_n(&c->id, __ATOMIC_RELAXED);
  e = all ? sysCondBroadcast(id) : sysCondSignal(id);
  if (!e || (e == RT_TH_CELL_ESRCH && __atomic_load_n(&c->gen, __ATOMIC_SEQ_CST) != gen))
    return;
  rt_th_fail(all ? "sysCondBroadcast" : "sysCondSignal", e);
}

static void rt_th_signal(rt_th_cond *c)
{
  rt_th_wake(c, 0);
}

static void rt_th_broadcast(rt_th_cond *c)
{
  rt_th_wake(c, 1);
}

/* fn and arg travel to the new thread in a heap block, which the trampoline frees. */
typedef struct {
  void *(*fn)(void *);
  void *arg;
} rt_th_boot;

static void rt_th_trampoline(void *p)
{
  rt_th_boot b = *(rt_th_boot *)p;
  free(p);
  b.fn(b.arg); /* a guest's pthread_exit unwinds inside fn (c_thread_main) and returns here too */
  sysThreadExit(0);
}

static char rt_th_name[] = "guest";

static int rt_th_start(rt_th_thread *t, void *(*fn)(void *), void *arg)
{
  sys_ppu_thread_t self;
  s32 prio, e;
  rt_th_boot *b;
  e = sysThreadGetId(&self);
  if (e)
    rt_th_fail("sysThreadGetId", e);
  e = sysThreadGetPriority(self, &prio);
  if (e)
    rt_th_fail("sysThreadGetPriority", e);
  b = malloc(sizeof *b);
  if (!b)
    return -1;
  b->fn = fn;
  b->arg = arg;
  if (sysThreadCreate(t, rt_th_trampoline, b, prio, RT_TH_STACK, THREAD_JOINABLE, rt_th_name)) {
    free(b);
    return -1;
  }
  return 0;
}

static void rt_th_join(rt_th_thread t)
{
  u64 result;
  s32 e = sysThreadJoin(t, &result);
  if (e)
    rt_th_fail("sysThreadJoin", e);
}

static void rt_th_yield(void)
{
  sysThreadYield();
}

static _Thread_local void *rt_th_cur;

static void *rt_th_current(void)
{
  return rt_th_cur;
}

static void rt_th_set_current(void *p)
{
  rt_th_cur = p;
}
