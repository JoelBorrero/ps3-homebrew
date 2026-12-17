/* cfloat: float and double code built at -O2 (translator test, written for this project; see docs/translator.md).
 * Arithmetic, conversions both ways, compares, square root, absolute value, fused multiply-add, minimum, the
 * rounding functions and a small physics-style loop. Operands come from tables read by noinline functions, so GCC
 * cannot fold them; every result is printed as bits in hex. */
#include "tiny.h"

static const uint64_t dvals[] = {
  0x0000000000000000u, 0x8000000000000000u, 0x3ff0000000000000u, 0xc004000000000000u, 0x3fe0000000000000u,
  0x3ff8000000000000u, 0x4004000000000000u, 0xbfd999999999999au, 0x7ff0000000000000u, 0xfff0000000000000u,
  0x7fefffffffffffffu, 0x0010000000000000u, 0x0000000000000001u, 0x7ff8000000000123u, 0x7ff4000000000456u,
  0x43e0000000000000u, 0xc3e0000000000000u, 0x43f0000000000000u, 0xbff0000000000000u, 0x41effffffff00000u,
  0x3fb999999999999au, 0x432fffffffffffffu,
};
static const uint32_t fvals[] = {
  0x00000000u, 0x80000000u, 0x3f800000u, 0xc0200000u, 0x3f000000u, 0x3fc00000u, 0x40200000u, 0xbecccccdu,
  0x7f800000u, 0xff800000u, 0x7f7fffffu, 0x00800000u, 0x00000001u, 0x7fc00123u, 0x7fa00456u, 0x5f000000u,
  0xdf000000u, 0x5f800000u, 0xbf800000u, 0x4f800000u, 0x3dcccccdu, 0x4b7fffffu,
};
static const uint64_t ivals[] = {
  0u, 1u, 0xffffffffffffffffu, 0x7fffffffffffffffu, 0x8000000000000000u, 0x00000000ffffffffu, 0x0000000080000000u,
  0x0020000000000001u, 0x0020000000000003u, 0x1000001000000001u, 0x8000008000000001u, 0xfffffe8000000001u,
  0x0000000001000001u, 0x0000000081000001u, 0x123456789abcdef0u,
};

#define ND (sizeof dvals / sizeof dvals[0])
#define NF (sizeof fvals / sizeof fvals[0])
#define NI (sizeof ivals / sizeof ivals[0])

static double d_of(uint64_t u)
{
  double d;
  memcpy(&d, &u, 8);
  return d;
}

static uint64_t bits_d(double d)
{
  uint64_t u;
  memcpy(&u, &d, 8);
  return u;
}

static float f_of(uint32_t u)
{
  float f;
  memcpy(&f, &u, 4);
  return f;
}

static uint32_t bits_f(float f)
{
  uint32_t u;
  memcpy(&u, &f, 4);
  return u;
}

__attribute__((noinline)) double dget(unsigned i)
{
  return d_of(dvals[i]);
}

__attribute__((noinline)) float fget(unsigned i)
{
  return f_of(fvals[i]);
}

__attribute__((noinline)) uint64_t iget(unsigned i)
{
  return ivals[i];
}

static void line(const char *name, unsigned i, unsigned j, uint64_t v)
{
  print_str(name);
  print_str(" ");
  print_u64(i);
  print_str(" ");
  print_u64(j);
  print_str(" ");
  print_hex(v);
  print_nl();
}

__attribute__((noinline)) uint64_t darith(int op, double a, double b)
{
  switch (op) {
  case 0: return bits_d(a + b);
  case 1: return bits_d(a - b);
  case 2: return bits_d(a * b);
  case 3: return bits_d(a / b);
  case 4: return bits_d(-(a * b));
  case 5: return bits_d(__builtin_fmin(a, b));
  case 6: return bits_d(__builtin_fmax(a, b));
  case 7: return bits_d(__builtin_fma(a, b, 1.0));
  case 8: return bits_d(__builtin_fma(-a, b, 0.5));
  default: return (uint64_t)(a < b) | (uint64_t)(a <= b) << 1 | (uint64_t)(a == b) << 2 | (uint64_t)(a > b) << 3 |
             (uint64_t)(a != b) << 4 | (uint64_t)(a >= b) << 5;
  }
}

__attribute__((noinline)) uint32_t farith(int op, float a, float b)
{
  switch (op) {
  case 0: return bits_f(a + b);
  case 1: return bits_f(a - b);
  case 2: return bits_f(a * b);
  case 3: return bits_f(a / b);
  case 4: return bits_f(-(a * b));
  case 5: return bits_f(__builtin_fminf(a, b));
  case 6: return bits_f(__builtin_fmaxf(a, b));
  case 7: return bits_f(__builtin_fmaf(a, b, 1.0f));
  case 8: return bits_f(__builtin_fmaf(-a, b, 0.5f));
  default: return (uint32_t)(a < b) | (uint32_t)(a <= b) << 1 | (uint32_t)(a == b) << 2 | (uint32_t)(a > b) << 3 |
             (uint32_t)(a != b) << 4 | (uint32_t)(a >= b) << 5;
  }
}

__attribute__((noinline)) uint64_t dunary(int op, double a)
{
  switch (op) {
  case 0: return bits_d(__builtin_sqrt(a));
  case 1: return bits_d(__builtin_fabs(a));
  case 2: return bits_d(-a);
  case 3: return bits_d(__builtin_floor(a));
  case 4: return bits_d(__builtin_ceil(a));
  case 5: return bits_d(__builtin_trunc(a));
  case 6: return bits_d(__builtin_round(a));
  case 7: return bits_d(__builtin_nearbyint(a));
  case 8: return bits_d(__builtin_rint(a));
  case 9: return bits_d(__builtin_roundeven(a));
  case 10: return bits_f((float)a);
  case 11: return (uint64_t)(int64_t)__builtin_lround(a);
  case 12: return (uint64_t)(int64_t)__builtin_lfloor(a);
  case 13: return (uint64_t)(int64_t)__builtin_lceil(a);
  case 14: return a > -1.0 && a < 1.8e19 ? (uint64_t)a : 0;
  case 15: return a > -2147483649.0 && a < 2147483648.0 ? (uint64_t)(int64_t)(int32_t)a : 1;
  default: return a > -9.3e18 && a < 9.2e18 ? (uint64_t)(int64_t)a : 2;
  }
}

__attribute__((noinline)) uint64_t funary(int op, float a)
{
  switch (op) {
  case 0: return bits_f(__builtin_sqrtf(a));
  case 1: return bits_f(__builtin_fabsf(a));
  case 2: return bits_f(-a);
  case 3: return bits_f(__builtin_floorf(a));
  case 4: return bits_f(__builtin_ceilf(a));
  case 5: return bits_f(__builtin_truncf(a));
  case 6: return bits_f(__builtin_roundf(a));
  case 7: return bits_f(__builtin_nearbyintf(a));
  case 8: return bits_f(__builtin_rintf(a));
  case 9: return bits_f(__builtin_roundevenf(a));
  case 10: return bits_d((double)a);
  case 11: return (uint64_t)(int64_t)__builtin_lroundf(a);
  case 12: return (uint64_t)(int64_t)__builtin_lfloorf(a);
  case 13: return (uint64_t)(int64_t)__builtin_lceilf(a);
  case 14: return a > -1.0f && a < 1.8e19f ? (uint64_t)a : 0;
  case 15: return a > -2147483649.0f && a < 2147483648.0f ? (uint64_t)(int64_t)(int32_t)a : 1;
  default: return a > -9.3e18f && a < 9.2e18f ? (uint64_t)(int64_t)a : 2;
  }
}

__attribute__((noinline)) uint64_t iconv(int op, uint64_t v)
{
  switch (op) {
  case 0: return bits_d((double)(int64_t)v);
  case 1: return bits_d((double)v);
  case 2: return bits_f((float)(int64_t)v);
  case 3: return bits_f((float)v);
  case 4: return bits_d((double)(int32_t)(uint32_t)v);
  case 5: return bits_d((double)(uint32_t)v);
  case 6: return bits_f((float)(int32_t)(uint32_t)v);
  default: return bits_f((float)(uint32_t)v);
  }
}

/* A small physics-style loop: particles fall under gravity, bounce off the floor with damping and drag. */
#define NP 16
static float px[NP], py[NP], vx[NP], vy[NP];
static double energy;

__attribute__((noinline)) void start(int i)
{
  px[i] = (float)i * 0.5f - 4.0f;
  py[i] = 1.0f + (float)(i % 5);
  vx[i] = (float)(i % 7) - 3.0f;
  vy[i] = (float)(i % 3);
}

__attribute__((noinline)) void physics(int steps)
{
  const float dt = 1.0f / 60.0f, g = -9.81f, damp = 0.8f, drag = 0.999f;
  for (int s = 0; s < steps; s++) {
    for (int i = 0; i < NP; i++) {
      vy[i] = (vy[i] + g * dt) * drag;
      vx[i] = vx[i] * drag;
      px[i] = px[i] + vx[i] * dt;
      py[i] = py[i] + vy[i] * dt;
      if (py[i] < 0.0f) {
        py[i] = -py[i] * damp;
        vy[i] = -vy[i] * damp;
      }
      if (px[i] > 10.0f || px[i] < -10.0f)
        vx[i] = -vx[i];
    }
    double e = 0.0;
    for (int i = 0; i < NP; i++)
      e += 0.5 * ((double)vx[i] * vx[i] + (double)vy[i] * vy[i]) - 9.81 * py[i];
    energy = energy * 0.5 + __builtin_sqrt(__builtin_fabs(e));
  }
}

int main(void)
{
  static const char *const an[] = {"add", "sub", "mul", "div", "nmul", "fmin", "fmax", "fma1", "fnma", "cmp"};
  static const char *const un[] = {"sqrt", "fabs", "neg", "floor", "ceil", "trunc", "round", "nearbyint", "rint",
                                   "roundeven", "cvt", "lround", "lfloor", "lceil", "u64", "i32", "i64"};
  static const char *const cn[] = {"i64>d", "u64>d", "i64>f", "u64>f", "i32>d", "u32>d", "i32>f", "u32>f"};
  char name[16];
  for (int op = 0; op < 10; op++) {
    for (unsigned i = 0; i < ND; i++)
      for (unsigned j = 0; j < ND; j += 3) {
        memcpy(name, "d.", 2);
        memcpy(name + 2, an[op], 6);
        name[8] = 0;
        line(name, i, j, darith(op, dget(i), dget(j)));
      }
    for (unsigned i = 0; i < NF; i++)
      for (unsigned j = 0; j < NF; j += 3) {
        memcpy(name, "f.", 2);
        memcpy(name + 2, an[op], 6);
        name[8] = 0;
        line(name, i, j, farith(op, fget(i), fget(j)));
      }
  }
  for (int op = 0; op < 17; op++) {
    for (unsigned i = 0; i < ND; i++)
      line(un[op], i, 0, dunary(op, dget(i)));
    for (unsigned i = 0; i < NF; i++)
      line(un[op], i, 1, funary(op, fget(i)));
  }
  for (int op = 0; op < 8; op++)
    for (unsigned i = 0; i < NI; i++)
      line(cn[op], i, 0, iconv(op, iget(i)));
  for (int i = 0; i < NP; i++)
    start(i);
  physics(600);
  for (int i = 0; i < NP; i++) {
    line("px", (unsigned)i, 0, bits_f(px[i]));
    line("py", (unsigned)i, 0, bits_f(py[i]));
  }
  line("energy", 0, 0, bits_d(energy));
  return 0;
}
