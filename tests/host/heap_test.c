/* heap_test: the guest heap (ticket 044; docs/translator.md, "Memory allocation"). It calls malloc, calloc, realloc and free as
 * translated code would, with a fixed seed, and compares each result with a model: a list of the blocks the program has. In
 * between it walks the heap from its start to the top and checks every header, flag and list; the walk reads the guest's
 * bytes one by one, so a wrong byte order cannot agree with itself. Then the cases that need a certain heap: exact fits, the last
 * bytes, realloc in place, small blocks that wait, many holes, and what stops the program. The heap's lock is counted here
 * too: with one thread, a race cannot show, but a function that runs without the lock does. */
#define _POSIX_C_SOURCE 200809L
#define RT_THREADS 1

static int held, takes, unlocked; /* the lock: held now, times taken, and touches of the heap without it */
static unsigned long reads;       /* headers read */

#define C_HEAP_LOCK() (C_LOCK(c_heap_lock), (void)(unlocked += held), held++, takes++)
#define C_HEAP_UNLOCK() (held--, C_UNLOCK(c_heap_lock))
#define C_HEAP_LOCKED() ((void)(unlocked += held != 1))
#define C_HEAP_READ() ((void)reads++)
#include "../../translator/runtime/runtime.c"

#include <sys/wait.h>

#define MAIN_ADDR UINT64_C(0x10000)
#define MIB (UINT64_C(1) << 20)
#define ENOMEM_GUEST 12

static int failures;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    failures++;
}

/* ---- The calls */

static uint64_t call(guest_cpu *cpu, void (*fn)(guest_cpu *, uint64_t), uint64_t a, uint64_t b)
{
  cpu->x[0] = a;
  cpu->x[1] = b;
  fn(cpu, MAIN_ADDR);
  unlocked += held;
  return cpu->x[0];
}

static uint64_t take(guest_cpu *cpu, uint64_t n) { return call(cpu, rt_c_malloc, n, 0); }
static uint64_t again(guest_cpu *cpu, uint64_t p, uint64_t n) { return call(cpu, rt_c_realloc, p, n); }
static void give(guest_cpu *cpu, uint64_t p) { call(cpu, rt_c_free, p, 0); }

static uint32_t guest_errno(void) { return (uint32_t)g_ld32(C_ERRNO_ADDR, 0); }

/* The size a block of n bytes must have, from the design and not from the allocator: 8 bytes more, up to a multiple of 16,
 * at least 32. */
static uint64_t size_of(uint64_t n)
{
  const uint64_t size = (n + 23) / 16 * 16;
  return size < 32 ? 32 : size;
}

/* Joins the small blocks that wait. */
static void settle(void)
{
  C_HEAP_LOCK();
  c_join_waiting(0);
  C_HEAP_UNLOCK();
}

/* ---- The model */

#define SLOTS 600
#define SMALL_HEAP (2 * MIB)

typedef struct {
  uint64_t p, n;
  uint8_t fill;
} slot;

static slot slots[SLOTS];
static uint16_t slot_at[SMALL_HEAP / 16]; /* the slot + 1 of the block at each 16 bytes, for the walk */
static uint32_t seed;
static int only_small; /* blocks below 600 bytes, so that many wait beside one that grows */

static uint32_t rnd(uint32_t below)
{
  seed ^= seed << 13;
  seed ^= seed >> 17;
  seed ^= seed << 5;
  return seed % below;
}

static const uint8_t *bytes(uint64_t p) { return rt_mem + (size_t)(p - rt_mem_start); }

static int filled(uint64_t p, uint8_t with, uint64_t n)
{
  const uint8_t *b = bytes(p);
  for (uint64_t i = 0; i < n; i++)
    if (b[i] != with)
      return 0;
  return 1;
}

static uint64_t le(uint64_t p, int n)
{
  uint64_t v = 0;
  for (int i = 0; i < n; i++)
    v |= (uint64_t)bytes(p)[i] << 8 * i;
  return v;
}

typedef struct {
  int ok;
  unsigned live, waiting, unused;
  uint64_t largest; /* the largest free block, or the space above the top */
} walked;

static int wrong(const char *what, uint64_t p)
{
  printf("     %s at the heap's start + %llu\n", what, (unsigned long long)(p - c_heap_lo));
  return 0;
}

/* The heap from its start to the top. With the model, the live blocks must be the model's. */
static walked walk(int model)
{
  walked w = {1, 0, 0, 0, 0};
  uint64_t p = c_heap_lo;
  int before_free = 0;
  while (w.ok && p < c_heap_top) {
    const uint32_t word = (uint32_t)le(p - 8, 4);
    const uint64_t size = word & ~UINT32_C(15);
    const int is_free = !(word & 1), prev_used = (word & 2) != 0, waits = (word & 8) != 0;
    if ((uint32_t)le(p - 4, 4) != c_check(p, word) || size < 32 || size > c_heap_top - p) {
      w.ok = wrong("no header", p);
      break;
    }
    if (prev_used == before_free)
      w.ok = wrong("the flag of the block before", p);
    if (is_free) {
      w.unused++;
      if (before_free || p + size == c_heap_top)
        w.ok = wrong("a free block that was not joined", p);
      if (le(p + size - 16, 8) != size)
        w.ok = wrong("a free block without its size at its end", p);
      if (size > w.largest)
        w.largest = size;
    } else if (waits) {
      w.waiting++;
      if (size > 512)
        w.ok = wrong("a large block that waits", p);
    } else {
      w.live++;
      if (model) {
        const slot *s = &slots[slot_at[(p - c_heap_lo) / 16] ? slot_at[(p - c_heap_lo) / 16] - 1 : 0];
        if (s->p != p)
          w.ok = wrong("a block the program does not have", p);
        else if (size != size_of(s->n) && size != size_of(s->n) + 16)
          w.ok = wrong("a block of the wrong size", p);
        else if (!filled(p, s->fill, s->n))
          w.ok = wrong("a changed block", p);
      }
    }
    before_free = is_free;
    p += size;
  }
  if (w.ok && p != c_heap_top)
    w.ok = wrong("a block over the top", p);
  if (c_heap_end - (c_heap_top - 8) > w.largest && c_heap_top - 8 < c_heap_end)
    w.largest = (c_heap_end - (c_heap_top - 8)) / 16 * 16;

  /* The lists hold those free and waiting blocks and no others. */
  unsigned unused = 0, waiting = 0;
  for (unsigned k = 0; k < C_LISTS; k++) {
    uint64_t before = 0;
    if ((c_free_list[k] != 0) != (c_free_map[k / 64] >> k % 64 & 1))
      w.ok = wrong("the map of the lists", c_heap_lo + k);
    for (p = c_free_list[k]; w.ok && p && unused <= w.unused; before = p, p = le(p, 8), unused++)
      if (p < c_heap_lo || p >= c_heap_top || (le(p - 8, 4) & 1) || c_list_of(le(p - 8, 4) & ~UINT64_C(15)) != k || le(p + 8, 8) != before)
        w.ok = wrong("a list of free blocks", p);
  }
  for (unsigned k = 0; k <= 512 / 16; k++)
    for (p = c_wait_list[k]; w.ok && p && waiting <= w.waiting; p = le(p, 8), waiting++)
      if (p < c_heap_lo || p >= c_heap_top || (le(p - 8, 4) & 9) != 9 || (le(p - 8, 4) & ~UINT64_C(15)) != k * 16)
        w.ok = wrong("a list of waiting blocks", p);
  if (w.ok && (unused != w.unused || waiting != w.waiting))
    w.ok = wrong("a block on no list, or on two", c_heap_lo);
  return w;
}

static void set_slot(int i, uint64_t p, uint64_t n)
{
  slots[i] = (slot){p, n, (uint8_t)(1 + rnd(255))};
  memset(rt_ptr(p, n ? n : 1), slots[i].fill, (size_t)n);
  slot_at[(p - c_heap_lo) / 16] = (uint16_t)(i + 1);
}

static void drop_slot(int i) { slot_at[(slots[i].p - c_heap_lo) / 16] = 0; slots[i].p = 0; }

static int placed(uint64_t p, uint64_t n) { return p % 16 == 0 && p >= c_heap_lo && p + n <= c_heap_end && !slot_at[(p - c_heap_lo) / 16]; }

/* The size the block at p could have where it is: with the free block after it, or up to the heap's end. */
static uint64_t room_at(uint64_t p)
{
  const uint64_t size = le(p - 8, 4) & ~UINT64_C(15), next = p + size;
  if (next == c_heap_top)
    return (c_heap_end - (p - 8)) / 16 * 16;
  return le(next - 8, 4) & 1 ? size : size + (le(next - 8, 4) & ~UINT64_C(15));
}

/* One random call; returns 0 when its result is wrong. */
static int step(guest_cpu *cpu, unsigned *refused, unsigned *moved)
{
  const int i = (int)rnd(SLOTS);
  const uint32_t kind = rnd(100);
  const uint64_t n = only_small ? rnd(600) : kind < 60 ? rnd(300) : kind < 92 ? rnd(6000) : rnd(200000);
  slot *s = &slots[i];
  uint64_t p;
  int zeroed = 0;
  g_st32(C_ERRNO_ADDR, 0, 0);
  if (s->p && !filled(s->p, s->fill, s->n))
    return wrong("a changed block, before a call", s->p);
  if (s->p && rnd(3)) {
    p = s->p;
    drop_slot(i);
    give(cpu, p);
    return 1;
  }
  if (s->p) { /* realloc; 0 bytes is free */
    const uint64_t old = s->p;
    p = again(cpu, old, n ? n : 1);
    if (p) {
      const uint64_t kept = n < s->n ? n : s->n;
      drop_slot(i);
      *moved += p != old;
      if (!placed(p, n) || !filled(p, s->fill, kept))
        return wrong("realloc", p);
      set_slot(i, p, n ? n : 1);
      return 1;
    }
    if (!filled(old, s->fill, s->n))
      return wrong("a refused realloc changed the block", old);
  } else {
    zeroed = rnd(4) == 0;
    p = zeroed ? call(cpu, rt_c_calloc, n / 8, 8) : take(cpu, n);
    if (p) {
      if (!placed(p, n) || (zeroed && !filled(p, 0, n / 8 * 8)))
        return wrong(zeroed ? "calloc" : "malloc", p);
      set_slot(i, p, zeroed ? n / 8 * 8 : n);
      return 1;
    }
  }
  /* Refused: right only if no free block, nor the space above the top, holds it. */
  const walked w = walk(1);
  ++*refused;
  if (guest_errno() != ENOMEM_GUEST)
    return wrong("refused without ENOMEM", c_heap_lo);
  if (w.ok && (w.waiting || w.largest >= size_of(zeroed ? n / 8 * 8 : n ? n : s->p ? 1 : 0)))
    return wrong("refused with room", c_heap_lo);
  if (w.ok && s->p && room_at(s->p) >= size_of(n ? n : 1))
    return wrong("a realloc refused with room behind the block", s->p);
  return w.ok;
}

#define CALLS 20000

static void model(guest_cpu *cpu, uint64_t heap, int order, const char *what)
{
  const uint64_t end = c_heap_end;
  unsigned refused = 0, moved = 0;
  int ok = 1, i;
  c_heap_end = c_heap_lo + heap - 64;
  seed = 0x9e3779b9u + (uint32_t)order;
  memset(slots, 0, sizeof slots);
  memset(slot_at, 0, sizeof slot_at);
  for (i = 1; ok && i <= CALLS; i++) {
    ok = step(cpu, &refused, &moved);
    if (ok && i % 1000 == 0) {
      const walked w = walk(1);
      unsigned have = 0;
      for (int k = 0; k < SLOTS; k++)
        have += slots[k].p != 0;
      ok = w.ok && (w.live == have || wrong("a lost block", c_heap_lo));
    }
    if (!ok)
      printf("     after call %d\n", i);
  }
  printf("     %d calls, %s, %s\n", CALLS, refused > 100 ? "many refused" : "FEW REFUSED", moved > 100 ? "many moved" : "FEW MOVED");
  expect(ok, "random calls agree with the model");

  /* Everything freed: by address up, down, or in the slots' random order. */
  for (i = 0; ok && order < 2 && i < (int)(SMALL_HEAP / 16); i++) {
    const int g = order ? (int)(SMALL_HEAP / 16) - 1 - i : i;
    if (slot_at[g]) {
      const uint64_t p = c_heap_lo + (uint64_t)g * 16;
      drop_slot(slot_at[g] - 1);
      give(cpu, p);
    }
  }
  for (i = 0; ok && order == 2 && i < SLOTS; i++)
    if (slots[i].p)
      give(cpu, slots[i].p);
  settle();
  expect(ok && c_heap_top == c_heap_lo && walk(0).ok, what);
  c_heap_end = end;
}

/* ---- Certain heaps. Each starts and ends with an empty one. */

static int empty(void)
{
  settle();
  return c_heap_top == c_heap_lo && walk(0).ok;
}

static void sizes(guest_cpu *cpu)
{
  const uint64_t largest = (RT_HEAP_SIZE - 64) / 16 * 16 - 8; /* 64 bytes are reserved; 8 are the header's, in those */
  const uint64_t fit = (RT_HEAP_SIZE - 64) / size_of(1280 * 720 * 4);
  uint64_t p, first = 0, n = 0;
  p = take(cpu, largest);
  expect(p == c_heap_lo && p + largest <= c_heap_end, "one block as large as the heap");
  if (p)
    memset(rt_ptr(p, largest), 0xff, (size_t)largest);
  g_st32(C_ERRNO_ADDR, 0, 0);
  expect(!take(cpu, 0) && guest_errno() == ENOMEM_GUEST, "then not even malloc(0) fits: NULL and ENOMEM");
  if (p)
    give(cpu, p);
  int ok = 1;
  const uint64_t large[] = {largest + 1, largest + 16, RT_HEAP_SIZE, UINT64_C(1) << 32, UINT64_MAX - 23, UINT64_MAX - 7, UINT64_MAX};
  for (size_t i = 0; i < sizeof large / sizeof large[0]; i++) {
    g_st32(C_ERRNO_ADDR, 0, 0);
    ok = ok && !take(cpu, large[i]) && guest_errno() == ENOMEM_GUEST;
  }
  expect(ok, "larger ones do not, up to the largest number");
  static uint64_t p27[512];
  while (n < 512 && (p = take(cpu, 1280 * 720 * 4)))
    p27[n++] = p;
  first = p27[0];
  for (uint64_t i = 0; i < n; i++)
    give(cpu, p27[i]);
  expect(n == fit && fit >= 2, "pictures of 1280x720: as many as the sizes say");
  p = take(cpu, RT_HEAP_SIZE - 6 * MIB);
  expect(p && p == first, "all freed, one block of 6 MiB less than the heap");
  if (p)
    give(cpu, p);
  expect(empty(), "and all of it comes back");
}

static void exact_fits(guest_cpu *cpu)
{
  const uint64_t a = take(cpu, 1000), b = take(cpu, 1000), end = c_heap_end;
  uint64_t p, q;
  give(cpu, a);
  p = take(cpu, 1000);
  give(cpu, p);
  q = take(cpu, 984);
  expect(p == a && q == a && walk(0).unused == 0, "a free block serves its own size, and 16 bytes less");
  give(cpu, q);
  p = take(cpu, 968);
  expect(p == a && walk(0).unused == 1, "32 bytes less: the rest is a free block");
  give(cpu, p);
  p = take(cpu, 1016);
  expect(p > b, "16 bytes more do not fit there");
  give(cpu, p);
  /* The last bytes of the heap. */
  c_heap_end = c_heap_top + 4096 + 8;
  p = take(cpu, 4096 + 9);
  q = take(cpu, 4096 + 8);
  expect(q > b && q + 4096 + 8 <= c_heap_end && p == 0, "the space above the top to its last byte, and not one more");
  give(cpu, q);
  give(cpu, b);
  c_heap_end = end;
  expect(empty(), "all of it comes back");
}

static void resizes(guest_cpu *cpu)
{
  const uint64_t end = c_heap_end;
  uint64_t a = take(cpu, 4993), b = take(cpu, 5000), c = take(cpu, 5000), p, q;
  memset(rt_ptr(a, 4993), 1, 4993);
  p = again(cpu, a, 1000);
  q = take(cpu, 3900);
  expect(p == a && filled(a, 1, 1000) && q > a && q < b, "realloc to less: in place, and the rest serves another block");
  give(cpu, q);
  p = again(cpu, a, 4993);
  expect(p == a && filled(a, 1, 1000), "to more, with a free block next: in place");
  p = again(cpu, a, 5000);
  expect(p == a, "7 bytes more, which the block holds");
  give(cpu, b);
  p = again(cpu, a, 6000);
  expect(p == a && walk(0).ok && walk(0).unused == 1, "into a part of the next free block: its rest stays free");
  p = again(cpu, a, 20000);
  expect(p > c && filled(p, 1, 1000), "more than that: it moves, with its bytes");
  q = again(cpu, p, 40000);
  expect(q == p, "the last block: in place");
  c_heap_end = c_heap_top;
  g_st32(C_ERRNO_ADDR, 0, 0);
  memset(rt_ptr(p, 40000), 7, 40000);
  q = again(cpu, p, 50000);
  expect(!q && guest_errno() == ENOMEM_GUEST && filled(p, 7, 40000) && walk(0).ok, "no room: NULL, ENOMEM, and the block as it was");
  q = again(cpu, p, UINT64_MAX);
  expect(!q && filled(p, 7, 40000), "the largest number: the same");
  c_heap_end = p + 50000; /* a block takes 16 bytes more or less: to the last byte, and 8 bytes before it */
  int ok = !again(cpu, p, 49993) && again(cpu, p, 49992) == p;
  c_heap_end = p + 50008;
  ok = ok && !again(cpu, p, 50009) && again(cpu, p, 50008) == p;
  expect(ok && filled(p, 7, 40000), "the last block grows to the heap's end, and not one byte more");
  c_heap_end = end;
  give(cpu, p);
  give(cpu, c);
  p = again(cpu, 0, 1000);
  expect(p == c_heap_lo && (le(p - 8, 4) & ~UINT64_C(15)) == size_of(1000), "realloc of NULL is malloc of the size");
  expect(!again(cpu, p, 0) && empty(), "to 0 bytes frees, and gives NULL");

  /* One small freed block waits behind the block that grows. */
  a = take(cpu, 5000);
  give(cpu, take(cpu, 24));
  c_heap_end = c_heap_top;
  memset(rt_ptr(a, 5000), 5, 5000);
  p = again(cpu, a, 5020);
  expect(p == a && filled(a, 5, 5000) && walk(0).ok, "a full heap, and the only room is a waiting block behind: in place");
  c_heap_end = end;
  p = again(cpu, a, 100000);
  give(cpu, take(cpu, 24));
  q = again(cpu, p, 200000);
  expect(p == a && q == a && filled(a, 5, 5000) && c_heap_top == a + size_of(200000), "a large one does not move because of a waiting block behind");
  b = take(cpu, 100);
  c = take(cpu, 100000);
  give(cpu, b);
  p = again(cpu, c, 150000);
  expect(p == c && walk(0).ok && walk(0).unused == 1, "nor does a waiting block before it do harm");
  give(cpu, c);
  give(cpu, a);
  a = take(cpu, RT_HEAP_SIZE / 12 * 5);
  give(cpu, take(cpu, 24));
  p = again(cpu, a, RT_HEAP_SIZE / 6 * 5);
  expect(p && p == a, "5/12 of the heap to 10/12, with a waiting block behind");
  if (p)
    give(cpu, p);
  expect(empty(), "all of it comes back");

  /* Only the old block's bytes are copied: this one is so near the arena's end that more would be outside. */
  a = take(cpu, 4 * MIB);
  b = take(cpu, c_heap_end - (c_heap_top - 8) - 2 * 4096);
  c = take(cpu, 4000);
  memset(rt_ptr(c, 4000), 3, 4000);
  give(cpu, a);
  p = again(cpu, c, 3 * MIB);
  expect(p == a && filled(p, 3, 4000), "a block at the heap's end moves to its start");
  give(cpu, p);
  give(cpu, b);
  expect(empty(), "all of it comes back");
}

static void waiting(guest_cpu *cpu)
{
  static uint64_t small[20000];
  const uint64_t end = c_heap_end;
  uint64_t p, q, guard;
  int i;
  p = take(cpu, 504);
  guard = take(cpu, 1);
  give(cpu, p);
  expect(walk(0).waiting == 1 && take(cpu, 496) == p, "a freed block of 512 bytes, header included, waits for its size");
  give(cpu, p);
  q = take(cpu, 480);
  expect(q != p, "and serves no other");
  give(cpu, q);
  give(cpu, guard);
  expect(empty(), "all of it comes back");

  p = take(cpu, 520);
  guard = take(cpu, 1);
  give(cpu, p);
  expect(walk(0).waiting == 0 && walk(0).unused == 1, "a larger one does not wait");
  give(cpu, guard);
  settle();

  for (i = 0; i < 500; i++)
    small[i] = take(cpu, 200);
  guard = take(cpu, 1000);
  for (i = 0; i < 500; i++)
    give(cpu, small[i]);
  expect(walk(0).waiting == 500 && take(cpu, 65536) == small[0], "a request of 64 KiB joins the blocks that wait first");
  give(cpu, small[0]);
  for (i = 0; i < 500; i++)
    small[i] = take(cpu, 200);
  for (i = 0; i < 500; i++)
    give(cpu, small[i]);
  c_heap_end = c_heap_top;
  p = take(cpu, 50000);
  expect(p && p < guard, "and so does a smaller one that would be refused");
  give(cpu, p);
  c_heap_end = end;
  give(cpu, guard);
  expect(empty(), "all of it comes back");

  /* However many small blocks are freed, one call joins at most 512, and reads at most 11 headers for each. They are freed in a
   * scattered order: every 7,919th, a prime, so each once. */
  unsigned long most = 0;
  unsigned long long all = 0;
  unsigned long at_once;
  int ok = 1;
  for (i = 0; i < 20000; i++)
    small[i] = take(cpu, 40);
  guard = take(cpu, 1000);
  for (i = 0; i < 20000; i++) {
    reads = 0;
    give(cpu, small[(uint64_t)i * 7919 % 20000]);
    most = reads > most ? reads : most;
    all += reads;
    if (i % 1000 == 999)
      ok = ok && walk(0).ok && walk(0).waiting < 512;
  }
  reads = 0;
  p = take(cpu, 65536);
  at_once = reads;
  expect(ok && p == small[0], "20,000 small blocks freed: fewer than 512 wait at any time");
  expect(most <= 11 * 512 + 32 && at_once <= 11 * 512 + 32 && all <= 11 * 20000, "and no call reads more headers than 512 of them need");
  give(cpu, p);
  /* The count goes down when a waiting block is used again: 300 at a time never join. Every third is the runtime's, which
   * count too: so 600 at the end are joined once, at the 512th. */
  for (i = 0; i < 300; i++)
    small[i] = take(cpu, 40);
  settle();
  for (int round = 0; round < 5; round++) {
    for (i = 0; i < 300; i++) {
      if (i % 3 == 0) {
        c_own(small[i], 0);
        c_release_owned(small[i], 0);
      } else {
        give(cpu, small[i]);
      }
    }
    ok = ok && walk(0).waiting == 300;
    for (i = 0; i < 300; i++)
      small[i] = take(cpu, 40);
  }
  expect(ok && walk(0).waiting == 0, "300 blocks freed and taken again, five times: they wait each time");
  for (; i < 600; i++)
    small[i] = take(cpu, 40);
  for (i = 0; i < 600; i++)
    give(cpu, small[i]);
  expect(walk(0).waiting == 600 - 512, "then 600 freed: 512 are joined, and the rest waits");
  give(cpu, guard);
  expect(empty(), "all of it comes back");
}

/* Many free blocks of 1,030 bytes, on the list where 1,100 bytes belong too, and none of them large enough. */
static void holes(guest_cpu *cpu)
{
  static uint64_t hole[5000], guard[5000], more[1000];
  const uint64_t end = c_heap_end;
  unsigned long most = 0;
  uint64_t deep, p;
  int i, ok = 1;
  deep = take(cpu, 1100);
  p = take(cpu, 1);
  for (i = 0; i < 5000; i++) {
    hole[i] = take(cpu, 1030);
    guard[i] = take(cpu, 1);
  }
  give(cpu, deep); /* the first freed is the last on its list */
  for (i = 0; i < 5000; i++)
    give(cpu, hole[i]);
  expect(walk(0).unused == 5001 && c_list_of(size_of(1030)) == c_list_of(size_of(1100)), "5,000 holes that are too small, on one list");
  for (i = 0; i < 1000; i++) {
    reads = 0;
    more[i] = take(cpu, 1100);
    ok = ok && more[i];
    most = reads > most ? reads : most;
  }
  expect(ok && most <= 32, "with room above the top, malloc reads at most 32 headers");
  c_heap_end = c_heap_top;
  reads = 0;
  expect(take(cpu, 1100) == deep && reads > 5000, "without, it finds the one that fits behind them");
  expect(!take(cpu, 1100), "and then none");
  c_heap_end = end;
  give(cpu, deep);
  give(cpu, p);
  for (i = 0; i < 5000; i++)
    give(cpu, guard[i]);
  for (i = 0; i < 1000; i++)
    give(cpu, more[i]);
  expect(empty(), "all of it comes back");
}

static void lock(guest_cpu *cpu)
{
  uint64_t p, q;
  int ok;
  takes = 0;
  p = take(cpu, 100);
  ok = takes == 1;
  give(cpu, p);
  ok = ok && takes == 2;
  p = take(cpu, 1000);
  q = take(cpu, 100);
  takes = 0;
  give(cpu, p);
  expect(ok && takes == 1, "malloc and free take the lock once each");
  give(cpu, q);
  expect(empty() && !held && !unlocked, "nothing read or wrote the heap without the lock, and every call left it open");
}

/* ---- What stops the program. Each case runs in a child, with three blocks and what it does to them. */

static uint64_t one, two, three;

static void small_twice(guest_cpu *cpu) { give(cpu, one); give(cpu, one); }
static void small_twice_joined(guest_cpu *cpu) { give(cpu, one); settle(); give(cpu, one); }
static void twice_joined_before(guest_cpu *cpu) { give(cpu, two); give(cpu, three); give(cpu, three); }
static void twice_joined_after(guest_cpu *cpu) { give(cpu, three); give(cpu, two); give(cpu, three); }
static void twice_reused(guest_cpu *cpu) { give(cpu, two); give(cpu, three); take(cpu, 2500); give(cpu, three); }
static void twice_above_the_top(guest_cpu *cpu)
{
  const uint64_t a = take(cpu, 1000), b = take(cpu, 1000);
  give(cpu, b);
  give(cpu, a);
  take(cpu, 5000);
  give(cpu, b);
}
static void inside(guest_cpu *cpu) { give(cpu, two + 16); }
static void unaligned(guest_cpu *cpu) { give(cpu, two + 8); }
static void below(guest_cpu *cpu) { give(cpu, c_heap_lo - 16); }
static void at_top(guest_cpu *cpu) { give(cpu, c_heap_top); }
static void nowhere(guest_cpu *cpu) { give(cpu, UINT64_C(0x7fffffffffff0)); }
static void owned(guest_cpu *cpu) { c_own(two, 0); give(cpu, two); }
static void owned_resized(guest_cpu *cpu) { c_own(two, 0); again(cpu, two, 100); }
static void freed_resized(guest_cpu *cpu) { give(cpu, two); again(cpu, two, 100); }
static void freed_resized_to_0(guest_cpu *cpu) { give(cpu, one); again(cpu, one, 0); }
static void past_the_end(guest_cpu *cpu) { g_st8(one + 24, 0, 0); give(cpu, two); }
static void past_the_end_first(guest_cpu *cpu) { g_st8(two + 1000, 0x55, 0); give(cpu, two); }
static void past_the_end_resized(guest_cpu *cpu) { g_st8(two + 1000, 0x55, 0); again(cpu, two, 3000); }
static void check_word(guest_cpu *cpu) { g_st8(two - 1, g_ld8(two - 1, 0) ^ 1, 0); give(cpu, two); }
static void link_next(guest_cpu *cpu)
{
  const uint64_t a = take(cpu, 1000), b = take(cpu, 1000);
  take(cpu, 1);
  give(cpu, two); /* list: a, two */
  give(cpu, a);
  (void)b;
  g_st64(a, three, 0);
  take(cpu, 1000);
}
static void link_outside(guest_cpu *cpu) { give(cpu, two); g_st64(two, UINT64_C(0x123456789abcdef0), 0); take(cpu, 1000); }
static void link_before(guest_cpu *cpu) { give(cpu, two); g_st64(two + 8, three, 0); take(cpu, 1000); }
static void link_before_joined(guest_cpu *cpu) { give(cpu, two); g_st64(two + 8, one, 0); give(cpu, three); }
static void end_size(guest_cpu *cpu) { give(cpu, two); g_st64(three - 16, 16, 0); give(cpu, three); }
static void end_size_wild(guest_cpu *cpu) { give(cpu, two); g_st64(three - 16, UINT64_C(1) << 40, 0); give(cpu, three); }
static void link_waiting(guest_cpu *cpu) { give(cpu, one); g_st64(one, two, 0); take(cpu, 24); take(cpu, 24); }
static void link_waiting_itself(guest_cpu *cpu) { give(cpu, one); g_st64(one, one, 0); settle(); }
static void head_waiting(guest_cpu *cpu) { give(cpu, one); g_st8(one - 8, 0, 0); take(cpu, 24); }

/* A header that was right at another address. */
static void head_copied(guest_cpu *cpu) { g_st64(two + 504, g_ld64(one - 8, 0), 0); give(cpu, two + 512); }

static int stops(guest_cpu *cpu, void (*fn)(guest_cpu *), const char *text)
{
  int fds[2], status = 0;
  char said[512];
  size_t n = 0;
  ssize_t k;
  fflush(stdout);
  if (pipe(fds))
    return 0;
  const pid_t pid = fork();
  if (pid == 0) {
    dup2(fds[1], 2);
    fn(cpu);
    _exit(0);
  }
  close(fds[1]);
  while (n < sizeof said - 1 && (k = read(fds[0], said + n, sizeof said - 1 - n)) > 0)
    n += (size_t)k;
  said[n] = 0;
  close(fds[0]);
  if (pid < 0 || waitpid(pid, &status, 0) != pid)
    return 0;
  if (WIFEXITED(status) && WEXITSTATUS(status) == 3 && !strncmp(said, text, strlen(text)))
    return 1;
  printf("     status 0x%x, stderr: %s\n", (unsigned)status, said);
  return 0;
}

static void stop_cases(guest_cpu *cpu)
{
  static const struct {
    void (*fn)(guest_cpu *);
    const char *text, *what;
  } cases[] = {
      {small_twice, "recomp: bad free of 0x", "a small block freed twice"},
      {small_twice_joined, "recomp: bad free of 0x", "a small block freed twice, joined in between"},
      {twice_joined_before, "recomp: bad free of 0x", "a block freed twice, joined to the one before"},
      {twice_joined_after, "recomp: bad free of 0x", "a block freed twice, the one before joined to it"},
      {twice_reused, "recomp: bad free of 0x", "a block freed twice, inside another by then"},
      {twice_above_the_top, "recomp: bad free of 0x", "the last block freed twice, inside another by then"},
      {inside, "recomp: bad free of 0x", "a free inside a block"},
      {unaligned, "recomp: bad free of 0x", "a free that is not aligned"},
      {below, "recomp: bad free of 0x", "a free below the heap"},
      {at_top, "recomp: bad free of 0x", "a free at the top"},
      {nowhere, "recomp: bad free of 0x", "a free outside guest memory"},
      {owned, "recomp: bad free of 0x", "a free of the runtime's block"},
      {owned_resized, "recomp: bad realloc of 0x", "a realloc of the runtime's block"},
      {freed_resized, "recomp: bad realloc of 0x", "a realloc of a freed block"},
      {freed_resized_to_0, "recomp: bad realloc of 0x", "a realloc to 0 of a freed block"},
      {past_the_end, "recomp: bad free of 0x", "a write past the block before, then a free"},
      {check_word, "recomp: bad free of 0x", "a header's second word changed"},
      {head_copied, "recomp: bad free of 0x", "a free inside a block, where a copy of a header lies"},
      {past_the_end_first, "recomp: heap damaged", "a write past a block, then its free"},
      {past_the_end_resized, "recomp: heap damaged", "a write past a block, then its realloc"},
      {link_next, "recomp: heap damaged", "a freed block's link changed to a live block"},
      {link_outside, "recomp: heap damaged", "a freed block's link changed to nowhere"},
      {link_before, "recomp: heap damaged", "a freed block's link back changed"},
      {link_before_joined, "recomp: heap damaged", "the same, then the block after it freed"},
      {end_size, "recomp: heap damaged", "a freed block's size at its end changed"},
      {end_size_wild, "recomp: heap damaged", "a freed block's size at its end far too large"},
      {link_waiting, "recomp: heap damaged", "a waiting block's link changed to a live block"},
      {link_waiting_itself, "recomp: heap damaged", "a waiting block's link changed to itself"},
      {head_waiting, "recomp: heap damaged", "a waiting block's header changed"}};
  one = take(cpu, 24);
  two = take(cpu, 1000);
  three = take(cpu, 1000);
  const uint64_t four = take(cpu, 1000);
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    const int ok = stops(cpu, cases[i].fn, cases[i].text);
    printf("%s %s: stops\n", ok ? "ok  " : "FAIL", cases[i].what);
    failures += !ok;
  }
  c_own(two, 0);
  c_release_owned(two, 0);
  give(cpu, 0);
  give(cpu, one);
  give(cpu, three);
  give(cpu, four);
  expect(empty(), "the runtime frees its own, and free(NULL) does nothing");
}

static void guest_main(guest_cpu *cpu)
{
  expect(empty(), "a new heap is empty");
  sizes(cpu);
  exact_fits(cpu);
  resizes(cpu);
  waiting(cpu);
  holes(cpu);
  model(cpu, SMALL_HEAP, 0, "freed from the first to the last: one empty heap");
  model(cpu, SMALL_HEAP, 1, "freed from the last to the first: the same");
  model(cpu, SMALL_HEAP, 2, "freed in any order: the same");
  only_small = 1;
  model(cpu, 65536, 2, "a full heap of 64 KiB and only small blocks: the same");
  stop_cases(cpu);
  lock(cpu);
  cpu->x[0] = (uint64_t)failures;
  cpu->pc = RT_RET_MAIN;
}

static const unsigned char segment_bytes[0x1000];
static const rt_segment segments[] = {{MAIN_ADDR, sizeof segment_bytes, sizeof segment_bytes, segment_bytes, 5}};
static const rt_chunk chunks[] = {{MAIN_ADDR, MAIN_ADDR + 4, guest_main}};
static const rt_program program = {segments, 1, NULL, 0, segment_bytes, chunks, 1, MAIN_ADDR, 0, 0};

int main(void)
{
  static guest_cpu cpu;
  rt_start(&cpu, &program); /* exits with the number of failed checks */
}
