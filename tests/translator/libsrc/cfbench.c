/* cfbench: a small particle simulation in float, the floating-point benchmark of ticket 032. Written for this project.
 * Particles fall under gravity, bounce off the walls of a box with damping and are pulled toward its centre by a
 * force that falls off with distance (a few divisions and one square root per particle per step); a double
 * accumulator sums their kinetic energy. No clock and no randomness: the start state comes from a fixed integer
 * sequence and the loop counts are fixed. It uses no maths library: the square root is __builtin_sqrtf of a sum of
 * squares, which GCC compiles to a bare FSQRT because the operand cannot be negative. It prints the bits of the
 * results, never a formatted float. Its size is fixed (docs/translator.md, "Floating-point speed (032)"). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define N 32
#define STEPS 200

static float px[N], py[N], vx[N], vy[N];

static uint32_t fbits(float f)
{
  uint32_t u;
  memcpy(&u, &f, 4);
  return u;
}

static uint64_t dbits(double d)
{
  uint64_t u;
  memcpy(&u, &d, 8);
  return u;
}

int main(void)
{
  const float dt = 0.01f, gravity = 9.81f, width = 100.0f, height = 60.0f, damp = -0.875f, pull = 40.0f;
  const float cx = width * 0.5f, cy = height * 0.5f;
  uint32_t s = 2024u, bounces = 0, sx = 0, sy = 0;
  double energy = 0.0;
  for (int i = 0; i < N; i++) {
    s = s * 1103515245u + 12345u;
    px[i] = (float)((s >> 8) % 1000u) / 10.0f;
    s = s * 1103515245u + 12345u;
    py[i] = (float)((s >> 8) % 600u) / 10.0f;
    s = s * 1103515245u + 12345u;
    vx[i] = (float)((int)((s >> 8) % 41u) - 20) / 4.0f;
    s = s * 1103515245u + 12345u;
    vy[i] = (float)((int)((s >> 8) % 41u) - 20) / 4.0f;
  }
  for (int step = 0; step < STEPS; step++) {
    for (int i = 0; i < N; i++) {
      float x, y, dx, dy, d, d2;
      vy[i] -= gravity * dt;
      x = px[i] + vx[i] * dt;
      y = py[i] + vy[i] * dt;
      if (x < 0.0f) {
        x = 0.0f - x;
        vx[i] = vx[i] * damp;
        bounces++;
      } else if (x > width) {
        x = width - (x - width);
        vx[i] = vx[i] * damp;
        bounces++;
      }
      if (y < 0.0f) {
        y = 0.0f - y;
        vy[i] = vy[i] * damp;
        bounces++;
      } else if (y > height) {
        y = height - (y - height);
        vy[i] = vy[i] * damp;
        bounces++;
      }
      dx = cx - x;
      dy = cy - y;
      d = __builtin_sqrtf(dx * dx + dy * dy) + 1.0f;
      d2 = d * d;
      vx[i] += dx / d2 * pull * dt;
      vy[i] += dy / d2 * pull * dt;
      px[i] = x;
      py[i] = y;
      energy += (double)(vx[i] * vx[i] + vy[i] * vy[i]) * 0.5;
    }
  }
  for (int i = 0; i < N; i++) {
    sx = sx * 31u + fbits(px[i]) + fbits(vx[i]);
    sy = sy * 31u + fbits(py[i]) + fbits(vy[i]);
  }
  printf("cfbench: %d particles, %d steps, %u bounces\n", N, STEPS, (unsigned)bounces);
  printf("x %08x y %08x energy %016llx\n", (unsigned)sx, (unsigned)sy, (unsigned long long)dbits(energy));
  return 0;
}
