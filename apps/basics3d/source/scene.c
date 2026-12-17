/* The fixed scene of 3D Basics; see scene.h. Plain C (no PS3 headers). */
#include "scene.h"

#include <math.h>

#define DEG (3.14159265358979323846f / 180.0f) /* spelled out: M_PI is not standard C */

/* Camera: eye, target and up; a 50 degree vertical field of view, near 1, far 20. */
static const float EYE[3] = {0.0f, 1.6f, 5.0f};
static const float TARGET[3] = {0.0f, 0.0f, 0.0f};
static const float UP[3] = {0.0f, 1.0f, 0.0f};
#define FOVY_DEG 50.0f
#define Z_NEAR 1.0f
#define Z_FAR 20.0f

static void set_color(float out[4], float r, float g, float b) {
  out[0] = r;
  out[1] = g;
  out[2] = b;
  out[3] = 1.0f;
}

void scene_build(float aspect, scene_object out[SCENE_OBJECTS]) {
  const mat4 view_proj =
      mat4_mul(mat4_perspective(FOVY_DEG * DEG, aspect, Z_NEAR, Z_FAR), mat4_look_at(EYE, TARGET, UP));

  out[SCENE_PYRAMID].model = mat4_mul(mat4_translate(0.6f, -0.2f, 0.6f), mat4_rotate_y(-25.0f * DEG));
  set_color(out[SCENE_PYRAMID].color, 0.30f, 0.60f, 0.95f);

  out[SCENE_CUBE].model = mat4_mul(mat4_translate(-0.7f, 0.0f, -0.8f),
                                   mat4_mul(mat4_rotate_y(35.0f * DEG), mat4_rotate_x(20.0f * DEG)));
  set_color(out[SCENE_CUBE].color, 0.90f, 0.45f, 0.20f);

  for (int i = 0; i < SCENE_OBJECTS; i++) out[i].mvp = mat4_mul(view_proj, out[i].model);
}

void scene_light(float out[4]) {
  const float x = 0.4f, y = 0.9f, z = 0.6f;
  const float len = sqrtf(x * x + y * y + z * z);
  out[0] = x / len;
  out[1] = y / len;
  out[2] = z / len;
  out[3] = 0.0f;
}
