/* cthreads: threads, locks, atomics and thread-local variables (ticket 031). Written for this project. It is built
 * twice: with -mno-outline-atomics (the atomics are exclusives: LDXR/STXR and their acquire/release forms) and, as
 * cthreads_lse, with -march=armv8.1-a as well (the LSE forms: CAS, LDADD, SWP and the others). It prints only what
 * does not depend on the order the threads run in: totals after the joins, values kept under a lock, counts of
 * completed operations, and per-thread checks folded into one result per thread. */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define NT 4
#define ITER 100000

/* ---- Atomics: 64-, 32-, 16- and 8-bit counters */
static uint64_t c64;
static uint32_t c32cas;
static uint16_t c16;
static uint8_t c8cas;
static uint64_t xchg_sum, xchg_slot;
static uint32_t bits_or, bits_and = 0xffffffffu, bits_xor;

static void *atomics(void *arg)
{
  uintptr_t id = (uintptr_t)arg;
  uint32_t i;
  for (i = 0; i < ITER; i++) {
    uint32_t old, nw;
    uint8_t o8;
    __atomic_fetch_add(&c64, 3, __ATOMIC_RELAXED);
    __atomic_fetch_add(&c16, 1, __ATOMIC_SEQ_CST);
    old = __atomic_load_n(&c32cas, __ATOMIC_RELAXED);
    do
      nw = old + 2;
    while (!__atomic_compare_exchange_n(&c32cas, &old, nw, 1, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED));
    if ((i & 15) == 0) {
      o8 = __atomic_load_n(&c8cas, __ATOMIC_ACQUIRE);
      while (!__atomic_compare_exchange_n(&c8cas, &o8, (uint8_t)(o8 + 1), 0, __ATOMIC_SEQ_CST, __ATOMIC_ACQUIRE))
        ;
    }
  }
  /* Exchange, or, and, xor: one each per thread (the exchanges' results plus the last value are 1 + 2 + 3 + 4). */
  __atomic_fetch_add(&xchg_sum, __atomic_exchange_n(&xchg_slot, id + 1, __ATOMIC_ACQ_REL), __ATOMIC_RELAXED);
  __atomic_fetch_or(&bits_or, 1u << (id * 4), __ATOMIC_RELEASE);
  __atomic_fetch_and(&bits_and, ~(1u << (id * 4 + 1)), __ATOMIC_ACQUIRE);
  __atomic_fetch_xor(&bits_xor, 0x11u << id, __ATOMIC_SEQ_CST);
  return (void *)(id * 10 + 1);
}

/* ---- A sum under a mutex, and per-thread heap blocks */
static pthread_mutex_t sum_lock = PTHREAD_MUTEX_INITIALIZER;
static uint64_t sum;
static uint32_t heap_ok;

static void *summer(void *arg)
{
  uintptr_t id = (uintptr_t)arg;
  uint32_t i, ok = 1;
  for (i = 1; i <= 20000; i++) {
    pthread_mutex_lock(&sum_lock);
    sum += i * (id + 1);
    pthread_mutex_unlock(&sum_lock);
    if (i % 500 == 0) {
      uint32_t *p = malloc(64 + id * 16), k;
      if (!p) {
        ok = 0;
        continue;
      }
      for (k = 0; k < 16; k++)
        p[k] = (uint32_t)(id * 1000 + k + i);
      for (k = 0; k < 16; k++)
        if (p[k] != (uint32_t)(id * 1000 + k + i))
          ok = 0;
      free(p);
    }
  }
  pthread_mutex_lock(&sum_lock);
  heap_ok += ok;
  pthread_mutex_unlock(&sum_lock);
  return NULL;
}

/* ---- Producer and consumer: a bounded buffer with two condition variables */
#define QN 8
#define ITEMS 5000
static pthread_mutex_t q_lock;
static pthread_cond_t q_notfull = PTHREAD_COND_INITIALIZER, q_notempty;
static uint32_t q_buf[QN], q_head, q_count;

static void *producer(void *arg)
{
  uint32_t i;
  (void)arg;
  for (i = 1; i <= ITEMS; i++) {
    pthread_mutex_lock(&q_lock);
    while (q_count == QN)
      pthread_cond_wait(&q_notfull, &q_lock);
    q_buf[(q_head + q_count) % QN] = i * 7;
    q_count++;
    pthread_cond_signal(&q_notempty);
    pthread_mutex_unlock(&q_lock);
  }
  return NULL;
}

static void *consumer(void *arg)
{
  uint64_t total = 0;
  uint32_t i, ordered = 1, last = 0;
  (void)arg;
  for (i = 0; i < ITEMS; i++) {
    uint32_t v;
    pthread_mutex_lock(&q_lock);
    while (q_count == 0)
      pthread_cond_wait(&q_notempty, &q_lock);
    v = q_buf[q_head];
    q_head = (q_head + 1) % QN;
    q_count--;
    pthread_cond_broadcast(&q_notfull);
    pthread_mutex_unlock(&q_lock);
    if (v <= last)
      ordered = 0;
    last = v;
    total += v;
  }
  return (void *)(uintptr_t)(total * 2 + ordered);
}

/* ---- A semaphore hand-off: ping and pong take turns */
#define ROUNDS 2000
static sem_t ping, pong;
static uint32_t turns, turn_errors;

static void *ponger(void *arg)
{
  uint32_t i;
  (void)arg;
  for (i = 0; i < ROUNDS; i++) {
    sem_wait(&ping);
    if (turns != 2 * i + 1)
      turn_errors++;
    turns++;
    sem_post(&pong);
  }
  return NULL;
}

/* ---- pthread_once, recursive mutexes, thread-specific keys, thread-local variables, errno, self */
static pthread_once_t once = PTHREAD_ONCE_INIT;
static uint32_t once_runs;
static pthread_mutex_t rec_static = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
static pthread_mutex_t rec_init;
static uint32_t rec_static_count, rec_init_count; /* one for each mutex, changed only under it */
static pthread_key_t key;
static uint32_t destructed;
static __thread uint32_t tls_data = 0x1234;
static __thread uint64_t tls_bss;
static __thread uint8_t tls_bytes[24];

static volatile size_t huge = (size_t)1 << 62;

static void once_routine(void)
{
  once_runs++;
}

static void key_destructor(void *p)
{
  __atomic_fetch_add(&destructed, (uint32_t)(uintptr_t)p, __ATOMIC_RELAXED);
}

/* Adds 1 to m's count at each depth. The yield between the read and the write lets the other threads run: if m does
 * not keep them out, counts are lost. volatile keeps the read before the yield. */
__attribute__((noinline)) static void recurse(pthread_mutex_t *m, volatile uint32_t *count, int depth)
{
  uint32_t n;
  pthread_mutex_lock(m);
  n = *count;
  sched_yield();
  *count = n + 1;
  if (depth > 0)
    recurse(m, count, depth - 1);
  pthread_mutex_unlock(m);
}

struct worker {
  pthread_t self;
  uint32_t id;
};

static void *worker(void *arg)
{
  struct worker *w = arg;
  uint32_t id = w->id, ok = 0, i;
  /* Thread-local: the initial values first, then this thread's own. */
  if (tls_data == 0x1234 && tls_bss == 0 && tls_bytes[23] == 0)
    ok |= 1;
  tls_data = id * 3;
  tls_bss = (uint64_t)id << 40;
  for (i = 0; i < sizeof tls_bytes; i++)
    tls_bytes[i] = (uint8_t)(id + i);
  pthread_once(&once, once_routine);
  recurse(&rec_static, &rec_static_count, 3);
  recurse(&rec_init, &rec_init_count, 2);
  if (pthread_getspecific(key) == NULL)
    ok |= 2;
  pthread_setspecific(key, (void *)(uintptr_t)(id + 1));
  /* errno: this thread's failed malloc and its own value are seen here and nowhere else. */
  errno = 0;
  if (malloc(huge) == NULL && errno == ENOMEM)
    ok |= 4;
  errno = (int)(100 + id);
  if (pthread_equal(pthread_self(), w->self))
    ok |= 8;
  sched_yield();
  if (pthread_getspecific(key) == (void *)(uintptr_t)(id + 1))
    ok |= 16;
  if (errno != (int)(100 + id))
    ok = 0;
  if (tls_data == id * 3 && tls_bss == (uint64_t)id << 40 && tls_bytes[5] == (uint8_t)(id + 5))
    ok |= 32;
  if (id == 2)
    pthread_exit((void *)(uintptr_t)(ok + 0x100 * id));
  return (void *)(uintptr_t)(ok + 0x100 * id);
}

/* ---- A spin-wait on volatile flags: plain loads in a loop with no call (031 plan review, M3), and fences */
static volatile uint32_t spin_go, spin_ack;
static uint32_t spin_value;

static void *spinner(void *arg)
{
  (void)arg;
  while (!spin_go)
    ;
  __atomic_thread_fence(__ATOMIC_ACQUIRE); /* DMB ISHLD */
  spin_value = spin_go * 5;
  __atomic_thread_fence(__ATOMIC_RELEASE); /* DMB ISH */
  spin_ack = 1;
  return NULL;
}

/* ---- Store buffering (031 code review): x = 1; r0 = y in one thread, y = 1; r1 = x in the other, all seq_cst (bare
 * STLR and LDAR in the guest). r0 = r1 = "old" is impossible on AArch64 and under qemu-aarch64; it needs the
 * translation to keep a release store and a later acquire load in order. Round i stores i + 1, so a value below i + 1
 * is an old one. The count of rounds that saw both old values is not printed: qemu-aarch64 8.2 itself showed one in
 * 2,000 rounds (its own LDAR/STLR mapping on an x86-64 host), so it cannot be part of the expected output, and the
 * lanes seldom show such a reordering anyway. Built with -DCTHREADS_SB_REPORT it is printed, for a run on hardware
 * (the PS3 backend ticket). */
#define SB_ROUNDS 2000
static uint32_t sb_x, sb_y, sb_start, sb_done, sb_forbidden;
static uint32_t sb_r[2][SB_ROUNDS];

static void *sb_thread(void *arg)
{
  uintptr_t me = (uintptr_t)arg;
  uint32_t i;
  for (i = 0; i < SB_ROUNDS; i++) {
    while (__atomic_load_n(&sb_start, __ATOMIC_SEQ_CST) < i)
      ;
    if (me == 0) {
      __atomic_store_n(&sb_x, i + 1, __ATOMIC_SEQ_CST);
      sb_r[0][i] = __atomic_load_n(&sb_y, __ATOMIC_SEQ_CST);
    } else {
      __atomic_store_n(&sb_y, i + 1, __ATOMIC_SEQ_CST);
      sb_r[1][i] = __atomic_load_n(&sb_x, __ATOMIC_SEQ_CST);
    }
    __atomic_fetch_add(&sb_done, 1, __ATOMIC_SEQ_CST);
    if (me == 0) {
      while (__atomic_load_n(&sb_done, __ATOMIC_SEQ_CST) < 2 * (i + 1))
        ;
      if (sb_r[0][i] != i + 1 && sb_r[1][i] != i + 1)
        sb_forbidden++;
      __atomic_store_n(&sb_start, i + 1, __ATOMIC_SEQ_CST);
    }
  }
  return NULL;
}

int main(void)
{
  pthread_t t[NT], p, c, s;
  struct worker w[NT];
  pthread_mutexattr_t attr;
  void *r;
  uint64_t results = 0;
  uintptr_t i;

  /* Atomics */
  for (i = 0; i < NT; i++)
    pthread_create(&t[i], NULL, atomics, (void *)i);
  for (i = 0; i < NT; i++) {
    pthread_join(t[i], &r);
    results += (uintptr_t)r;
  }
  printf("atomics: c64 %llu c32 %u c16 %u c8 %u xchg %llu or %08x and %08x xor %08x results %llu\n",
         (unsigned long long)c64, c32cas, c16, c8cas, (unsigned long long)(xchg_sum + xchg_slot), bits_or, bits_and, bits_xor,
         (unsigned long long)results);

  /* Mutex */
  for (i = 0; i < NT; i++)
    pthread_create(&t[i], NULL, summer, (void *)i);
  for (i = 0; i < NT; i++)
    pthread_join(t[i], NULL);
  printf("mutex: sum %llu heap %u\n", (unsigned long long)sum, heap_ok);

  /* Producer and consumer */
  pthread_mutex_init(&q_lock, NULL);
  pthread_cond_init(&q_notempty, NULL);
  pthread_create(&c, NULL, consumer, NULL);
  pthread_create(&p, NULL, producer, NULL);
  pthread_join(p, NULL);
  pthread_join(c, &r);
  printf("queue: total %llu ordered %u left %u\n", (unsigned long long)((uintptr_t)r >> 1),
         (unsigned)((uintptr_t)r & 1), q_count);
  pthread_cond_destroy(&q_notempty);
  pthread_cond_destroy(&q_notfull);
  pthread_mutex_destroy(&q_lock);

  /* Semaphores */
  sem_init(&ping, 0, 0);
  sem_init(&pong, 0, 0);
  pthread_create(&s, NULL, ponger, NULL);
  for (i = 0; i < ROUNDS; i++) {
    if (turns != 2 * i)
      turn_errors++;
    turns++;
    sem_post(&ping);
    sem_wait(&pong);
  }
  pthread_join(s, NULL);
  {
    int v = -1;
    sem_getvalue(&pong, &v);
    printf("semaphore: turns %u errors %u value %d\n", turns, turn_errors, v);
  }
  sem_destroy(&ping);
  sem_destroy(&pong);

  /* once, recursive mutexes, keys, thread-local variables, errno, self */
  pthread_mutexattr_init(&attr);
  pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
  pthread_mutex_init(&rec_init, &attr);
  pthread_mutexattr_destroy(&attr);
  pthread_key_create(&key, key_destructor);
  tls_data = 77;
  errno = 0;
  for (i = 0; i < NT; i++) {
    w[i].id = (uint32_t)i;
    pthread_create(&w[i].self, NULL, worker, &w[i]);
  }
  results = 0;
  for (i = 0; i < NT; i++) {
    pthread_join(w[i].self, &r);
    printf("worker %u: %x\n", (unsigned)i, (unsigned)(uintptr_t)r);
  }
  printf("once %u recursive %u destructed %u main tls %u %llu errno %d\n", once_runs,
         rec_static_count + rec_init_count, destructed, tls_data, (unsigned long long)tls_bss, errno);
  pthread_key_delete(key);
  pthread_mutex_destroy(&rec_init);

  /* Spin-wait */
  pthread_create(&s, NULL, spinner, NULL);
  __atomic_thread_fence(__ATOMIC_SEQ_CST); /* DMB ISH */
  spin_go = 3;
  while (!spin_ack)
    ;
  __atomic_thread_fence(__ATOMIC_ACQUIRE);
  pthread_join(s, NULL);
  printf("spin: %u\n", spin_value);

  /* Store buffering */
  pthread_create(&t[0], NULL, sb_thread, (void *)0);
  pthread_create(&t[1], NULL, sb_thread, (void *)1);
  pthread_join(t[0], NULL);
  pthread_join(t[1], NULL);
  printf("store buffering: %u rounds\n", SB_ROUNDS);
#ifdef CTHREADS_SB_REPORT
  printf("store buffering: forbidden outcomes %u\n", sb_forbidden);
#endif
  return 0;
}
