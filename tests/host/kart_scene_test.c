/* Host test for the tracks' pictures (apps/kart/source/scene.c), which no lane can see: every track fits the vertex
 * buffer, every layer has vertices, and the asphalt is as long as the lap; the colours of a track can be told apart,
 * and no two tracks look the same; the small map lies in its square, keeps the track's shape and starts at the finish
 * line. Prints one line per failure and a summary; exits 0 only when every check passes. */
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
    int x, y;
    scene_map_dot(&t, 0, DOTS, SIZE, &x, &y);
    const float w = (float)(t.max_x - t.min_x) / 65536.0f - 2 * TRACK_WORLD_MARGIN;
    const float left = (float)(t.px[0] - t.min_x) / 65536.0f - TRACK_WORLD_MARGIN;
    expect(fabsf((float)x - left / w * (SIZE - 1)) <= 1.0f, "dot 0 is on the finish line"); /* every track so far is wider than tall */
    const struct track tall = quarter_turn(&t);
    map(&tall, "a tall track");
  }
  printf("kart_scene: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
