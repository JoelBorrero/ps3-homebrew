/* tiny.c: the minimal runtime of the translator's C test programs (written for this project; see
 * docs/translator.md). Built alone with -fno-builtin -fno-tree-loop-distribute-patterns, so the memory functions
 * below are never turned into calls to themselves. */
#include "tiny.h"

/* _start: clear the frame pointer and the link register, call main, exit with its result. */
__asm__(".text\n"
        ".globl _start\n"
        ".type _start, %function\n"
        "_start:\n"
        "  mov x29, #0\n"
        "  mov x30, #0\n"
        "  bl main\n"
        "  bl tiny_exit\n"
        ".size _start, . - _start\n");

static long sys_write(long fd, const void *buf, long n)
{
  register long x8 __asm__("x8") = 64;
  register long x0 __asm__("x0") = fd;
  register long x1 __asm__("x1") = (long)buf;
  register long x2 __asm__("x2") = n;
  __asm__ volatile("svc #0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
  return x0;
}

static char line[128];
static size_t line_len;

static void flush(void)
{
  size_t done = 0;
  while (done < line_len) {
    long n = sys_write(1, line + done, (long)(line_len - done));
    if (n <= 0)
      break;
    done += (size_t)n;
  }
  line_len = 0;
}

static void put(char c)
{
  line[line_len++] = c;
  if (c == '\n' || line_len == sizeof line)
    flush();
}

void print_str(const char *s)
{
  while (*s)
    put(*s++);
}

void print_u64(uint64_t v)
{
  char d[20];
  int n = 0;
  do {
    d[n++] = (char)('0' + v % 10);
    v /= 10;
  } while (v);
  while (n)
    put(d[--n]);
}

void print_hex(uint64_t v)
{
  int i;
  for (i = 60; i >= 0; i -= 4)
    put("0123456789abcdef"[(v >> i) & 0xf]);
}

void print_nl(void)
{
  put('\n');
}

_Noreturn void tiny_exit(int code)
{
  register long x8 __asm__("x8") = 94;
  register long x0 __asm__("x0") = code;
  flush();
  __asm__ volatile("svc #0" : : "r"(x8), "r"(x0) : "memory");
  for (;;) {
  }
}

void *memcpy(void *dst, const void *src, size_t n)
{
  unsigned char *d = dst;
  const unsigned char *s = src;
  while (n--)
    *d++ = *s++;
  return dst;
}

void *memmove(void *dst, const void *src, size_t n)
{
  unsigned char *d = dst;
  const unsigned char *s = src;
  if ((uintptr_t)d < (uintptr_t)s) {
    while (n--)
      *d++ = *s++;
  } else if ((uintptr_t)d > (uintptr_t)s) {
    while (n--)
      d[n] = s[n];
  }
  return dst;
}

void *memset(void *dst, int c, size_t n)
{
  unsigned char *d = dst;
  while (n--)
    *d++ = (unsigned char)c;
  return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
  const unsigned char *p = a, *q = b;
  for (; n; n--, p++, q++) {
    if (*p != *q)
      return *p < *q ? -1 : 1;
  }
  return 0;
}
