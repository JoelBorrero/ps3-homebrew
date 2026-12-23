/* rt_math.h: sine and cosine for the C library wrappers sin, sinf and cosf (ticket 040; docs/translator.md, "Sine and
 * cosine (040)"), written for this project. Only double additions, subtractions, multiplications and compares, and
 * integer operations: no libm, and nothing a compiler may fuse (guest.h requires an ISO C mode, which sets
 * -ffp-contract=off), so every lane gives the same bits. Values are bits, as everywhere in the runtime. Included by
 * libc.c, after guest.h.
 *
 * x = n * pi/2 + r with |r| at most a little over pi/4, then the Taylor series of sine or cosine at r. pi/2 is cut
 * into three pieces with 26 bits or fewer and a rounded rest, so for |n| up to 2^27 the products with the first three
 * are exact. The constants were worked out from pi and the factorials; the method and its script are in the docs. */
#ifndef RT_MATH_H
#define RT_MATH_H

#include <stdint.h>

#define RT_M_SIN 0u /* the quadrant to add: sin(x) */
#define RT_M_COS 1u /* cos(x) = sin(x + pi/2) */

/* The largest |x| taken: 2^27 * pi/2, rounded down. */
#define RT_M_MAX 0x1.921fb54442d18p+27

/* 1 if the finite x is in the range; a NaN or an infinity is not. */
static inline int rt_m_in_range(double x)
{
  return x >= -RT_M_MAX && x <= RT_M_MAX;
}

/* sin(x + quadrant * pi/2) for x in the range. */
static double rt_m_sincos(double x, unsigned quadrant)
{
  const double p1 = 0x1.921fb5p+0, p2 = 0x1.110b46p-26, p3 = 0x1.1a6262p-54, p4 = 0x1.3145c06e0e689p-78;
  double r = x, tail = -0.0, z, y; /* x + -0 is x, also for x = -0 */
  if (x > 0x1.921fb54442d18p-1 || x < -0x1.921fb54442d18p-1) {
    /* n = the integer nearest x * 2/pi: adding 1.5 * 2^52 leaves it in the low bits */
    const double t = x * 0x1.45f306dc9c883p-1 + 0x1.8p+52, n = t - 0x1.8p+52;
    double b, s, v;
    quadrant += (unsigned)(g_bd(t) & 3);
    r = x - n * p1; /* exact */
    b = n * p2;     /* exact, as n * p3; what each subtraction rounds off goes to tail */
    s = r - b;
    v = s - r;
    tail = (r - (s - v)) - (b + v);
    b = n * p3;
    r = s - b;
    v = r - s;
    tail += (s - (r - v)) - (b + v);
    tail -= n * p4;
    s = r + tail;
    v = s - r;
    tail = (r - (s - v)) + (tail - v);
    r = s;
  }
  z = r * r;
  if (quadrant & 1) { /* 1 - z/2 + z^2/4! - ... - z^9/18!, less r * tail */
    const double h = 0.5 * z, w = 1.0 - h;
    y = -0x1.6827863b97d97p-53;
    y = y * z + 0x1.ae7f3e733b81fp-45;
    y = y * z - 0x1.93974a8c07c9dp-37;
    y = y * z + 0x1.1eed8eff8d898p-29;
    y = y * z - 0x1.27e4fb7789f5cp-22;
    y = y * z + 0x1.a01a01a01a01ap-16;
    y = y * z - 0x1.6c16c16c16c17p-10;
    y = y * z + 0x1.5555555555555p-5;
    y = w + (((1.0 - w) - h) + (y * z * z - r * tail));
  } else if (r < 0x1p-27 && r > -0x1p-27) { /* r^3 / 6 is under half a unit */
    y = r + tail;
  } else { /* r - r^3/3! + r^5/5! - ... + r^17/17!, plus tail * cos r */
    y = 0x1.952c77030ad4ap-49;
    y = y * z - 0x1.ae7f3e733b81fp-41;
    y = y * z + 0x1.6124613a86d09p-33;
    y = y * z - 0x1.ae64567f544e4p-26;
    y = y * z + 0x1.71de3a556c734p-19;
    y = y * z - 0x1.a01a01a01a01ap-13;
    y = y * z + 0x1.1111111111111p-7;
    y = y * z - 0x1.5555555555555p-3;
    y = r + (y * z * r + (tail - 0.5 * z * tail));
  }
  return quadrant & 2 ? -y : y;
}

#endif
