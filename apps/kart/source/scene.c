/* Kart Racer's picture; see scene.h. Plain C (no PS3 headers), floats for drawing only. */
#include "scene.h"

#include <math.h>

#define KERB_WIDTH 0.9f   /* units, inside each edge of the asphalt */
#define KERB_STRIPE 2.0f  /* units along the track per stripe */
#define FINISH_SQUARE 1.0f
#define GROUND_MARGIN 120.0f /* the ground reaches this far past the world rectangle */

#define CAMERA_BACK 7.0f
#define CAMERA_HEIGHT 3.0f
#define CAMERA_AHEAD 4.0f
#define CAMERA_LOOK_HEIGHT 0.8f
#define FOVY (60.0f * 3.14159265358979323846f / 180.0f)
#define Z_NEAR 0.5f
#define Z_FAR 500.0f

const float scene_layer_colors[SCENE_LAYERS][4] = {
    {0.30f, 0.58f, 0.24f, 1.0f}, /* grass */
    {0.36f, 0.36f, 0.39f, 1.0f}, /* asphalt */
    {0.86f, 0.16f, 0.12f, 1.0f}, /* kerb red */
    {0.95f, 0.95f, 0.95f, 1.0f}, /* kerb white */
    {0.98f, 0.98f, 0.98f, 1.0f}, /* finish white */
    {0.06f, 0.06f, 0.07f, 1.0f}, /* finish black */
};

const float scene_kart_colors[4][4] = {
    {0.92f, 0.16f, 0.14f, 1.0f}, /* red */
    {0.18f, 0.40f, 0.96f, 1.0f}, /* blue */
    {0.98f, 0.86f, 0.14f, 1.0f}, /* yellow */
    {0.10f, 0.88f, 0.50f, 1.0f}, /* green, brighter and bluer than the grass */
};

const float scene_kart_top_colors[4][4] = {
    {0.48f, 0.08f, 0.07f, 1.0f},
    {0.09f, 0.20f, 0.50f, 1.0f},
    {0.52f, 0.44f, 0.06f, 1.0f},
    {0.04f, 0.42f, 0.24f, 1.0f},
};

static float q(int32_t v) {
  return (float)v / 65536.0f;
}

static void put(scene_vertex *v, float x, float y, float z, float nx, float ny, float nz) {
  v->x = x;
  v->y = y;
  v->z = z;
  v->nx = nx;
  v->ny = ny;
  v->nz = nz;
}

/* A flat quad on the ground (y 0, normal up) with corners a, b, c, d in order around it: 6 vertices. */
static void flat_quad(scene_vertex *v, const float a[2], const float b[2], const float c[2], const float d[2]) {
  put(&v[0], a[0], 0.0f, a[1], 0.0f, 1.0f, 0.0f);
  put(&v[1], b[0], 0.0f, b[1], 0.0f, 1.0f, 0.0f);
  put(&v[2], c[0], 0.0f, c[1], 0.0f, 1.0f, 0.0f);
  put(&v[3], a[0], 0.0f, a[1], 0.0f, 1.0f, 0.0f);
  put(&v[4], c[0], 0.0f, c[1], 0.0f, 1.0f, 0.0f);
  put(&v[5], d[0], 0.0f, d[1], 0.0f, 1.0f, 0.0f);
}

/* The centre line in floats, and at each point the mitred direction to the right: an offset of o units to the right
 * at point i is p[i] + side[i] * o, so the edges of neighbouring segments meet. */
static float px[TRACK_POINTS], pz[TRACK_POINTS], sidex[TRACK_POINTS], sidez[TRACK_POINTS];

static void centre_line(const struct track *t) {
  for (int i = 0; i < TRACK_POINTS; i++) {
    px[i] = q(t->px[i]);
    pz[i] = q(t->pz[i]);
  }
  for (int i = 0; i < TRACK_POINTS; i++) {
    const int prev = (i + TRACK_POINTS - 1) % TRACK_POINTS;
    /* Right of a direction (dx, dz) is (-dz, dx). */
    const float r0x = -q(t->dirz[prev]), r0z = q(t->dirx[prev]);
    const float r1x = -q(t->dirz[i]), r1z = q(t->dirx[i]);
    float mx = r0x + r1x, mz = r0z + r1z;
    const float m = sqrtf(mx * mx + mz * mz);
    mx /= m;
    mz /= m;
    const float scale = 1.0f / (mx * r1x + mz * r1z);
    sidex[i] = mx * scale;
    sidez[i] = mz * scale;
  }
}

/* The point offset o units right of the centre line, a fraction f of the way along segment i. */
static void edge(int i, float f, float o, float out[2]) {
  const int j = (i + 1) % TRACK_POINTS;
  const float ax = px[i] + sidex[i] * o, az = pz[i] + sidez[i] * o;
  const float bx = px[j] + sidex[j] * o, bz = pz[j] + sidez[j] * o;
  out[0] = ax + (bx - ax) * f;
  out[1] = az + (bz - az) * f;
}

int scene_build_track(const struct track *t, scene_vertex *out, int max, scene_range ranges[SCENE_LAYERS]) {
  const float hw = q(t->half_width);
  int n = 0;
  centre_line(t);

  /* The quads each layer needs, to check the room first. */
  int stripes = 0;
  for (int i = 0; i < TRACK_POINTS; i++) {
    int s = (int)(q(t->len[i]) / KERB_STRIPE + 0.5f);
    stripes += s < 1 ? 1 : s;
  }
  const int across = (int)(2.0f * hw / FINISH_SQUARE + 0.5f);
  if (6 * (1 + TRACK_POINTS + 2 * stripes + 2 * across) > max) return -1;

  /* Ground. */
  ranges[SCENE_GROUND].first = n;
  {
    const float x0 = q(t->min_x) - GROUND_MARGIN, x1 = q(t->max_x) + GROUND_MARGIN;
    const float z0 = q(t->min_z) - GROUND_MARGIN, z1 = q(t->max_z) + GROUND_MARGIN;
    const float a[2] = {x0, z0}, b[2] = {x1, z0}, c[2] = {x1, z1}, d[2] = {x0, z1};
    flat_quad(out + n, a, b, c, d);
    n += 6;
  }
  ranges[SCENE_GROUND].count = n - ranges[SCENE_GROUND].first;

  /* Asphalt: one quad per segment between the mitred edges. */
  ranges[SCENE_ASPHALT].first = n;
  for (int i = 0; i < TRACK_POINTS; i++) {
    float a[2], b[2], c[2], d[2];
    edge(i, 0.0f, -hw, a);
    edge(i, 1.0f, -hw, b);
    edge(i, 1.0f, hw, c);
    edge(i, 0.0f, hw, d);
    flat_quad(out + n, a, b, c, d);
    n += 6;
  }
  ranges[SCENE_ASPHALT].count = n - ranges[SCENE_ASPHALT].first;

  /* Kerbs: stripes about KERB_STRIPE long inside both edges, red and white in turn all the way round. */
  for (int colour = 0; colour < 2; colour++) {
    const int layer = colour == 0 ? SCENE_KERB_RED : SCENE_KERB_WHITE;
    ranges[layer].first = n;
    int k = 0;
    for (int i = 0; i < TRACK_POINTS; i++) {
      int s = (int)(q(t->len[i]) / KERB_STRIPE + 0.5f);
      if (s < 1) s = 1;
      for (int j = 0; j < s; j++, k++) {
        if (k % 2 != colour) continue;
        const float f0 = (float)j / (float)s, f1 = (float)(j + 1) / (float)s;
        for (int sign = -1; sign <= 1; sign += 2) {
          float a[2], b[2], c[2], d[2];
          edge(i, f0, sign * hw, a);
          edge(i, f1, sign * hw, b);
          edge(i, f1, sign * (hw - KERB_WIDTH), c);
          edge(i, f0, sign * (hw - KERB_WIDTH), d);
          flat_quad(out + n, a, b, c, d);
          n += 6;
        }
      }
    }
    ranges[layer].count = n - ranges[layer].first;
  }

  /* The finish line at point 0: two rows of squares across the track, chequered. */
  const float dx = q(t->dirx[0]), dz = q(t->dirz[0]), rx = -dz, rz = dx;
  const float size = 2.0f * hw / (float)across;
  for (int colour = 0; colour < 2; colour++) {
    const int layer = colour == 0 ? SCENE_FINISH_WHITE : SCENE_FINISH_BLACK;
    ranges[layer].first = n;
    for (int row = 0; row < 2; row++)
      for (int col = 0; col < across; col++) {
        if ((row + col) % 2 != colour) continue;
        const float u0 = (float)(row - 1) * FINISH_SQUARE, u1 = u0 + FINISH_SQUARE;
        const float v0 = -hw + (float)col * size, v1 = v0 + size;
        const float a[2] = {px[0] + dx * u0 + rx * v0, pz[0] + dz * u0 + rz * v0};
        const float b[2] = {px[0] + dx * u1 + rx * v0, pz[0] + dz * u1 + rz * v0};
        const float c[2] = {px[0] + dx * u1 + rx * v1, pz[0] + dz * u1 + rz * v1};
        const float d[2] = {px[0] + dx * u0 + rx * v1, pz[0] + dz * u0 + rz * v1};
        flat_quad(out + n, a, b, c, d);
        n += 6;
      }
    ranges[layer].count = n - ranges[layer].first;
  }
  return n;
}

/* An axis-aligned box: 6 faces of 2 triangles, each face with its own normal. */
static void box(scene_vertex *v, float x0, float x1, float y0, float y1, float z0, float z1) {
  /* Each face: 4 corners in order around it, and its normal. */
  const float faces[6][4][3] = {
      {{x1, y0, z0}, {x1, y1, z0}, {x1, y1, z1}, {x1, y0, z1}}, /* +x */
      {{x0, y0, z1}, {x0, y1, z1}, {x0, y1, z0}, {x0, y0, z0}}, /* -x */
      {{x0, y1, z0}, {x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}}, /* +y */
      {{x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}}, /* -y */
      {{x0, y0, z1}, {x1, y0, z1}, {x1, y1, z1}, {x0, y1, z1}}, /* +z */
      {{x1, y0, z0}, {x0, y0, z0}, {x0, y1, z0}, {x1, y1, z0}}, /* -z */
  };
  static const float normals[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  static const int order[6] = {0, 1, 2, 0, 2, 3};
  for (int f = 0; f < 6; f++)
    for (int k = 0; k < 6; k++) {
      const float *c = faces[f][order[k]];
      put(&v[f * 6 + k], c[0], c[1], c[2], normals[f][0], normals[f][1], normals[f][2]);
    }
}

void scene_kart_body(scene_vertex out[SCENE_BOX_VERTICES]) {
  box(out, -1.0f, 1.0f, 0.15f, 0.65f, -0.6f, 0.6f);
}

void scene_kart_top(scene_vertex out[SCENE_BOX_VERTICES]) {
  box(out, -0.7f, 0.25f, 0.65f, 1.05f, -0.42f, 0.42f);
}

mat4 scene_kart_model(float x, float z, float heading) {
  /* mat4_rotate_y(a) turns +x towards -z; the race's heading turns +x towards +z, so the angle is negated. */
  return mat4_mul(mat4_translate(x, 0.0f, z), mat4_rotate_y(-heading));
}

mat4 scene_camera(float x, float z, float heading, float aspect) {
  const float fx = cosf(heading), fz = sinf(heading);
  const float eye[3] = {x - fx * CAMERA_BACK, CAMERA_HEIGHT, z - fz * CAMERA_BACK};
  const float target[3] = {x + fx * CAMERA_AHEAD, CAMERA_LOOK_HEIGHT, z + fz * CAMERA_AHEAD};
  static const float up[3] = {0.0f, 1.0f, 0.0f};
  return mat4_mul(mat4_perspective(FOVY, aspect, Z_NEAR, Z_FAR), mat4_look_at(eye, target, up));
}

void scene_light(float out[4]) {
  const float x = 0.35f, y = 0.9f, z = 0.25f;
  const float len = sqrtf(x * x + y * y + z * z);
  out[0] = x / len;
  out[1] = y / len;
  out[2] = z / len;
  out[3] = 0.0f;
}
