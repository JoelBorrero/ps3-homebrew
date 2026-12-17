/* cheap: malloc, calloc, realloc and free in a deterministic pattern (ticket 023). Written for this project. It prints
 * checksums and counts, never an address: the translator's heap addresses differ from glibc's. */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct node {
  struct node *next;
  uint32_t value;
};

struct entry {
  struct entry *next;
  uint32_t key, count;
};

static volatile size_t big = (size_t)PTRDIFF_MAX + 1;
static volatile size_t zero = 0;
static volatile uint32_t seed = 12345;
static void *volatile sink;

static uint32_t next_rand(uint32_t *s)
{
  *s = *s * 1103515245u + 12345u;
  return (*s >> 8) & 0xffffffu;
}

/* A linked list of n nodes, summed, reversed, summed again, freed. */
static void list_test(unsigned n)
{
  struct node *head = NULL, *p, *q, *rev = NULL;
  uint32_t s = seed, sum = 0, weighted = 0, i = 0;
  unsigned k;
  for (k = 0; k < n; k++) {
    p = malloc(sizeof *p);
    if (!p) {
      puts("list: malloc failed");
      return;
    }
    p->value = next_rand(&s);
    p->next = head;
    head = p;
  }
  for (p = head; p; p = p->next)
    sum += p->value;
  for (p = head; p; p = q) {
    q = p->next;
    p->next = rev;
    rev = p;
  }
  for (p = rev; p; p = p->next)
    weighted += p->value * ++i;
  printf("list: %u nodes, sum %u, weighted %u\n", n, (unsigned)sum, (unsigned)weighted);
  for (p = rev; p; p = q) {
    q = p->next;
    free(p);
  }
}

/* An array grown by realloc, one element at a time, doubling its capacity. */
static void array_test(unsigned n)
{
  uint32_t *a = NULL, s = seed + 1, check = 0;
  size_t cap = 0, len = 0, grows = 0, i;
  while (len < n) {
    if (len == cap) {
      size_t ncap = cap ? cap * 2 : 1;
      uint32_t *b = realloc(a, ncap * sizeof *a);
      if (!b) {
        puts("array: realloc failed");
        free(a);
        return;
      }
      a = b;
      cap = ncap;
      grows++;
    }
    a[len++] = next_rand(&s);
  }
  for (i = 0; i < len; i++)
    check = check * 31u + a[i];
  printf("array: %u elements, capacity %u after %u grows, check %u\n", (unsigned)len, (unsigned)cap, (unsigned)grows,
         (unsigned)check);
  a = realloc(a, 10 * sizeof *a); /* shrink: the first elements stay */
  check = 0;
  for (i = 0; i < 10; i++)
    check = check * 31u + a[i];
  printf("array: shrunk to 10, check %u\n", (unsigned)check);
  free(a);
}

/* A hash table with calloc'd buckets and chained entries: counts of n keys drawn from a smaller range. */
static void hash_test(unsigned nbuckets, unsigned n)
{
  struct entry **t = calloc(nbuckets, sizeof *t), *e, *f;
  uint32_t s = seed + 2, distinct = 0, longest = 0, total = 0, mix = 0;
  unsigned k, b;
  if (!t) {
    puts("hash: calloc failed");
    return;
  }
  for (k = 0; k < n; k++) {
    uint32_t key = next_rand(&s) % 1000u;
    for (e = t[key % nbuckets]; e && e->key != key; e = e->next)
      ;
    if (!e) {
      e = malloc(sizeof *e);
      if (!e) {
        puts("hash: malloc failed");
        return;
      }
      e->key = key;
      e->count = 0;
      e->next = t[key % nbuckets];
      t[key % nbuckets] = e;
      distinct++;
    }
    e->count++;
  }
  for (b = 0; b < nbuckets; b++) {
    uint32_t len = 0;
    for (e = t[b]; e; e = f) {
      f = e->next;
      len++;
      total += e->count;
      mix = mix * 33u + e->key * 7u + e->count;
      free(e);
    }
    if (len > longest)
      longest = len;
  }
  free(t);
  printf("hash: %u keys, %u distinct, %u counted, longest chain %u, mix %u\n", n, (unsigned)distinct,
         (unsigned)total, (unsigned)longest, (unsigned)mix);
}

/* Blocks of many sizes allocated, filled, partly freed and allocated again. */
static void churn_test(void)
{
  unsigned char *blocks[64];
  uint32_t s = seed + 3, check = 0;
  unsigned i, j, r;
  for (r = 0; r < 4; r++) {
    for (i = 0; i < 64; i++) {
      size_t n = (next_rand(&s) % 3000u) + 2;
      if (r && (i + r) % 3)
        continue; /* kept from the last round */
      if (r)
        free(blocks[i]);
      blocks[i] = malloc(n);
      if (!blocks[i]) {
        puts("churn: malloc failed");
        return;
      }
      memset(blocks[i], (int)(i + r), n);
      blocks[i][0] = (unsigned char)n;
    }
    for (i = 0; i < 64; i++)
      check = check * 7u + blocks[i][0] + blocks[i][1 % ((size_t)blocks[i][0] + 1)];
    for (i = 0; i < 64; i++)
      if ((i + r + 1) % 3 == 0) {
        free(blocks[i]);
        blocks[i] = malloc(16);
        if (!blocks[i]) {
          puts("churn: malloc failed");
          return;
        }
        for (j = 0; j < 16; j++)
          blocks[i][j] = (unsigned char)(j * 3 + r);
      }
  }
  for (i = 0; i < 64; i++) {
    check = check * 5u + blocks[i][0];
    free(blocks[i]);
  }
  printf("churn: check %u\n", (unsigned)check);
}

int main(void)
{
  unsigned char *p, *q;
  unsigned i, nonzero = 0;

  list_test(1000);
  list_test(1);
  array_test(5000);
  hash_test(97, 3000);
  churn_test();

  /* calloc gives zeroed memory, even for a block freed earlier */
  p = malloc(256);
  memset(p, 0xa5 + (int)zero, 256);
  free(p);
  q = calloc(64, 4);
  for (i = 0; i < 256; i++)
    nonzero += q[i] != 0;
  printf("calloc: %u nonzero bytes of 256\n", nonzero);
  free(q);

  /* malloc(0) gives a unique pointer; free(NULL) does nothing; realloc(NULL, n) is malloc(n) */
  p = malloc(zero);
  q = malloc(zero);
  printf("malloc(0): %s, %s\n", p ? "not NULL" : "NULL", p != q ? "unique" : "same");
  free(p);
  free(q);
  free(NULL);
  sink = NULL;
  free(sink);
  p = realloc(NULL, 40 + zero);
  memset(p, 'r', 40 + zero); /* a non-constant size: a call, not inline vector stores */
  p[39] = 0;
  printf("realloc(NULL, 40): %u bytes '%c'\n", (unsigned)strlen((char *)p), p[0]);

  /* realloc(p, 0) frees p and returns NULL, as glibc 2.39 does */
  errno = 0;
  q = realloc(p, zero);
  printf("realloc(p, 0): %s, errno %d\n", q ? "not NULL" : "NULL", errno);

  /* requests no heap can meet: NULL and ENOMEM */
  errno = 0;
  sink = malloc(big);
  printf("malloc(PTRDIFF_MAX + 1): %s, errno %d\n", sink ? "not NULL" : "NULL", errno);
  errno = 0;
  sink = calloc(big, 4);
  printf("calloc overflow: %s, errno %d\n", sink ? "not NULL" : "NULL", errno);
  p = malloc(64 + zero);
  errno = 0;
  sink = realloc(p, big);
  printf("realloc too big: %s, errno %d, old block kept: %s\n", sink ? "not NULL" : "NULL", errno,
         p ? "yes" : "no");
  free(p);
  return 0;
}
