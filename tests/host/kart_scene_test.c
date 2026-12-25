/* Host test for the tracks' pictures (apps/kart/source/scene.c), which no lane can see: every track fits the vertex
 * buffer, every layer has vertices, and the asphalt is as long as the lap; the ground reaches around the whole track,
 * the kerbs lie on the asphalt along its edges and the finish line across it at point 0; the colours of a track can be
 * told apart, and no two tracks look the same; the small map lies in its square, keeps the track's shape, is the right
 * way up and starts at the finish line. Prints one line per failure and a summary; exits 0 only when every check
 * passes. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../apps/kart/source/scene.c"
#include "../../engine/src/mat4.c"
#include "../../game/kart/src/track.c"

#define CLEAR 0.15f /* the least distance between two colours, each part from 0 to 1 */
#define DOTS 72     /* as in apps/kart/source/main.c */
#define SIZE 112

static int failures, checks;
static const char *on = "";

static void expect(int ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL %s: %s\n", on, what);
  }
}

static float distance(const float a[4], const float b[4]) {
  const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
  return sqrtf(x * x + y * y + z * z);
}

/* The sky and the four layers that lie beside each other, as floats. */
static void colours(int which, float out[5][4]) {
  for (int k = 0; k < 4; k++) out[0][k] = (float)(scene_sky[which] >> (k == 3 ? 24 : 16 - 8 * k) & 0xff) / 255.0f;
  for (int l = SCENE_GROUND; l <= SCENE_KERB_WHITE; l++)
    for (int k = 0; k < 4; k++) out[1 + l][k] = scene_layer_colors[which][l][k];
}

/* Which side of the line from a to b the point (x, z) lies on: twice the triangle's area, with a sign. */
static float side_of(const scene_vertex *a, const scene_vertex *b, float x, float z) {
  return (b->x - a->x) * (z - a->z) - (b->z - a->z) * (x - a->x);
}

/* Whether (x, z) lies in one of the layer's triangles. */
static int covered(const scene_vertex *v, scene_range layer, float x, float z) {
  for (int i = layer.first; i + 2 < layer.first + layer.count; i += 3) {
    const float a = side_of(&v[i], &v[i + 1], x, z), b = side_of(&v[i + 1], &v[i + 2], x, z), c = side_of(&v[i + 2], &v[i], x, z);
    if ((a >= -0.01f && b >= -0.01f && c >= -0.01f) || (a <= 0.01f && b <= 0.01f && c <= 0.01f)) return 1;
  }
  return 0;
}

/* The distance from (x, z) to the centre line. */
static float off_centre(const struct track *t, float x, float z) {
  float least = 1e9f;
  for (int i = 0; i < TRACK_POINTS; i++) {
    const int j = (i + 1) % TRACK_POINTS;
    const float ax = (float)t->px[i] / 65536.0f, az = (float)t->pz[i] / 65536.0f;
    const float dx = (float)t->px[j] / 65536.0f - ax, dz = (float)t->pz[j] / 65536.0f - az;
    float f = ((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz);
    f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
    const float d = hypotf(x - ax - dx * f, z - az - dz * f);
    if (d < least) least = d;
  }
  return least;
}

/* The ground, the kerbs and the finish line are where they belong. */
static void places(const struct track *t, const scene_vertex *v, const scene_range ranges[SCENE_LAYERS]) {
  const float hw = (float)t->half_width / 65536.0f;
  const float x0 = (float)t->min_x / 65536.0f, x1 = (float)t->max_x / 65536.0f;
  const float z0 = (float)t->min_z / 65536.0f, z1 = (float)t->max_z / 65536.0f;
  const scene_range ground = ranges[SCENE_GROUND];
  expect(covered(v, ground, x0, z0) && covered(v, ground, x1, z0) && covered(v, ground, x1, z1) && covered(v, ground, x0, z1) &&
             covered(v, ground, (x0 + x1) / 2.0f, (z0 + z1) / 2.0f),
         "the ground reaches every corner of the track's world");

  int on_asphalt = 1, at_edge = 1;
  for (int i = ranges[SCENE_KERB_RED].first; i < ranges[SCENE_KERB_WHITE].first + ranges[SCENE_KERB_WHITE].count; i++) {
    at_edge &= off_centre(t, v[i].x, v[i].z) >= hw - 1.0f;
    if (i % 3 == 0) /* every layer starts at a multiple of 3 */
      on_asphalt &= covered(v, ranges[SCENE_ASPHALT], (v[i].x + v[i + 1].x + v[i + 2].x) / 3.0f, (v[i].z + v[i + 1].z + v[i + 2].z) / 3.0f);
  }
  expect(on_asphalt, "the kerbs lie on the asphalt");
  expect(at_edge, "the kerbs lie along its edges");

  int at_start = 1;
  const float dx = (float)t->dirx[0] / 65536.0f, dz = (float)t->dirz[0] / 65536.0f;
  for (int i = ranges[SCENE_FINISH_WHITE].first; i < ranges[SCENE_FINISH_BLACK].first + ranges[SCENE_FINISH_BLACK].count; i++) {
    const float x = v[i].x - (float)t->px[0] / 65536.0f, z = v[i].z - (float)t->pz[0] / 65536.0f;
    at_start &= fabsf(x * dx + z * dz) <= 1.01f && fabsf(z * dx - x * dz) <= hw + 0.01f;
  }
  expect(at_start, "the finish line lies across the track at point 0");
}

static void vertices(const struct track *t) {
  static scene_vertex v[SCENE_TRACK_VERTICES];
  scene_range ranges[SCENE_LAYERS];
  const int n = scene_build_track(t, v, SCENE_TRACK_VERTICES, ranges);
  expect(n > 0, "the track fits its buffer");
  expect(scene_build_track(t, v, n - 1, ranges) == -1, "and is refused by a smaller one");
  int next = 0, full = 1, flat = 1;
  for (int l = 0; l < SCENE_LAYERS; l++) {
    full &= ranges[l].first == next && ranges[l].count > 0 && ranges[l].count % 3 == 0;
    next = ranges[l].first + ranges[l].count;
  }
  expect(full && next == n, "every layer has triangles, one layer after the other");
  for (int i = 0; i < n; i++) flat &= v[i].y == 0.0f && v[i].ny == 1.0f;
  expect(flat, "everything lies on the ground");
  float area = 0.0f;
  for (int i = ranges[SCENE_ASPHALT].first; i + 2 < ranges[SCENE_ASPHALT].first + ranges[SCENE_ASPHALT].count; i += 3)
    area += fabsf((v[i + 1].x - v[i].x) * (v[i + 2].z - v[i].z) - (v[i + 1].z - v[i].z) * (v[i + 2].x - v[i].x)) / 2.0f;
  expect(fabsf(area / ((float)t->length / 65536.0f * TRACK_WIDTH) - 1.0f) < 0.01f, "the asphalt covers the lap, and no part of it twice");
  places(t, v, ranges);
}

static void map(const struct track *t, const char *name) {
  int inside = 1, x0 = SIZE, x1 = -1, y0 = SIZE, y1 = -1;
  on = name;
  for (int i = 0; i < DOTS; i++) {
    int x, y;
    scene_map_dot(t, i, DOTS, SIZE, &x, &y);
    inside &= x >= 0 && x < SIZE && y >= 0 && y < SIZE;
    if (x < x0) x0 = x;
    if (x > x1) x1 = x;
    if (y < y0) y0 = y;
    if (y > y1) y1 = y;
  }
  expect(inside, "every dot of the map is in its square");
  const float w = (float)(t->max_x - t->min_x) / 65536.0f - 2 * TRACK_WORLD_MARGIN;
  const float h = (float)(t->max_z - t->min_z) / 65536.0f - 2 * TRACK_WORLD_MARGIN;
  const float longer = w > h ? w : h;
  expect(fabsf((float)(x1 - x0) - w * SIZE / longer) <= 4.0f && fabsf((float)(y1 - y0) - h * SIZE / longer) <= 4.0f,
         "the map fills the longer side and keeps the shape");
  expect(abs(x0 + x1 + 1 - SIZE) <= 4 && abs(y0 + y1 + 1 - SIZE) <= 4, "the map is in the middle");
  int x, y;
  scene_map_dot(t, 0, DOTS, SIZE, &x, &y);
  const float from_x = ((float)t->px[0] - ((float)t->min_x + (float)t->max_x) / 2.0f) / 65536.0f;
  const float from_z = ((float)t->pz[0] - ((float)t->min_z + (float)t->max_z) / 2.0f) / 65536.0f;
  const float middle = (float)(SIZE - 1) / 2.0f, scale = (float)(SIZE - 1) / longer;
  expect(fabsf((float)x - middle - from_x * scale) <= 1.0f && fabsf((float)y - middle - from_z * scale) <= 1.0f,
         "dot 0 is on the finish line, with z down");
}

/* t turned by a quarter: a tall track from a wide one. */
static struct track quarter_turn(const struct track *t) {
  struct track r = *t;
  for (int i = 0; i < TRACK_POINTS; i++) {
    r.px[i] = -t->pz[i];
    r.pz[i] = t->px[i];
    r.dirx[i] = -t->dirz[i];
    r.dirz[i] = t->dirx[i];
  }
  r.min_x = -t->max_z;
  r.max_x = -t->min_z;
  r.min_z = t->min_x;
  r.max_z = t->max_x;
  return r;
}

int main(void) {
  float all[TRACKS][5][4];
  for (int i = 0; i < TRACKS; i++) {
    static struct track t;
    on = track_names[i];
    expect(track_init(&t, i) == 0, "track_init");
    expect(strlen(track_names[i]) <= 13, "the name fits its line in the select");
    vertices(&t);
    colours(i, all[i]);
    int solid = 1, apart = 1, other = 1;
    for (int l = 0; l < SCENE_LAYERS; l++) solid &= scene_layer_colors[i][l][3] == 1.0f;
    expect(solid && all[i][0][3] == 1.0f, "no layer is see-through or left empty");
    for (int a = 0; a < 5; a++)
      for (int b = a + 1; b < 5; b++) apart &= distance(all[i][a], all[i][b]) >= CLEAR;
    expect(apart, "sky, ground, asphalt and kerbs can be told apart");
    expect(distance(scene_layer_colors[i][SCENE_FINISH_WHITE], scene_layer_colors[i][SCENE_FINISH_BLACK]) > 1.0f, "the finish line is chequered");
    for (int j = 0; j < i; j++) other &= distance(all[i][0], all[j][0]) >= CLEAR && distance(all[i][1], all[j][1]) >= CLEAR;
    expect(other, "another sky and ground than every other track");

    map(&t, track_names[i]);
    const struct track tall = quarter_turn(&t);
    map(&tall, "a tall track");
  }
  printf("kart_scene: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
