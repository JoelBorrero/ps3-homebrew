/* cfuncs: calls in compiled C (translator test, written for this project; see docs/translator.md). Recursion,
 * sorts through a comparator function pointer, an array of function pointers, a struct passed and returned by
 * value, and mixed 32- and 64-bit arithmetic. */
#include "tiny.h"

static void show(const char *label, uint64_t v)
{
  print_str(label);
  print_str(" ");
  print_u64(v);
  print_str(" ");
  print_hex(v);
  print_nl();
}

__attribute__((noinline)) static uint64_t fib(unsigned n)
{
  return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

__attribute__((noinline)) static unsigned ackermann(unsigned m, unsigned n)
{
  if (m == 0)
    return n + 1;
  if (n == 0)
    return ackermann(m - 1, 1);
  return ackermann(m - 1, ackermann(m, n - 1));
}

typedef int (*cmp_fn)(const void *a, const void *b);

static int cmp_i32_up(const void *a, const void *b)
{
  int32_t x = *(const int32_t *)a, y = *(const int32_t *)b;
  return (x > y) - (x < y);
}

static int cmp_i32_down(const void *a, const void *b)
{
  return cmp_i32_up(b, a);
}

static int cmp_u64_low_byte(const void *a, const void *b)
{
  uint64_t x = *(const uint64_t *)a & 0xff, y = *(const uint64_t *)b & 0xff;
  return (x > y) - (x < y);
}

__attribute__((noinline)) static void insertion_sort(void *base, size_t n, size_t size, cmp_fn cmp)
{
  unsigned char *p = base, tmp[16];
  size_t i, j;
  for (i = 1; i < n; i++) {
    memcpy(tmp, p + i * size, size);
    for (j = i; j > 0 && cmp(p + (j - 1) * size, tmp) > 0; j--)
      memcpy(p + j * size, p + (j - 1) * size, size);
    memcpy(p + j * size, tmp, size);
  }
}

static void swap_bytes(unsigned char *a, unsigned char *b, size_t size)
{
  while (size--) {
    unsigned char t = *a;
    *a++ = *b;
    *b++ = t;
  }
}

__attribute__((noinline)) static void quick_sort(unsigned char *p, size_t n, size_t size, cmp_fn cmp)
{
  size_t i, last = 0;
  if (n < 2)
    return;
  swap_bytes(p, p + (n / 2) * size, size);
  for (i = 1; i < n; i++)
    if (cmp(p + i * size, p) < 0)
      swap_bytes(p + ++last * size, p + i * size, size);
  swap_bytes(p, p + last * size, size);
  quick_sort(p, last, size, cmp);
  quick_sort(p + (last + 1) * size, n - last - 1, size, cmp);
}

static uint32_t rng_state = 12345u;

static uint32_t rng(void)
{
  rng_state = rng_state * 1103515245u + 12345u;
  return rng_state >> 1;
}

static uint64_t op_add(uint64_t a, uint64_t b) { return a + b; }
static uint64_t op_sub(uint64_t a, uint64_t b) { return a - b; }
static uint64_t op_mul(uint64_t a, uint64_t b) { return a * b; }
static uint64_t op_xor(uint64_t a, uint64_t b) { return a ^ b; }
static uint64_t op_rot(uint64_t a, uint64_t b) { return (a << (b & 63)) | (a >> ((64 - (b & 63)) & 63)); }

static uint64_t (*const ops[])(uint64_t, uint64_t) = {op_add, op_sub, op_mul, op_xor, op_rot};

struct big {
  int32_t a[17];
  uint64_t sum;
  char tag[6];
};

__attribute__((noinline)) static struct big transform(struct big in, int32_t k)
{
  struct big out = in;
  int i;
  out.sum = 0;
  for (i = 0; i < 17; i++) {
    out.a[i] = in.a[16 - i] * k - i;
    out.sum += (uint64_t)(int64_t)out.a[i];
  }
  out.tag[0] = (char)(in.tag[0] + 1);
  return out;
}

/* Signed 32 x 32 -> 64 products, signed division and remainder, sign and zero extensions; the running sum is
 * unsigned, so nothing overflows. */
__attribute__((noinline)) static uint64_t mixed(int32_t a, uint32_t b, int64_t c, uint64_t d)
{
  uint64_t r = (uint64_t)((int64_t)a * (int64_t)(int32_t)(b >> 1));
  r += (uint64_t)(c / (a | 1));
  r ^= d >> (b & 31);
  r -= (uint32_t)a * 7u;
  r += (uint64_t)(int64_t)(int32_t)(b ^ 0x80000000u);
  return r + (uint64_t)(c % 1000) + (uint64_t)((int64_t)a % 13);
}

int main(void)
{
  int32_t v[24];
  uint64_t w[12];
  int i;
  struct big s, t;

  show("fib20", fib(20));
  show("fib1", fib(1));
  show("ack23", ackermann(2, 3));
  show("ack32", ackermann(3, 2));

  for (i = 0; i < 24; i++)
    v[i] = (int32_t)(rng() % 2001) - 1000;
  insertion_sort(v, 24, sizeof v[0], cmp_i32_up);
  print_str("isort up:");
  for (i = 0; i < 24; i++) {
    print_str(" ");
    print_hex((uint64_t)(int64_t)v[i]);
    if (i % 6 == 5)
      print_nl();
  }
  quick_sort((unsigned char *)v, 24, sizeof v[0], cmp_i32_down);
  print_str("qsort down:");
  for (i = 0; i < 24; i++) {
    print_str(" ");
    print_u64((uint64_t)(int64_t)v[i] & 0xffffffffu);
  }
  print_nl();
  for (i = 0; i < 12; i++)
    w[i] = ((uint64_t)rng() << 32) | rng();
  quick_sort((unsigned char *)w, 12, sizeof w[0], cmp_u64_low_byte);
  for (i = 0; i < 12; i++)
    show("qsort u64", w[i]);
  insertion_sort(w, 12, sizeof w[0], cmp_u64_low_byte);
  show("isort stable first", w[0]);

  {
    uint64_t acc = 0x0123456789abcdefu;
    for (i = 0; i < 20; i++) {
      acc = ops[i % 5](acc, (uint64_t)i * 0x9e3779b97f4a7c15u);
      show("op", acc);
    }
  }

  for (i = 0; i < 17; i++)
    s.a[i] = i * i - 50;
  s.sum = 0;
  memcpy(s.tag, "kart", 5);
  s.tag[5] = 0;
  t = transform(s, -3);
  t = transform(t, 5);
  show("struct sum", t.sum);
  show("struct a0", (uint64_t)(int64_t)t.a[0]);
  show("struct a16", (uint64_t)(int64_t)t.a[16]);
  print_str("struct tag ");
  print_str(t.tag);
  print_nl();

  show("mixed1", mixed(-12345, 0xfffffff0u, -9876543210, 0xfedcba9876543210u));
  show("mixed2", mixed(2147483647, 31, 4000000000000, 1));
  show("mixed3", mixed(-1, 1u << 31, -1, ~0ull));
  return 0;
}
