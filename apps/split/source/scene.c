/* The fixed scene of Split-Screen; see scene.h. Plain C (no PS3 headers). */
#include "scene.h"

#include <math.h>

#define DEG (3.14159265358979323846f / 180.0f) /* spelled out: M_PI is not standard C */

#define RING_RADIUS 6.0f
#define EYE_RADIUS 9.0f
#define EYE_HEIGHT 2.5f
#define FOVY_DEG 55.0f
#define Z_NEAR 0.5f
#define Z_FAR 40.0f

/* Base colours, 0 to 255 per channel: ring objects 0 to 15, then the centre cube. Any two differ by more than 40 in
 * at least one channel (tools/split-reference.py checks it), well over the reference check's tolerance. */
static const unsigned char COLORS[SCENE_OBJECTS][3] = {
    {230, 60, 60},  {240, 150, 40}, {230, 220, 60}, {150, 220, 50}, {60, 200, 80},   {50, 210, 170},
    {60, 200, 230}, {70, 130, 240}, {110, 80, 230}, {170, 80, 230}, {230, 80, 200},  {240, 120, 150},
    {160, 100, 60}, {120, 150, 120}, {200, 170, 130}, {130, 130, 200}, {235, 235, 235},
};

void scene_build(scene_object out[SCENE_OBJECTS]) {
  for (int i = 0; i < SCENE_OBJECTS; i++) {
    if (i < SCENE_RING) {
      const float a = 22.5f * (float)i * DEG;
      out[i].mesh = i % 2 == 0 ? SCENE_MESH_CUBE : SCENE_MESH_PYRAMID;
      out[i].model = mat4_translate(RING_RADIUS * sinf(a), 0.0f, RING_RADIUS * cosf(a));
    } else {
      out[i].mesh = SCENE_MESH_CUBE;
      out[i].model = mat4_identity();
    }
    for (int c = 0; c < 3; c++) out[i].color[c] = (float)COLORS[i][c] / 255.0f;
    out[i].color[3] = 1.0f;
  }
}

mat4 scene_camera(int player, float aspect) {
  const float a = 90.0f * (float)player * DEG;
  const float eye[3] = {EYE_RADIUS * sinf(a), EYE_HEIGHT, EYE_RADIUS * cosf(a)};
  static const float target[3] = {0.0f, 0.0f, 0.0f}, up[3] = {0.0f, 1.0f, 0.0f};
  return mat4_mul(mat4_perspective(FOVY_DEG * DEG, aspect, Z_NEAR, Z_FAR), mat4_look_at(eye, target, up));
}

void scene_light(float out[4]) {
  const float x = 0.4f, y = 0.9f, z = 0.6f;
  const float len = sqrtf(x * x + y * y + z * z);
  out[0] = x / len;
  out[1] = y / len;
  out[2] = z / len;
  out[3] = 0.0f;
}
