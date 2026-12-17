/* 4x4 float matrices; see engine/include/engine/mat4.h. Portable C11.
 * Byte order: floats in the machine's own order; on the PS3 that is the RSX's big-endian order. */
#include "engine/mat4.h"

#include <math.h>

mat4 mat4_identity(void) {
  mat4 r = {{0}};
  r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
  return r;
}

mat4 mat4_mul(mat4 a, mat4 b) {
  mat4 r;
  for (int i = 0; i < 4; i++) {
    for (int j = 0; j < 4; j++) {
      float s = 0.0f;
      for (int k = 0; k < 4; k++) s += a.m[i * 4 + k] * b.m[k * 4 + j];
      r.m[i * 4 + j] = s;
    }
  }
  return r;
}

mat4 mat4_translate(float x, float y, float z) {
  mat4 r = mat4_identity();
  r.m[3] = x;
  r.m[7] = y;
  r.m[11] = z;
  return r;
}

mat4 mat4_rotate_x(float rad) {
  const float c = cosf(rad), s = sinf(rad);
  mat4 r = mat4_identity();
  r.m[5] = c;
  r.m[6] = -s;
  r.m[9] = s;
  r.m[10] = c;
  return r;
}

mat4 mat4_rotate_y(float rad) {
  const float c = cosf(rad), s = sinf(rad);
  mat4 r = mat4_identity();
  r.m[0] = c;
  r.m[2] = s;
  r.m[8] = -s;
  r.m[10] = c;
  return r;
}

mat4 mat4_perspective(float fovy_rad, float aspect, float znear, float zfar) {
  const float f = 1.0f / tanf(fovy_rad * 0.5f);
  mat4 r = {{0}};
  r.m[0] = f / aspect;
  r.m[5] = f;
  r.m[10] = (zfar + znear) / (znear - zfar);
  r.m[11] = 2.0f * zfar * znear / (znear - zfar);
  r.m[14] = -1.0f;
  return r;
}

static void normalize3(float v[3]) {
  const float len = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (len > 0.0f) {
    v[0] /= len;
    v[1] /= len;
    v[2] /= len;
  }
}

static void cross3(const float a[3], const float b[3], float out[3]) {
  out[0] = a[1] * b[2] - a[2] * b[1];
  out[1] = a[2] * b[0] - a[0] * b[2];
  out[2] = a[0] * b[1] - a[1] * b[0];
}

static float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

mat4 mat4_look_at(const float eye[3], const float target[3], const float up[3]) {
  float f[3] = {target[0] - eye[0], target[1] - eye[1], target[2] - eye[2]};
  float s[3], u[3];
  normalize3(f);
  cross3(f, up, s);
  normalize3(s);
  cross3(s, f, u);
  mat4 r = mat4_identity();
  for (int c = 0; c < 3; c++) {
    r.m[c] = s[c];
    r.m[4 + c] = u[c];
    r.m[8 + c] = -f[c];
  }
  r.m[3] = -dot3(s, eye);
  r.m[7] = -dot3(u, eye);
  r.m[11] = dot3(f, eye);
  return r;
}

void mat4_mul_vec4(const mat4 *m, const float v[4], float out[4]) {
  for (int i = 0; i < 4; i++)
    out[i] = m->m[i * 4] * v[0] + m->m[i * 4 + 1] * v[1] + m->m[i * 4 + 2] * v[2] + m->m[i * 4 + 3] * v[3];
}
