/* Host test for engine/src/mat4.c: every function against hand-worked values (tolerance 1e-5), look_at mapping the
 * eye to the origin and the target onto -z, and perspective mapping near and far on the axis to NDC z -1 and +1. */
#include <math.h>
#include <stdio.h>

#include "../../engine/src/mat4.c"

#define TOL 1e-5f
/* Spelled out: M_PI is hidden under -std=c11. */
#define PI_F 3.14159265358979323846f

static int failures;

static void expect(int ok, const char *what) {
  if (!ok) {
    failures++;
    printf("FAIL %s\n", what);
  }
}

static int near_f(float a, float b) { return fabsf(a - b) <= TOL; }

static int mat_is(const mat4 *m, const float want[16]) {
  for (int i = 0; i < 16; i++)
    if (!near_f(m->m[i], want[i])) return 0;
  return 1;
}

static int vec_is(const float *v, const float *want, int n) {
  for (int i = 0; i < n; i++)
    if (!near_f(v[i], want[i])) return 0;
  return 1;
}

static void check_basic(void) {
  const float id[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  mat4 m = mat4_identity();
  expect(mat_is(&m, id), "identity");

  m = mat4_translate(1.5f, -2.0f, 3.0f);
  const float t[16] = {1, 0, 0, 1.5f, 0, 1, 0, -2.0f, 0, 0, 1, 3.0f, 0, 0, 0, 1};
  expect(mat_is(&m, t), "translate puts x, y, z in the last column (m[3], m[7], m[11])");

  const float p[4] = {1, 2, 3, 1}, d[4] = {1, 2, 3, 0};
  float out[4];
  mat4_mul_vec4(&m, p, out);
  const float tp[4] = {2.5f, 0.0f, 6.0f, 1.0f};
  expect(vec_is(out, tp, 4), "translate moves a point");
  mat4_mul_vec4(&m, d, out);
  expect(vec_is(out, d, 4), "translate leaves a direction (w 0) alone");

  /* rotate_y(90 deg): x -> -z, z -> x. */
  m = mat4_rotate_y(PI_F / 2);
  const float ry[16] = {0, 0, 1, 0, 0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 0, 1};
  expect(mat_is(&m, ry), "rotate_y(90 deg)");
  const float x1[4] = {1, 0, 0, 1}, mz[4] = {0, 0, -1, 1};
  mat4_mul_vec4(&m, x1, out);
  expect(vec_is(out, mz, 4), "rotate_y(90 deg) turns +x into -z");

  /* rotate_x(90 deg): y -> z, z -> -y. */
  m = mat4_rotate_x(PI_F / 2);
  const float rx[16] = {1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1};
  expect(mat_is(&m, rx), "rotate_x(90 deg)");
  const float y1[4] = {0, 1, 0, 1}, pz[4] = {0, 0, 1, 1};
  mat4_mul_vec4(&m, y1, out);
  expect(vec_is(out, pz, 4), "rotate_x(90 deg) turns +y into +z");

  /* rotate_y(30 deg): cos 0.8660254, sin 0.5. */
  m = mat4_rotate_y(PI_F / 6);
  const float ry30[16] = {0.8660254f, 0, 0.5f, 0, 0, 1, 0, 0, -0.5f, 0, 0.8660254f, 0, 0, 0, 0, 1};
  expect(mat_is(&m, ry30), "rotate_y(30 deg)");

  /* mul: a * b with hand-worked numbers, and the order of application. */
  mat4 a, b;
  for (int i = 0; i < 16; i++) {
    a.m[i] = (float)(i + 1);
    b.m[i] = (float)(16 - i);
  }
  m = mat4_mul(a, b);
  const float ab[16] = {80, 70, 60, 50, 240, 214, 188, 162, 400, 358, 316, 274, 560, 502, 444, 386};
  expect(mat_is(&m, ab), "mul of 1..16 and 16..1");
  m = mat4_mul(mat4_translate(1, 0, 0), mat4_rotate_y(PI_F / 2));
  mat4_mul_vec4(&m, x1, out);
  const float tr[4] = {1, 0, -1, 1};
  expect(vec_is(out, tr, 4), "mul(translate, rotate) rotates first, then translates");
  m = mat4_mul(mat4_identity(), a);
  expect(mat_is(&m, a.m), "identity * a = a");
}

static void check_look_at(void) {
  const float eye[3] = {0, 1.6f, 5}, target[3] = {0, 0, 0}, up[3] = {0, 1, 0};
  mat4 v = mat4_look_at(eye, target, up);
  float out[4];
  const float e4[4] = {0, 1.6f, 5, 1}, origin[4] = {0, 0, 0, 1};
  mat4_mul_vec4(&v, e4, out);
  expect(vec_is(out, origin, 4), "look_at maps the eye to the origin");
  const float t4[4] = {0, 0, 0, 1};
  mat4_mul_vec4(&v, t4, out);
  const float dist = sqrtf(1.6f * 1.6f + 25.0f);
  const float on_z[4] = {0, 0, -dist, 1};
  expect(vec_is(out, on_z, 4), "look_at maps the target onto -z at its distance");

  /* Hand-worked: f = (0, -1.6, -5) / 5.2497619, s = (1, 0, 0), u = (0, 0.9524241, -0.3047757). */
  const float n = 5.2497619f;
  const float want[16] = {1, 0, 0, 0,
                          0, 5.0f / n, -1.6f / n, 0,
                          0, 1.6f / n, 5.0f / n, -dist,
                          0, 0, 0, 1};
  expect(mat_is(&v, want), "look_at from (0, 1.6, 5) at the origin");

  /* A camera on +x looking at the origin: world -x is its forward, world -z its right. */
  const float eye2[3] = {3, 0, 0};
  v = mat4_look_at(eye2, target, up);
  const float want2[16] = {0, 0, -1, 0, 0, 1, 0, 0, 1, 0, 0, -3, 0, 0, 0, 1};
  expect(mat_is(&v, want2), "look_at from (3, 0, 0) at the origin");
}

static void check_perspective(void) {
  /* fovy 90 deg: f = 1; aspect 2; near 1, far 3: z row (0, 0, -2, -3). */
  mat4 p = mat4_perspective(PI_F / 2, 2.0f, 1.0f, 3.0f);
  const float want[16] = {0.5f, 0, 0, 0, 0, 1, 0, 0, 0, 0, -2, -3, 0, 0, -1, 0};
  expect(mat_is(&p, want), "perspective(90 deg, 2, 1, 3)");

  /* The scene's projection: near 1 and far 20 on the axis land on NDC z -1 and +1. */
  p = mat4_perspective(50.0f * PI_F / 180.0f, 1280.0f / 720.0f, 1.0f, 20.0f);
  const float zn[4] = {0, 0, -1, 1}, zf[4] = {0, 0, -20, 1};
  float out[4];
  mat4_mul_vec4(&p, zn, out);
  expect(near_f(out[3], 1.0f) && near_f(out[2] / out[3], -1.0f), "perspective maps near to NDC z -1");
  mat4_mul_vec4(&p, zf, out);
  expect(near_f(out[3], 20.0f) && near_f(out[2] / out[3], 1.0f), "perspective maps far to NDC z +1");
  /* f = 1 / tan(25 deg) = 2.1445069. */
  expect(near_f(p.m[5], 2.1445069f) && near_f(p.m[0], 2.1445069f * 720.0f / 1280.0f),
         "perspective(50 deg): f = 1 / tan(25 deg), x scale f / aspect");
}

int main(void) {
  check_basic();
  check_look_at();
  check_perspective();
  printf("mat4_test: %s\n", failures ? "FAILED" : "all checks passed");
  return failures ? 1 : 0;
}
