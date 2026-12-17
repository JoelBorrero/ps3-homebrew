/* cstr: string and memory functions, atoi, strtol, strtoul, qsort with comparator callbacks, library functions called
 * through function pointers, and exit (ticket 023). Written for this project. The strings come from noinline
 * functions and the sizes from volatile objects, so GCC neither folds nor inlines the calls. strcmp, strncmp and
 * memcmp results are printed as their sign: glibc on ARM64 returns other magnitudes. */
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile size_t vz = 0;
static volatile int vc = 'o';

struct rec {
  int key, id;
};

struct wide {
  int key, id;
  char pad[40];
};

static unsigned long calls;

__attribute__((noinline)) static const char *s(int i)
{
  static const char *const t[] = {"hello, world", "", "hello", "help", "world", "  -123abc", "0x1f", "017",
                                  "zz", "-0xg", "9223372036854775808", "-9223372036854775809", "18446744073709551616",
                                  "-1", " +42!", "101102", "2147483648", "99999999999999999999", "0x", "ff"};
  return t[i];
}

static int sign(int v)
{
  return v < 0 ? -1 : v > 0;
}

static int cmp_int(const void *a, const void *b)
{
  int x = *(const int *)a, y = *(const int *)b;
  calls++;
  return x < y ? -1 : x > y;
}

static int cmp_rec(const void *a, const void *b)
{
  const struct rec *x = a, *y = b;
  calls++;
  return x->key - y->key;
}

static int cmp_wide(const void *a, const void *b)
{
  const struct wide *x = a, *y = b;
  calls++;
  return (x->key > y->key) - (x->key < y->key);
}

/* A comparator that itself calls the library (a wrapper inside a nested run). */
static int cmp_str(const void *a, const void *b)
{
  calls++;
  return strcmp(*(char *const *)a, *(char *const *)b);
}

static void (*volatile free_fn)(void *) = free;
static size_t (*volatile len_fn[2])(const char *) = {strlen, NULL};
static int (*volatile cmp_fn)(const char *, const char *) = strcmp;

/* At -O2 glibc's <stdlib.h> gives atoi an inline body (a strtol call). This declaration names the same function
 * (its assembler name is atoi) without that body, so the program calls atoi itself, as newlib's programs do. */
extern int call_atoi(const char *p) __asm__("atoi");

static void numbers(void)
{
  char *end;
  long v;
  unsigned long u;
  int i;
  static const struct {
    int str, base;
  } longs[] = {{5, 10}, {6, 0}, {7, 0}, {6, 16}, {19, 16}, {8, 36}, {15, 2}, {9, 0}, {9, 16}, {18, 0}, {10, 10},
               {11, 10}, {4, 10}, {1, 10}, {14, 0}, {6, 1}, {6, 37}};
  printf("atoi: %d %d %d %d %d\n", call_atoi(s(5)), call_atoi(s(14)), call_atoi(s(16)), call_atoi(s(4)),
         call_atoi(s(6)));
  errno = 0;
  i = call_atoi(s(17));
  printf("atoi overflow: %d errno %d\n", i, errno);
  for (i = 0; i < (int)(sizeof longs / sizeof longs[0]); i++) {
    const char *str = s(longs[i].str);
    errno = 0;
    end = NULL;
    v = strtol(str, &end, longs[i].base);
    printf("strtol(\"%s\", %d) = %ld, end +%d, errno %d\n", str, longs[i].base, v, end ? (int)(end - str) : -1,
           errno);
  }
  errno = 0;
  u = strtoul(s(13), &end, 10);
  printf("strtoul(\"-1\") = %lu, end +%d, errno %d\n", u, (int)(end - s(13)), errno);
  errno = 0;
  u = strtoul(s(12), &end, 0);
  printf("strtoul overflow = %lu, end +%d, errno %d\n", u, (int)(end - s(12)), errno);
  errno = 0;
  u = strtoul(s(14), NULL, 10);
  printf("strtoul(\" +42!\") = %lu, errno %d\n", u, errno);
  errno = 0;
  u = strtoul(s(10), &end, 16);
  printf("strtoul(hex) = %lx, end +%d, errno %d\n", u, (int)(end - s(10)), errno);
}

static void strings(void)
{
  char buf[64], buf2[64];
  const char *h = s(0), *p;
  size_t n = 5 + vz;
  printf("strlen: %u %u %u\n", (unsigned)strlen(h), (unsigned)strlen(s(1)), (unsigned)strlen(s(10)));
  printf("strcmp: %d %d %d %d %d\n", sign(strcmp(s(2), s(3))), sign(strcmp(s(3), s(2))), sign(strcmp(s(2), s(2))),
         sign(strcmp(s(1), s(2))), sign(strcmp(s(2), s(0))));
  printf("strncmp: %d %d %d %d\n", sign(strncmp(s(2), s(3), 3 + vz)), sign(strncmp(s(2), s(3), 4 + vz)),
         sign(strncmp(s(2), s(0), n)), sign(strncmp(s(2), s(0), 6 + vz)));
  printf("memcmp: %d %d %d\n", sign(memcmp(s(2), s(3), 3 + vz)), sign(memcmp(s(2), s(3), 4 + vz)),
         sign(memcmp(s(1), s(2), vz)));
  p = memchr(h, vc, strlen(h));
  printf("memchr: +%d %s %s\n", p ? (int)(p - h) : -1, memchr(h, 'z' + (int)vz, strlen(h)) ? "found" : "not found",
         memchr(h, vc, vz) ? "found" : "not found");
  p = strchr(h, vc);
  printf("strchr: +%d +%d %s\n", (int)(p - h), (int)(strchr(h, (int)vz) - h), strchr(h, 'z' + (int)vz) ? "found" : "not found");
  p = strrchr(h, vc);
  printf("strrchr: +%d +%d %s\n", (int)(p - h), (int)(strrchr(h, (int)vz) - h),
         strrchr(h, 'q' + (int)vz) ? "found" : "not found");
  p = strstr(h, s(4));
  printf("strstr: +%d %s +%d\n", (int)(p - h), strstr(h, s(3)) ? "found" : "not found", (int)(strstr(h, s(1)) - h));

  strcpy(buf, h);
  strcat(buf, s(4));
  strcat(buf, s(1));
  printf("strcpy and strcat: [%s] %u\n", buf, (unsigned)strlen(buf));
  memset(buf2, 'x', sizeof buf2 + vz);
  strncpy(buf2, s(2), 3 + vz);
  buf2[8] = 0;
  printf("strncpy short: [%s]\n", buf2);
  memset(buf2, 'x', sizeof buf2 + vz);
  strncpy(buf2, s(3), 8 + vz);
  printf("strncpy padded: [%s] %d %d %d\n", buf2, buf2[4], buf2[7], buf2[8]);

  memcpy(buf, h, 13 + vz);
  memmove(buf + 2, buf, 10 + vz); /* overlapping, forward */
  printf("memmove forward: [%s]\n", buf);
  memcpy(buf, h, 13 + vz);
  memmove(buf, buf + 3, 10 + vz); /* overlapping, backward */
  printf("memmove backward: [%s]\n", buf);
  memset(buf, '-', n);
  memset(buf + n, 0, 1 + vz);
  printf("memset: [%s]\n", buf);
  memcpy(buf, h, vz); /* zero bytes: nothing happens */
  printf("memcpy 0: [%s]\n", buf);
}

static void sorting(void)
{
  int a[50], i;
  struct rec r[40];
  struct wide w[30];
  const char *words[8];
  uint32_t x = 2024;
  for (i = 0; i < 50; i++) {
    x = x * 1664525u + 1013904223u;
    a[i] = (int)(x >> 20) - 2048;
  }
  calls = 0;
  qsort(a, 50, sizeof a[0], cmp_int);
  printf("qsort ints: %lu calls:", calls);
  for (i = 0; i < 50; i += 7)
    printf(" %d", a[i]);
  printf(" ... %d\n", a[49]);

  for (i = 0; i < 40; i++) {
    x = x * 1664525u + 1013904223u;
    r[i].key = (int)((x >> 16) % 5u);
    r[i].id = i;
  }
  calls = 0;
  qsort(r, 40, sizeof r[0], cmp_rec);
  printf("qsort equal keys: %lu calls:", calls);
  for (i = 0; i < 40; i++)
    printf(" %d.%d", r[i].key, r[i].id);
  printf("\n");

  for (i = 0; i < 30; i++) {
    x = x * 1664525u + 1013904223u;
    w[i].key = (int)((x >> 16) % 4u);
    w[i].id = i;
    memset(w[i].pad, i, sizeof w[i].pad + vz);
  }
  calls = 0;
  qsort(w, 30, sizeof w[0], cmp_wide);
  printf("qsort 48-byte records: %lu calls:", calls);
  for (i = 0; i < 30; i++)
    printf(" %d.%d", w[i].key, w[i].id);
  printf(" pad %d\n", w[29].pad[39]);

  for (i = 0; i < 8; i++)
    words[i] = s((i * 3) % 8);
  calls = 0;
  qsort(words, 8, sizeof words[0], cmp_str);
  printf("qsort strings: %lu calls:", calls);
  for (i = 0; i < 8; i++)
    printf(" [%s]", words[i]);
  printf("\n");
  qsort(a, 1 + vz, sizeof a[0], cmp_int);
  qsort(a, vz, sizeof a[0], cmp_int);
}

static void pointers(void)
{
  char *p = malloc(32);
  len_fn[1] = len_fn[0];
  strcpy(p, s(2));
  printf("through pointers: strlen %u, strcmp %d\n", (unsigned)len_fn[1](p), sign(cmp_fn(p, s(3))));
  free_fn(p);
  free_fn(NULL);
}

__attribute__((noinline)) static void finish(int status)
{
  printf("exit(%d) from a nested function\n", status);
  exit(status);
}

int main(void)
{
  numbers();
  strings();
  sorting();
  pointers();
  finish((int)vz);
  return 1;
}
