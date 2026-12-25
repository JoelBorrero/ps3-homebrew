/* Host test for the things beside the road (apps/kart/source/props.c), whose picture no lane can see. It judges the
 * triangles that were built, not the rules that placed them:
 *   vertices, objects and the lap have their limits, and nothing is written past an end;
 *   near objects stand on the ground, inside their circles, apart from each other and away from every part of the road;
 *   none of their triangles crosses a line from a chase camera to the next PROPS_SIGHT units of road;
 *   before every sharp bend a board is seen whose arrows point the right way, and lamps light the road;
 *   landmarks and the skyline are out of reach and not cut off, and a landmark is nearly always in view;
 *   an object is left out of a view only between the camera and its kart, and everything else is drawn once;
 *   the boards' yellow can be told from everything flat.
 * Prints the two lines that the replay build prints too (tests/ps3-emulator/kart_frames.expected; the ticket's checks.sh
 * compares them), so the PS3 has the same objects in the same places, and a line for each failure. No randomness, no clock. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../apps/kart/source/scene.c"
/* scene.c and props.c are two files of the program, each with names of its own. */
#include "../../apps/kart/source/props.c"
#include "../../engine/src/mat4.c"
#include "../../game/kart/src/track.c"

#define CLEAR 0.15f /* as in kart_scene_test.c */
#define ROAD_CLEAR 9.4f
#define HALF_VIEW 0.98f /* the tangent of half a quadrant's width of view is 1.02 */

static int failures;
static const char *on = "";

static struct track t;
static prop_vertex v[PROPS_VERTICES + 1];
static struct prop list[PROPS_MAX + 1];
static int n;
static float length;

static void expect(int ok, const char *what) {
  if (ok) return;
  failures++;
  printf("FAIL %s: %s\n", on, what);
}

static int is_near(const struct prop *p) { return p->kind < PROP_LANDMARK; }
static int color_of(const prop_vertex *p) { return (int)(p->u * PROPS_COLORS); }

/* The point d along the lap, side to the right, and the direction of the road there. */
static void on_road(float d, float side, float out[2]) {
  int32_t x, z;
  track_point_at(&t, (int32_t)(d * 65536.0f), (int32_t)(side * 65536.0f), &x, &z);
  out[0] = (float)x / 65536.0f;
  out[1] = (float)z / 65536.0f;
}

static void direction(float from, float to, float out[2]) {
  float a[2], b[2];
  on_road(from, 0.0f, a);
  on_road(to, 0.0f, b);
  const float len = hypotf(b[0] - a[0], b[1] - a[1]);
  out[0] = (b[0] - a[0]) / len;
  out[1] = (b[1] - a[1]) / len;
}

/* The distance from (x, z) to the centre line. */
static float off_centre(float x, float z) {
  float least = 1e9f;
  for (int i = 0; i < TRACK_POINTS; i++) {
    const int j = (i + 1) % TRACK_POINTS;
    const float ax = (float)t.px[i] / 65536.0f, az = (float)t.pz[i] / 65536.0f;
    const float dx = (float)t.px[j] / 65536.0f - ax, dz = (float)t.pz[j] / 65536.0f - az;
    float f = ((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz);
    f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
    least = fminf(least, hypotf(x - ax - dx * f, z - az - dz * f));
  }
  return least;
}

static void limits(int which) {
  const int all = props_build(&t, which, v, PROPS_VERTICES, list, PROPS_MAX, &n);
  expect(all > 0, "the track's objects fit");
  if (all <= 0) return;
  const int objects = n;
  memset(&v[all - 1], 0x5a, sizeof v[0]);
  const prop_vertex vertex_mark = v[all - 1];
  expect(props_build(&t, which, v, all - 1, list, PROPS_MAX, &n) == -1, "a buffer one vertex smaller is refused");
  expect(memcmp(&v[all - 1], &vertex_mark, sizeof vertex_mark) == 0, "no vertex is written past the buffer's end");
  memset(&list[objects - 1], 0x5a, sizeof list[0]);
  const struct prop object_mark = list[objects - 1];
  expect(props_build(&t, which, v, PROPS_VERTICES, list, objects - 1, &n) == -1, "a list one object shorter is refused");
  expect(memcmp(&list[objects - 1], &object_mark, sizeof object_mark) == 0, "no object is written past the list's end");
  struct track longer = t;
  longer.length = KART_Q(PROPS_LAP) + 1;
  memset(&v[0], 0x5a, sizeof v[0]);
  expect(props_build(&longer, which, v, PROPS_VERTICES, list, PROPS_MAX, &n) == -1 && memcmp(&v[0], &vertex_mark, sizeof v[0]) == 0,
         "a longer lap than PROPS_LAP is refused before anything is built"); /* it could also be too full, which is another -1 */
}

static void places(void) {
  const float x0 = (float)t.min_x / 65536.0f, x1 = (float)t.max_x / 65536.0f;
  const float z0 = (float)t.min_z / 65536.0f, z1 = (float)t.max_z / 65536.0f;
  int next = 0, ground = 1, clear = 1, inside = 1, apart = 1, outside = 1, seen = 1, unit = 1, first_near = 1;
  int near_ones = 0, lamps_wrong = 0;
  for (int o = 0; o < n; o++) {
    const struct prop *p = &list[o];
    float lowest = 1e9f, light_x = 0.0f, light_z = 0.0f;
    int lights = 0;
    expect(p->first == next && p->count > 0 && p->count % 3 == 0, "one object after the other, of whole triangles");
    next = p->first + p->count;
    first_near &= !is_near(p) || o == near_ones;
    near_ones += is_near(p);
    for (int i = p->first; i < next; i++) {
      const prop_vertex *a = &v[i];
      lowest = fminf(lowest, a->y);
      unit &= fabsf(a->nx * a->nx + a->ny * a->ny + a->nz * a->nz - 1.0f) < 0.001f && a->u > 0.0f && a->u < 1.0f;
      if (is_near(p)) {
        clear &= off_centre(a->x, a->z) >= ROAD_CLEAR;
        inside &= hypotf(a->x - p->x, a->z - p->z) <= p->r + 0.15f && a->y <= p->h + 0.15f;
        if (p->kind == PROP_LAMP && color_of(a) == PROPS_LIGHT) {
          light_x += a->x;
          light_z += a->z;
          lights++;
        }
      } else {
        outside &= fmaxf(fmaxf(x0 - a->x, a->x - x1), fmaxf(z0 - a->z, a->z - z1)) > CAMERA_BACK + 1.0f;
        for (int k = 0; k < 4; k++) /* a camera behind a kart in a corner of the world */
          seen &= hypotf((k & 1 ? x1 + CAMERA_BACK : x0 - CAMERA_BACK) - a->x, (k & 2 ? z1 + CAMERA_BACK : z0 - CAMERA_BACK) - a->z) < Z_FAR;
      }
    }
    if (p->kind == PROP_LAMP)
      lamps_wrong += lights == 0 || off_centre(light_x / (float)lights, light_z / (float)lights) > off_centre(p->x, p->z) - 1.0f;
    /* A balloon may hang in the air, but the ground does not hide what is below it. */
    ground &= p->kind == PROP_LANDMARK ? lowest >= 0.0f : fabsf(lowest) < 0.001f;
    for (int i = 0; i < o; i++)
      apart &= !is_near(p) || !is_near(&list[i]) || hypotf(p->x - list[i].x, p->z - list[i].z) >= p->r + list[i].r;
  }
  expect(near_ones >= 40, "at least 40 near objects");
  expect(first_near, "near objects come first, so that the RSX skips what they hide");
  expect(ground, "every object stands on the ground, and nothing goes below it");
  expect(clear, "near objects are 9.4 units or more from the centre line of every part of the road");
  expect(inside, "near objects are inside their circles and heights");
  expect(apart, "no two near objects are in one place");
  expect(lamps_wrong == 0, "every lamp has its light over the road's side of its pole");
  expect(outside, "landmarks and skyline are out of every camera's reach");
  expect(seen, "nothing is beyond the far plane");
  expect(unit, "normals have length 1, and every vertex a colour of the palette");
}

/* Whether the line from e along d, up to its end, goes through the triangle at a. */
static int crosses(const prop_vertex *a, const float e[3], const float d[3]) {
  const float p[3] = {a[1].x - a[0].x, a[1].y - a[0].y, a[1].z - a[0].z};
  const float q3[3] = {a[2].x - a[0].x, a[2].y - a[0].y, a[2].z - a[0].z};
  const float c[3] = {d[1] * q3[2] - d[2] * q3[1], d[2] * q3[0] - d[0] * q3[2], d[0] * q3[1] - d[1] * q3[0]};
  const float det = p[0] * c[0] + p[1] * c[1] + p[2] * c[2];
  if (fabsf(det) < 1e-9f) return 0;
  const float s[3] = {e[0] - a[0].x, e[1] - a[0].y, e[2] - a[0].z};
  const float b1 = (s[0] * c[0] + s[1] * c[1] + s[2] * c[2]) / det;
  const float k[3] = {s[1] * p[2] - s[2] * p[1], s[2] * p[0] - s[0] * p[2], s[0] * p[1] - s[1] * p[0]};
  const float b2 = (d[0] * k[0] + d[1] * k[1] + d[2] * k[2]) / det;
  const float f = (q3[0] * k[0] + q3[1] * k[1] + q3[2] * k[2]) / det;
  return b1 >= 0.0f && b2 >= 0.0f && b1 + b2 <= 1.0f && f > 0.0f && f < 0.999f;
}

static void sight(void) {
  int hidden = 0;
  for (float d = 0.0f; d < length; d += 3.0f)
    for (int side = -1; side <= 1; side++) {
      float at[2];
      on_road(d - CAMERA_BACK, 6.0f * (float)side, at);
      const float eye[3] = {at[0], CAMERA_HEIGHT, at[1]};
      for (int o = 0; o < n && is_near(&list[o]); o++) {
        const struct prop *p = &list[o];
        const float x = p->x - eye[0], z = p->z - eye[2];
        if (hypotf(x, z) > PROPS_SIGHT + 15.0f) continue;
        for (float ahead = 3.0f; ahead <= PROPS_SIGHT; ahead += 3.0f)
          for (int m = -1; m <= 1; m++) {
            on_road(d + ahead, 6.0f * (float)m, at);
            const float line[3] = {at[0] - eye[0], -eye[1], at[1] - eye[2]};
            const float across = x * line[2] - z * line[0], r = p->r + 0.2f;
            if (across * across > r * r * (line[0] * line[0] + line[2] * line[2])) continue; /* passes the circle */
            int hit = 0;
            for (int i = p->first; i < p->first + p->count && !hit; i += 3) hit = crosses(&v[i], eye, line);
            hidden += hit;
          }
      }
    }
  if (hidden > 0) printf("%d lines of sight are blocked\n", hidden);
  expect(hidden == 0, "nothing hides the next PROPS_SIGHT units of road");
}

/* Which way the arrows of board p point for a driver who looks along dir: above 0 to the right, below 0 to the left. Their
 * tips are at the middle height, their ends above and below. */
static float arrows(const struct prop *p, const float dir[2]) {
  float tips = 0.0f, ends = 0.0f;
  int tips_n = 0, ends_n = 0;
  for (int i = p->first; i < p->first + p->count; i++) {
    if (color_of(&v[i]) != PROPS_ARROW) continue;
    const float right = (v[i].z - p->z) * dir[0] - (v[i].x - p->x) * dir[1];
    if (fabsf(v[i].y - 1.65f) < 0.01f) {
      tips += right;
      tips_n++;
    } else {
      ends += right;
      ends_n++;
    }
  }
  return tips_n == 0 || ends_n == 0 ? 0.0f : tips / (float)tips_n - ends / (float)ends_n;
}

static void bends(void) {
  int sharp = 0, bare = 0;
  for (float d = 0.0f; d < length; d += 5.0f) {
    float a[2], b[2];
    direction(d, d + 0.5f, a);
    direction(d + 30.0f, d + 30.5f, b);
    const float turn = atan2f(a[0] * b[1] - a[1] * b[0], a[0] * b[0] + a[1] * b[1]) * 180.0f / 3.14159265f;
    if (fabsf(turn) < 60.0f) continue;
    float corner = length;
    for (int i = TRACK_POINTS - 1; i > 0; i--)
      if ((float)t.cum[i] / 65536.0f > d) corner = (float)t.cum[i] / 65536.0f;
    int seen = 0;
    for (float before = 10.0f; before <= 40.0f; before += 5.0f) {
      float eye[2], dir[2];
      on_road(corner - before, 0.0f, eye);
      direction(corner - before, corner - before + 0.5f, dir);
      for (int o = 0; o < n; o++) {
        if (list[o].kind != PROP_BOARD) continue;
        const float x = list[o].x - eye[0], z = list[o].z - eye[1];
        const float ahead = x * dir[0] + z * dir[1], right = z * dir[0] - x * dir[1];
        if (ahead < 10.0f || ahead > 75.0f || fabsf(right) > 0.9f * ahead) continue;
        seen |= arrows(&list[o], dir) * (turn > 0.0f ? 1.0f : -1.0f) > 0.2f;
      }
    }
    sharp++;
    bare += !seen;
  }
  expect(sharp > 0 && bare == 0, "before every sharp bend a board is seen that points the right way");
}

/* Whether the middle of a landmark is in a quadrant's view: what stands before it is not asked. HAYFIELD has one in view
 * on 86.6 % of the lap, so there is little room below; nothing here is random. */
static void landmark_in_view(void) {
  int all = 0, none = 0;
  for (float d = 0.0f; d < length; d += 3.0f) {
    float eye[2], dir[2];
    int seen = 0;
    on_road(d - CAMERA_BACK, 0.0f, eye);
    direction(d - CAMERA_BACK, d - CAMERA_BACK + 0.5f, dir);
    for (int o = 0; o < n; o++) {
      if (list[o].kind != PROP_LANDMARK) continue;
      const float x = list[o].x - eye[0], z = list[o].z - eye[1], ahead = x * dir[0] + z * dir[1];
      seen |= ahead > 0.0f && fabsf(z * dir[0] - x * dir[1]) < HALF_VIEW * ahead;
    }
    all++;
    none += !seen;
  }
  expect(none * 100 <= all * 15, "a landmark is in view on 85 % of the lap");
}

/* Whether p is left out for a kart that faces (dx, dz), with p so far ahead of it and to its right. */
static int left_out(const struct prop *p, float ahead, float right, float dx, float dz) {
  return props_in_the_way(p, p->x - ahead * dx + right * dz, p->z - ahead * dz - right * dx, dx, dz);
}

/* The strip from the camera to the kart is 1.1 units wide to either side and past both ends: a little more than the near
 * plane's 1.03. An object whose edge is 0.05 inside it is left out, one 0.05 outside is not. */
static void strip(void) {
  int in = 1, out = 1;
  for (int o = 0; o < n && is_near(&list[o]); o++)
    for (int k = 0; k < 8; k++) {
      const float dx = cosf((float)k * 0.785398f), dz = sinf((float)k * 0.785398f);
      const float inside = list[o].r + 1.05f, outside = list[o].r + 1.15f;
      for (int side = -1; side <= 1; side += 2)
        for (float back = 0.0f; back <= CAMERA_BACK; back += 3.5f) {
          in &= left_out(&list[o], -back, (float)side * inside, dx, dz);
          out &= !left_out(&list[o], -back, (float)side * outside, dx, dz);
        }
      in &= left_out(&list[o], inside, 0.0f, dx, dz) && left_out(&list[o], -CAMERA_BACK - inside, 0.0f, dx, dz);
      out &= !left_out(&list[o], outside, 0.0f, dx, dz) && !left_out(&list[o], -CAMERA_BACK - outside, 0.0f, dx, dz);
    }
  expect(in, "an object whose edge is just inside the strip is left out");
  expect(out, "one whose edge is just outside is not");
}

/* The runs of vertices that main.c draws, for karts at and near every near object. */
static void runs(void) {
  static struct prop_run run[PROPS_MAX];
  static unsigned char drawn[PROPS_VERTICES];
  int right = 1, first = 0, last = 0, neighbours = 0, near_ones = 0;
  while (near_ones < n && is_near(&list[near_ones])) near_ones++;
  for (int o = 0; o < near_ones; o++)
    for (int k = 0; k < 40; k++) {
      const float dx = cosf((float)(k % 8) * 0.785398f), dz = sinf((float)(k % 8) * 0.785398f), off = (float)(k / 8 - 2);
      const float x = list[o].x + 2.6f * off, z = list[o].z + 1.1f * off;
      const int count = props_runs(list, n, x, z, dx, dz, run);
      memset(drawn, 0, sizeof drawn);
      for (int i = 0; i < count; i++) {
        right &= run[i].count > 0 && run[i].first >= 0 && run[i].first + run[i].count <= PROPS_VERTICES;
        for (int j = run[i].first; right && j < run[i].first + run[i].count; j++) drawn[j]++;
      }
      int before = 0;
      for (int i = 0; i < n; i++) {
        const int gone = props_in_the_way(&list[i], x, z, dx, dz);
        for (int j = list[i].first; j < list[i].first + list[i].count; j++) right &= drawn[j] == !gone;
        first += gone && i == 0;
        last += gone && i == near_ones - 1;
        neighbours += gone && before;
        before = gone;
      }
      for (int j = list[n - 1].first + list[n - 1].count; j < PROPS_VERTICES; j++) right &= drawn[j] == 0;
    }
  expect(right, "every vertex is in one run, unless its object is left out");
  expect(first > 0 && last > 0 && neighbours > 0, "the first object, the last near one and two neighbours were left out");
}

static void in_the_way(void) {
  int out = 1, kept = 1, from_road = 0, far_ones = 0;
  for (int o = 0; o < n; o++) {
    const struct prop *p = &list[o];
    for (int k = 0; k < 8; k++) {
      const float dx = cosf((float)k * 0.785398f), dz = sinf((float)k * 0.785398f);
      if (!is_near(p)) {
        far_ones += props_in_the_way(p, p->x, p->z, dx, dz);
        continue;
      }
      for (float back = 0.0f; back <= CAMERA_BACK; back += 3.5f) /* the object is back units behind the kart */
        out &= props_in_the_way(p, p->x + back * dx, p->z + back * dz, dx, dz);
      const float before = p->r + 2.0f, behind = p->r + CAMERA_BACK + 2.0f;
      kept &= !props_in_the_way(p, p->x - before * dx, p->z - before * dz, dx, dz);
      kept &= !props_in_the_way(p, p->x + behind * dx, p->z + behind * dz, dx, dz);
      kept &= !props_in_the_way(p, p->x + 3.5f * dx - before * dz, p->z + 3.5f * dz + before * dx, dx, dz);
    }
  }
  for (float d = 0.0f; d < length; d += 2.0f)
    for (int side = -1; side <= 1; side++) {
      float at[2], dir[2];
      on_road(d, 6.0f * (float)side, at);
      direction(d - 6.0f, d + 6.0f, dir);
      for (int o = 0; o < n; o++) from_road += props_in_the_way(&list[o], at[0], at[1], dir[0], dir[1]);
    }
  expect(out, "an object between the camera and its kart is left out");
  expect(kept && far_ones == 0, "one before the kart, behind the camera, beside them or out of reach is not");
  expect(from_road == 0, "nothing is left out for a kart on the road");
}

static float distance(uint32_t a, const float b[4]) {
  float sum = 0.0f;
  for (int k = 0; k < 3; k++) {
    const float d = (float)(a >> (16 - 8 * k) & 0xff) / 255.0f - b[k];
    sum += d * d;
  }
  return sqrtf(sum);
}

static void colours(int which) {
  const uint32_t yellow = props_palette[which][PROPS_YELLOW], sky = scene_sky[which], arrow = props_palette[which][PROPS_ARROW];
  const float sky_rgb[4] = {(float)(sky >> 16 & 0xff) / 255.0f, (float)(sky >> 8 & 0xff) / 255.0f, (float)(sky & 0xff) / 255.0f, 1.0f};
  int apart = distance(yellow, sky_rgb) >= CLEAR, solid = 1;
  for (int l = SCENE_GROUND; l <= SCENE_KERB_WHITE; l++) apart &= distance(yellow, scene_layer_colors[which][l]) >= CLEAR;
  const float arrow_rgb[4] = {(float)(arrow >> 16 & 0xff) / 255.0f, (float)(arrow >> 8 & 0xff) / 255.0f, (float)(arrow & 0xff) / 255.0f, 1.0f};
  expect(apart, "a board can be told from sky, ground, asphalt and kerbs");
  expect(distance(yellow, arrow_rgb) > 1.0f, "the arrows stand out on it");
  for (int c = 0; c < PROPS_COLORS; c++) solid &= props_palette[which][c] >> 24 == 0xff;
  expect(solid, "no colour of the palette is empty");
}

int main(void) {
  for (int which = 0; which < TRACKS; which++) {
    on = track_names[which];
    expect(track_init(&t, which) == 0, "track_init");
    length = (float)t.length / 65536.0f;
    limits(which);
    const int count = props_build(&t, which, v, PROPS_VERTICES, list, PROPS_MAX, &n);
    if (count <= 0) continue;
    printf("kart: things %d vertices %d places %08x\n", n, count, (unsigned)props_hash(list, n));
    expect(list[n - 1].first + list[n - 1].count == count, "the objects are all the vertices");
    places();
    sight();
    bends();
    landmark_in_view();
    in_the_way();
    strip();
    runs();
    colours(which);
  }
  return failures == 0 ? 0 : 1;
}
