/* cvec: loops that GCC vectorises at -O3 (translator test, written for this project; see docs/translator.md).
 * Each loop is a noinline function over 64-element arrays: 32-bit add, multiply-subtract, shift-xor,
 * compare-select and bit operations, 8-bit add and unsigned max, float k*a+b and multiply, a 32-bit sum reduction,
 * a struct copy and zeroing. The inputs come from a seeded generator; every result is printed in hex. */
#include "tiny.h"

#define N 64

int32_t a32[N], b32[N], c32[N];
uint8_t a8[N], b8[N], c8[N];
float af[N], bf[N], cf[N];
struct P {
  int32_t x, y, z, w;
} ps[8], pd[8];

__attribute__((noinline)) void add32(void)
{
  for (int i = 0; i < N; i++)
    c32[i] = (int32_t)((uint32_t)a32[i] + (uint32_t)b32[i]);
}

__attribute__((noinline)) void mul32(void)
{
  for (int i = 0; i < N; i++)
    c32[i] = (int32_t)((uint32_t)a32[i] * (uint32_t)b32[i] - (uint32_t)c32[i]);
}

__attribute__((noinline)) void shf32(void)
{
  for (int i = 0; i < N; i++)
    c32[i] = (int32_t)(((uint32_t)a32[i] << 3) ^ (uint32_t)(b32[i] >> 2));
}

__attribute__((noinline)) void sel32(void)
{
  for (int i = 0; i < N; i++)
    c32[i] = a32[i] > b32[i] ? a32[i] : (int32_t)((uint32_t)b32[i] + 1);
}

__attribute__((noinline)) void max8(void)
{
  for (int i = 0; i < N; i++)
    c8[i] = a8[i] > b8[i] ? a8[i] : b8[i];
}

__attribute__((noinline)) void add8(void)
{
  for (int i = 0; i < N; i++)
    c8[i] = (uint8_t)(a8[i] + b8[i]);
}

__attribute__((noinline)) void saxpy(float k)
{
  for (int i = 0; i < N; i++)
    cf[i] = k * af[i] + bf[i];
}

__attribute__((noinline)) void fmulv(void)
{
  for (int i = 0; i < N; i++)
    cf[i] = af[i] * bf[i];
}

__attribute__((noinline)) uint32_t sum32(void)
{
  uint32_t s = 0;
  for (int i = 0; i < N; i++)
    s += (uint32_t)a32[i];
  return s;
}

__attribute__((noinline)) void copy(void)
{
  for (int i = 0; i < 8; i++)
    pd[i] = ps[i];
}

__attribute__((noinline)) void zero(void)
{
  for (int i = 0; i < N; i++)
    c32[i] = 0;
}

__attribute__((noinline)) void bits(void)
{
  for (int i = 0; i < N; i++)
    c32[i] = (a32[i] & b32[i]) | ~c32[i];
}

static uint32_t seed = 12345;

__attribute__((noinline)) static uint32_t rnd(void)
{
  seed = seed * 1103515245u + 12345u;
  return seed ^ (seed >> 15);
}

static uint32_t fbits(float f)
{
  uint32_t u;
  memcpy(&u, &f, 4);
  return u;
}

static void init(void)
{
  for (int i = 0; i < N; i++) {
    a32[i] = (int32_t)rnd();
    b32[i] = (int32_t)rnd();
    c32[i] = (int32_t)rnd();
    a8[i] = (uint8_t)rnd();
    b8[i] = (uint8_t)rnd();
    af[i] = (float)(int32_t)(rnd() % 4001u) * 0.125f - 250.0f;
    bf[i] = (float)(int32_t)(rnd() % 4001u) * 0.0625f - 125.0f;
  }
  for (int i = 0; i < 8; i++) {
    ps[i].x = (int32_t)rnd();
    ps[i].y = (int32_t)rnd();
    ps[i].z = (int32_t)rnd();
    ps[i].w = (int32_t)rnd();
  }
}

static void show32(const char *name)
{
  for (int i = 0; i < N; i += 4) {
    print_str(name);
    print_str(" ");
    print_u64((uint64_t)i);
    for (int j = i; j < i + 4; j++) {
      print_str(" ");
      print_hex((uint32_t)c32[j]);
    }
    print_nl();
  }
}

static void show8(const char *name)
{
  for (int i = 0; i < N; i += 8) {
    uint64_t v = 0;
    for (int j = i + 7; j >= i; j--)
      v = (v << 8) | c8[j];
    print_str(name);
    print_str(" ");
    print_u64((uint64_t)i);
    print_str(" ");
    print_hex(v);
    print_nl();
  }
}

static void showf(const char *name)
{
  for (int i = 0; i < N; i += 4) {
    print_str(name);
    print_str(" ");
    print_u64((uint64_t)i);
    for (int j = i; j < i + 4; j++) {
      print_str(" ");
      print_hex(fbits(cf[j]));
    }
    print_nl();
  }
}

int main(void)
{
  init();
  add32();
  show32("add32");
  mul32();
  show32("mul32");
  shf32();
  show32("shf32");
  sel32();
  show32("sel32");
  bits();
  show32("bits");
  max8();
  show8("max8");
  add8();
  show8("add8");
  saxpy(1.5f);
  showf("saxpy");
  saxpy(-0.3f);
  showf("saxpy2");
  fmulv();
  showf("fmul");
  print_str("sum32 ");
  print_hex(sum32());
  print_nl();
  copy();
  for (int i = 0; i < 8; i++) {
    print_str("copy ");
    print_u64((uint64_t)i);
    print_str(" ");
    print_hex(((uint64_t)(uint32_t)pd[i].y << 32) | (uint32_t)pd[i].x);
    print_str(" ");
    print_hex(((uint64_t)(uint32_t)pd[i].w << 32) | (uint32_t)pd[i].z);
    print_nl();
  }
  zero();
  show32("zero");
  return 0;
}
