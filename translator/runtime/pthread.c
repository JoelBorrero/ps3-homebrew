/* pthread.c: the thread wrappers (ticket 031; docs/translator.md, "Threads (031)"). Included at the end of runtime.c
 * only when RT_THREADS is defined, after libc.c (whose helpers it uses) and thread.c (the host thread layer).
 *
 * Each guest thread is a host thread running the dispatch loop on its own guest_cpu, with its own stack (a heap
 * block), thread-local block and errno word. The guest's pthread_t is a small number (1 for the main thread).
 * Guest synchronisation objects (pthread_mutex_t, pthread_cond_t, sem_t) are guest memory: the runtime keeps a host
 * object for each guest address, made on first use, so statically initialised objects work, and removed by the
 * destroy call. Error numbers are the guest's (Linux) values. */
#include <setjmp.h>

#define GUEST_EPERM 1
#define GUEST_ESRCH 3
#define GUEST_EAGAIN 11
#define GUEST_EDEADLK 35
#define C_STACK_SIZE (UINT64_C(256) * 1024) /* each thread's stack, from the heap */
#define C_KEYS 128                          /* PTHREAD_KEYS_MAX is 1024 in glibc; 128 here */
#define C_DESTRUCTOR_ROUNDS 4               /* PTHREAD_DESTRUCTOR_ITERATIONS */

typedef struct c_thread {
  guest_cpu *cpu;
  guest_cpu own;              /* the CPU of a thread the guest started (cpu points here) */
  rt_th_thread host;
  uint64_t id, result, stack, tls_blk, errno_addr;
  int is_main;
  jmp_buf exit_to;            /* pthread_exit unwinds the host thread to here */
  uint64_t key_seq[C_KEYS], key_val[C_KEYS];
  struct c_thread *next;
} c_thread;

static rt_th_mutex c_thr_lock = RT_TH_MUTEX_INIT; /* the thread list, the keys and the object map */
static c_thread *c_threads;
static uint64_t c_next_id = 1;
static c_thread c_main_thread;
static struct {
  uint64_t seq, destructor; /* seq 0: free */
} c_keys[C_KEYS];
static uint64_t c_key_seq;

static c_thread *c_self(void)
{
  c_thread *t = rt_th_current();
  return t ? t : &c_main_thread;
}

static uint64_t c_thread_errno(void)
{
  return c_self()->errno_addr;
}

static void c_threads_start(guest_cpu *cpu)
{
  c_main_thread.cpu = cpu;
  c_main_thread.id = c_next_id++;
  c_main_thread.errno_addr = c_errno_addr;
  c_main_thread.is_main = 1;
  c_threads = &c_main_thread;
  rt_th_set_current(&c_main_thread);
}

/* A nested run of the dispatch loop in the calling thread: fn(arg), returning to RT_RET_NESTED; every guest register
 * is as it was afterwards. */
static void c_nested(guest_cpu *cpu, uint64_t fn, uint64_t arg)
{
  guest_cpu saved = *cpu;
  cpu->x[0] = arg;
  cpu->x[30] = RT_RET_NESTED;
  cpu->pc = fn;
  c_loop(cpu, RT_RET_NESTED);
  *cpu = saved;
}

_Noreturn static void c_thread_stop(const char *what, uint64_t at)
{
  fprintf(stderr, "recomp: %s at 0x%llx\n", what, (unsigned long long)at);
  rt_fatal();
}

/* ---- Host objects by guest address */

enum { C_OBJ_MUTEX = 1, C_OBJ_COND, C_OBJ_SEM };
static const char *const c_obj_names[] = {"", "a mutex", "a condition variable", "a semaphore"};

typedef struct {
  rt_th_mutex m;
  int recursive;
  c_thread *owner;
  uint64_t depth;
} c_mutex;

/* owner is read by other threads (a recursive lock compares it with itself), so it is accessed atomically. */
#define C_OWNER(m) __atomic_load_n(&(m)->owner, __ATOMIC_RELAXED)
#define C_SET_OWNER(m, t) __atomic_store_n(&(m)->owner, (t), __ATOMIC_RELAXED)

typedef struct {
  rt_th_cond c;
} c_cond;

typedef struct {
  rt_th_mutex m;
  rt_th_cond c;
  uint32_t value;
} c_sem;

typedef struct c_obj {
  uint64_t addr;
  int kind;
  void *p;
  struct c_obj *next;
} c_obj;

#define C_OBJ_BUCKETS 256
static c_obj *c_objs[C_OBJ_BUCKETS];

static unsigned c_obj_hash(uint64_t addr)
{
  return (unsigned)((addr >> 3) ^ (addr >> 11)) % C_OBJ_BUCKETS;
}

static void *c_host_alloc(size_t n)
{
  void *p = calloc(1, n);
  if (!p) {
    fprintf(stderr, "recomp: out of host memory for threads\n");
    rt_fatal();
  }
  return p;
}

static void *c_obj_new(int kind, uint64_t addr, uint64_t at)
{
  if (kind == C_OBJ_MUTEX) {
    c_mutex *m = c_host_alloc(sizeof *m);
    uint32_t type = (uint32_t)g_ld32(addr + 16, at); /* glibc's __kind */
    if (type > 3 || type == 2)
      c_thread_stop("unsupported mutex type (only normal and recursive)", at);
    m->recursive = type == 1;
    rt_th_mutex_init(&m->m);
    return m;
  }
  if (kind == C_OBJ_COND) {
    c_cond *c = c_host_alloc(sizeof *c);
    rt_th_cond_init(&c->c);
    return c;
  }
  {
    c_sem *s = c_host_alloc(sizeof *s);
    rt_th_mutex_init(&s->m);
    rt_th_cond_init(&s->c);
    return s;
  }
}

static void c_obj_free(int kind, void *p)
{
  if (kind == C_OBJ_MUTEX) {
    rt_th_mutex_destroy(&((c_mutex *)p)->m);
  } else if (kind == C_OBJ_COND) {
    rt_th_cond_destroy(&((c_cond *)p)->c);
  } else {
    rt_th_mutex_destroy(&((c_sem *)p)->m);
    rt_th_cond_destroy(&((c_sem *)p)->c);
  }
  free(p);
}

/* The host object for the guest object at addr, made on first use. A guest object needs 8-byte alignment. */
static void *c_obj_get(int kind, uint64_t addr, uint64_t at)
{
  c_obj *o;
  void *p;
  if (addr & 7)
    rt_bad_address(addr, at);
  c_ptr(addr, kind == C_OBJ_SEM ? 32 : 48, at);
  rt_th_lock(&c_thr_lock);
  for (o = c_objs[c_obj_hash(addr)]; o; o = o->next)
    if (o->addr == addr)
      break;
  if (o && o->kind != kind) {
    fprintf(stderr, "recomp: guest object 0x%llx used as %s and as %s at 0x%llx\n", (unsigned long long)addr,
            c_obj_names[o->kind], c_obj_names[kind], (unsigned long long)at);
    rt_fatal();
  }
  if (!o) {
    o = c_host_alloc(sizeof *o);
    o->addr = addr;
    o->kind = kind;
    o->p = c_obj_new(kind, addr, at);
    o->next = c_objs[c_obj_hash(addr)];
    c_objs[c_obj_hash(addr)] = o;
  }
  p = o->p;
  rt_th_unlock(&c_thr_lock);
  return p;
}

/* Removes the host object for addr, if there is one (destroy, and init over an object already used). */
static void c_obj_remove(uint64_t addr)
{
  c_obj **pp, *o = NULL;
  rt_th_lock(&c_thr_lock);
  for (pp = &c_objs[c_obj_hash(addr)]; *pp; pp = &(*pp)->next)
    if ((*pp)->addr == addr) {
      o = *pp;
      *pp = o->next;
      break;
    }
  rt_th_unlock(&c_thr_lock);
  if (o) {
    c_obj_free(o->kind, o->p);
    free(o);
  }
}

/* ---- Threads */

static void c_thread_free_memory(c_thread *t)
{
  if (t->stack)
    c_release(t->stack, c_block(t->stack), 0);
  if (t->tls_blk)
    c_release(t->tls_blk, c_block(t->tls_blk), 0);
  t->stack = t->tls_blk = 0;
}

/* Runs the destructors of the thread's non-NULL key values, as glibc does: each value set to NULL first, up to
 * C_DESTRUCTOR_ROUNDS rounds while values remain. */
static void c_run_destructors(c_thread *t)
{
  int round, k, again = 1;
  for (round = 0; round < C_DESTRUCTOR_ROUNDS && again; round++) {
    again = 0;
    for (k = 0; k < C_KEYS; k++) {
      uint64_t v, d;
      rt_th_lock(&c_thr_lock);
      v = c_keys[k].seq && t->key_seq[k] == c_keys[k].seq ? t->key_val[k] : 0;
      d = c_keys[k].destructor;
      t->key_val[k] = 0;
      rt_th_unlock(&c_thr_lock);
      if (v && d) {
        again = 1;
        t->cpu->sp = t->stack + C_STACK_SIZE - 16;
        c_nested(t->cpu, d, v);
      }
    }
  }
}

static void *c_thread_main(void *arg)
{
  c_thread *t = arg;
  rt_th_set_current(t);
  if (!setjmp(t->exit_to)) {
    c_loop(t->cpu, RT_RET_THREAD);
    t->result = t->cpu->x[0];
  }
  if (!setjmp(t->exit_to))
    c_run_destructors(t);
  c_thread_free_memory(t);
  return NULL;
}

/* int pthread_create(pthread_t *thread, const pthread_attr_t *attr, void *(*start)(void *), void *arg): attr must
 * be NULL. EAGAIN when the heap has no room for the stack or the thread-local block, or the host cannot start a
 * thread. */
void rt_c_pthread_create(guest_cpu *cpu, uint64_t at)
{
  uint64_t out = cpu->x[0], start = cpu->x[2], arg = cpu->x[3];
  c_thread *t;
  if (cpu->x[1])
    c_thread_stop("unsupported pthread_create attributes (only NULL)", at);
  c_ptr(out, 8, at);
  t = c_host_alloc(sizeof *t);
  t->cpu = &t->own;
  t->stack = c_alloc(C_STACK_SIZE, at);
  if (t->stack && c_tls) {
    t->own.tpidr = c_tls_new(&t->tls_blk, at);
    if (!t->own.tpidr) {
      c_thread_free_memory(t);
      t->stack = 0;
    }
  }
  if (!t->stack) {
    free(t);
    cpu->x[0] = GUEST_EAGAIN;
    return;
  }
  /* The errno word sits at the stack's top; SP is 16 bytes below. */
  t->errno_addr = t->stack + C_STACK_SIZE - 16;
  g_st64(t->errno_addr, 0, at);
  t->own.sp = t->stack + C_STACK_SIZE - 16;
  t->own.x[0] = arg;
  t->own.x[30] = RT_RET_THREAD;
  t->own.pc = start;
  rt_th_lock(&c_thr_lock);
  t->id = c_next_id++;
  t->next = c_threads;
  c_threads = t;
  rt_th_unlock(&c_thr_lock);
  g_st64(out, t->id, at); /* before the thread runs, as glibc does */
  if (rt_th_start(&t->host, c_thread_main, t)) {
    c_thread **pp;
    rt_th_lock(&c_thr_lock);
    for (pp = &c_threads; *pp != t; pp = &(*pp)->next)
      ;
    *pp = t->next;
    rt_th_unlock(&c_thr_lock);
    c_thread_free_memory(t);
    free(t);
    cpu->x[0] = GUEST_EAGAIN;
    return;
  }
  cpu->x[0] = 0;
}

/* int pthread_join(pthread_t thread, void **retval) */
void rt_c_pthread_join(guest_cpu *cpu, uint64_t at)
{
  uint64_t id = cpu->x[0], out = cpu->x[1];
  c_thread *t, **pp;
  rt_th_lock(&c_thr_lock);
  for (pp = &c_threads; *pp && (*pp)->id != id; pp = &(*pp)->next)
    ;
  t = *pp;
  if (t && !t->is_main && t != c_self())
    *pp = t->next; /* one join only */
  rt_th_unlock(&c_thr_lock);
  if (!t || t->is_main) {
    cpu->x[0] = t ? GUEST_EDEADLK : GUEST_ESRCH;
    return;
  }
  if (t == c_self()) {
    cpu->x[0] = GUEST_EDEADLK;
    return;
  }
  rt_th_join(t->host);
  if (out)
    g_st64(out, t->result, at);
  free(t);
  cpu->x[0] = 0;
}

/* void pthread_exit(void *retval): unwinds the host thread to its start. From the main thread it is unsupported. */
_Noreturn void rt_c_pthread_exit(guest_cpu *cpu, uint64_t at)
{
  c_thread *t = c_self();
  if (t->is_main)
    c_thread_stop("pthread_exit from the main thread is not supported", at);
  t->result = cpu->x[0];
  longjmp(t->exit_to, 1);
}

void rt_c_pthread_self(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  cpu->x[0] = c_self()->id;
}

/* int pthread_once(pthread_once_t *once, void (*init)(void)): the int at once goes 0 (not run), 1 (running), 2
 * (done); a thread that finds it running waits. init runs as a nested run in the calling thread. */
static rt_th_cond c_once_cond = RT_TH_COND_INIT;

void rt_c_pthread_once(guest_cpu *cpu, uint64_t at)
{
  uint64_t ctl = cpu->x[0], fn = cpu->x[1];
  uint64_t st;
  c_thread *const volatile self = c_self(); /* volatile: kept across setjmp/longjmp, no -Wclobbered (033) */
  jmp_buf outer;
  if (ctl & 3)
    rt_bad_address(ctl, at);
  rt_th_lock(&c_thr_lock);
  while ((st = g_ld32(ctl, at)) == 1)
    rt_th_wait(&c_once_cond, &c_thr_lock);
  if (st == 2) {
    rt_th_unlock(&c_thr_lock);
    cpu->x[0] = 0;
    return;
  }
  g_st32(ctl, 1, at);
  rt_th_unlock(&c_thr_lock);
  /* If the routine leaves through pthread_exit, the control goes back to 0 (not run) and the waiters wake, as glibc
   * does on cancellation; then the thread goes on unwinding to its start. */
  memcpy(outer, self->exit_to, sizeof outer);
  if (setjmp(self->exit_to)) {
    rt_th_lock(&c_thr_lock);
    g_st32(ctl, 0, at);
    rt_th_broadcast(&c_once_cond);
    rt_th_unlock(&c_thr_lock);
    memcpy(self->exit_to, outer, sizeof outer);
    longjmp(self->exit_to, 1);
  }
  c_nested(cpu, fn, 0);
  memcpy(self->exit_to, outer, sizeof outer);
  rt_th_lock(&c_thr_lock);
  g_st32(ctl, 2, at);
  rt_th_broadcast(&c_once_cond);
  rt_th_unlock(&c_thr_lock);
  cpu->x[0] = 0;
}

/* ---- Mutexes: normal and recursive. The type is glibc's __kind (offset 16 of pthread_mutex_t), read on first use,
 * so PTHREAD_MUTEX_INITIALIZER and PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP work; pthread_mutex_init writes it. A
 * pthread_mutexattr_t holds the type in its first int. */

void rt_c_pthread_mutexattr_init(guest_cpu *cpu, uint64_t at)
{
  g_st32(cpu->x[0], 0, at);
  cpu->x[0] = 0;
}

void rt_c_pthread_mutexattr_settype(guest_cpu *cpu, uint64_t at)
{
  uint32_t type = (uint32_t)cpu->x[1];
  if (type > 3) {
    cpu->x[0] = GUEST_EINVAL;
    return;
  }
  g_st32(cpu->x[0], type, at);
  cpu->x[0] = 0;
}

void rt_c_pthread_mutexattr_destroy(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  cpu->x[0] = 0;
}

void rt_c_pthread_mutex_init(guest_cpu *cpu, uint64_t at)
{
  uint64_t m = cpu->x[0], attr = cpu->x[1];
  uint32_t type = attr ? (uint32_t)g_ld32(attr, at) : 0;
  memset(c_ptr(m, 48, at), 0, 48);
  g_st32(m + 16, type, at);
  c_obj_remove(m);
  c_obj_get(C_OBJ_MUTEX, m, at);
  cpu->x[0] = 0;
}

void rt_c_pthread_mutex_lock(guest_cpu *cpu, uint64_t at)
{
  c_mutex *m = c_obj_get(C_OBJ_MUTEX, cpu->x[0], at);
  c_thread *self = c_self();
  if (m->recursive && C_OWNER(m) == self) {
    m->depth++;
  } else {
    rt_th_lock(&m->m);
    C_SET_OWNER(m, self);
    m->depth = 1;
  }
  cpu->x[0] = 0;
}

void rt_c_pthread_mutex_unlock(guest_cpu *cpu, uint64_t at)
{
  c_mutex *m = c_obj_get(C_OBJ_MUTEX, cpu->x[0], at);
  if (m->recursive) {
    if (C_OWNER(m) != c_self()) {
      cpu->x[0] = GUEST_EPERM;
      return;
    }
    if (--m->depth) {
      cpu->x[0] = 0;
      return;
    }
  }
  C_SET_OWNER(m, NULL);
  m->depth = 0;
  rt_th_unlock(&m->m);
  cpu->x[0] = 0;
}

void rt_c_pthread_mutex_destroy(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  c_obj_remove(cpu->x[0]);
  cpu->x[0] = 0;
}

/* ---- Condition variables (attributes must be NULL) */

void rt_c_pthread_cond_init(guest_cpu *cpu, uint64_t at)
{
  uint64_t c = cpu->x[0];
  if (cpu->x[1])
    c_thread_stop("unsupported pthread_cond_init attributes (only NULL)", at);
  memset(c_ptr(c, 48, at), 0, 48);
  c_obj_remove(c);
  c_obj_get(C_OBJ_COND, c, at);
  cpu->x[0] = 0;
}

void rt_c_pthread_cond_wait(guest_cpu *cpu, uint64_t at)
{
  c_cond *c = c_obj_get(C_OBJ_COND, cpu->x[0], at);
  c_mutex *m = c_obj_get(C_OBJ_MUTEX, cpu->x[1], at);
  c_thread *self = c_self();
  uint64_t depth;
  if (C_OWNER(m) != self) {
    cpu->x[0] = GUEST_EPERM;
    return;
  }
  depth = m->depth;
  C_SET_OWNER(m, NULL);
  m->depth = 0;
  rt_th_wait(&c->c, &m->m);
  C_SET_OWNER(m, self);
  m->depth = depth;
  cpu->x[0] = 0;
}

void rt_c_pthread_cond_signal(guest_cpu *cpu, uint64_t at)
{
  rt_th_signal(&((c_cond *)c_obj_get(C_OBJ_COND, cpu->x[0], at))->c);
  cpu->x[0] = 0;
}

void rt_c_pthread_cond_broadcast(guest_cpu *cpu, uint64_t at)
{
  rt_th_broadcast(&((c_cond *)c_obj_get(C_OBJ_COND, cpu->x[0], at))->c);
  cpu->x[0] = 0;
}

void rt_c_pthread_cond_destroy(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  c_obj_remove(cpu->x[0]);
  cpu->x[0] = 0;
}

/* ---- Thread-specific keys. A key is an index; each creation gets a new sequence number, so a value set under a
 * deleted key is not seen under a new key with the same index. */

void rt_c_pthread_key_create(guest_cpu *cpu, uint64_t at)
{
  uint64_t out = cpu->x[0], d = cpu->x[1];
  int k;
  c_ptr(out, 4, at);
  rt_th_lock(&c_thr_lock);
  for (k = 0; k < C_KEYS && c_keys[k].seq; k++)
    ;
  if (k < C_KEYS) {
    c_keys[k].seq = ++c_key_seq;
    c_keys[k].destructor = d;
  }
  rt_th_unlock(&c_thr_lock);
  if (k == C_KEYS) {
    cpu->x[0] = GUEST_EAGAIN;
    return;
  }
  g_st32(out, (uint64_t)k, at);
  cpu->x[0] = 0;
}

void rt_c_pthread_key_delete(guest_cpu *cpu, uint64_t at)
{
  uint32_t k = (uint32_t)cpu->x[0];
  (void)at;
  rt_th_lock(&c_thr_lock);
  if (k < C_KEYS && c_keys[k].seq) {
    c_keys[k].seq = 0;
    cpu->x[0] = 0;
  } else {
    cpu->x[0] = GUEST_EINVAL;
  }
  rt_th_unlock(&c_thr_lock);
}

void rt_c_pthread_getspecific(guest_cpu *cpu, uint64_t at)
{
  uint32_t k = (uint32_t)cpu->x[0];
  c_thread *t = c_self();
  uint64_t v = 0;
  (void)at;
  rt_th_lock(&c_thr_lock);
  if (k < C_KEYS && c_keys[k].seq && t->key_seq[k] == c_keys[k].seq)
    v = t->key_val[k];
  rt_th_unlock(&c_thr_lock);
  cpu->x[0] = v;
}

void rt_c_pthread_setspecific(guest_cpu *cpu, uint64_t at)
{
  uint32_t k = (uint32_t)cpu->x[0];
  c_thread *t = c_self();
  (void)at;
  rt_th_lock(&c_thr_lock);
  if (k < C_KEYS && c_keys[k].seq) {
    t->key_seq[k] = c_keys[k].seq;
    t->key_val[k] = cpu->x[1];
    cpu->x[0] = 0;
  } else {
    cpu->x[0] = GUEST_EINVAL;
  }
  rt_th_unlock(&c_thr_lock);
}

/* ---- Semaphores (unnamed; pshared is ignored: there is one process). sem_* return 0, or -1 with errno set. */

void rt_c_sem_init(guest_cpu *cpu, uint64_t at)
{
  uint64_t a = cpu->x[0];
  uint32_t value = (uint32_t)cpu->x[2];
  c_sem *s;
  if (value > C_INT_MAX) {
    c_set_errno(GUEST_EINVAL);
    cpu->x[0] = (uint32_t)-1;
    return;
  }
  memset(c_ptr(a, 32, at), 0, 32);
  c_obj_remove(a);
  s = c_obj_get(C_OBJ_SEM, a, at);
  s->value = value;
  cpu->x[0] = 0;
}

void rt_c_sem_wait(guest_cpu *cpu, uint64_t at)
{
  c_sem *s = c_obj_get(C_OBJ_SEM, cpu->x[0], at);
  rt_th_lock(&s->m);
  while (s->value == 0)
    rt_th_wait(&s->c, &s->m);
  s->value--;
  rt_th_unlock(&s->m);
  cpu->x[0] = 0;
}

void rt_c_sem_post(guest_cpu *cpu, uint64_t at)
{
  c_sem *s = c_obj_get(C_OBJ_SEM, cpu->x[0], at);
  rt_th_lock(&s->m);
  s->value++;
  rt_th_signal(&s->c);
  rt_th_unlock(&s->m);
  cpu->x[0] = 0;
}

void rt_c_sem_getvalue(guest_cpu *cpu, uint64_t at)
{
  c_sem *s = c_obj_get(C_OBJ_SEM, cpu->x[0], at);
  uint32_t v;
  rt_th_lock(&s->m);
  v = s->value;
  rt_th_unlock(&s->m);
  g_st32(cpu->x[1], v, at);
  cpu->x[0] = 0;
}

void rt_c_sem_destroy(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  c_obj_remove(cpu->x[0]);
  cpu->x[0] = 0;
}

void rt_c_sched_yield(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  rt_th_yield();
  cpu->x[0] = 0;
}
