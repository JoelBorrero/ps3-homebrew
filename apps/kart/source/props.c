/* The things beside Kart Racer's roads; see props.h. Plain C (no PS3 headers). Places are chosen with integers in 1/16
 * unit, shapes are made with floats. */
#include "props.h"

#include <math.h>

#include "../../../game/kart/include/kart/fixed.h"

#define TURN (2.0f * 3.14159265358979323846f)

const uint32_t props_palette[TRACKS][PROPS_COLORS] = {
    /* HAYFIELD */
    {0xff6b4a2cu, 0xff2f7a35u, 0xff4a9440u, 0xffe0bc50u, 0xffc49a38u, 0xff8a6440u, 0xfff4f0e6u, 0xffffd21fu, 0xff18181cu,
     0xff6fa08au, 0xff86b49cu, 0xffb8392cu, 0xff5a3a34u, 0xff9aa0a8u, 0xffffffffu, 0xff404048u},
    /* COPPER QUARRY */
    {0xff5a4038u, 0xff8a5236u, 0xffa8683fu, 0xffc98a4au, 0xff3f9a8cu, 0xff7a5a48u, 0xfff4e6ccu, 0xffffd21fu, 0xff18181cu,
     0xff7c4a4cu, 0xff935858u, 0xffc4502cu, 0xff4a3440u, 0xff8c8490u, 0xfffff0b0u, 0xff3a3038u},
};

/* What is being built. */
static prop_vertex *vertices;
static int vertices_n, vertices_max;
static struct prop *props;
static int props_n, props_max;
static int full; /* something did not fit */

static float units(int32_t v) { return (float)v / 65536.0f; }

/* A number from 0 to n - 1 (n at most 65536) out of a and b: the same everywhere, without a pattern to see. */
static uint32_t mix(uint32_t a, uint32_t b, uint32_t n) {
  uint32_t h = a * 0x9e3779b1u + b * 0x85ebca77u;
  h ^= h >> 15;
  h *= 0x2c1b3c6du;
  h ^= h >> 12;
  h *= 0x297a2d39u;
  h ^= h >> 15;
  return (h & 0xffff) * n >> 16;
}

/* The same from 0 to 1, for shapes. */
static float part(uint32_t a, uint32_t b) { return (float)mix(a, b, 65536) / 65536.0f; }

/* ---- Shapes, in a frame of their own: f forwards, y up, r to the right ---- */

static float at_x, at_z, forward_x, forward_z;

/* How far normals are tilted upwards: a face turned from the light would be nearly black. LIFT_FLAT gives a face the
 * brightness of the ground, whichever way it looks. */
#define LIFT 0.6f
#define LIFT_FLAT 6.0f
static float lift = LIFT;

static void frame(float x, float z, float dx, float dz) {
  at_x = x;
  at_z = z;
  forward_x = dx;
  forward_z = dz;
}

static void point(float f, float y, float r, float out[3]) {
  out[0] = at_x + forward_x * f - forward_z * r;
  out[1] = y;
  out[2] = at_z + forward_z * f + forward_x * r;
}

static void vertex(const float p[3], const float n[3], int color) {
  if (vertices_n >= vertices_max) {
    full = 1;
    return;
  }
  prop_vertex *v = &vertices[vertices_n++];
  v->x = p[0];
  v->y = p[1];
  v->z = p[2];
  v->nx = n[0];
  v->ny = n[1];
  v->nz = n[2];
  v->u = ((float)color + 0.5f) / (float)PROPS_COLORS;
  v->v = 0.5f;
}

/* A flat triangle whose normal points away from inner. */
static void triangle(const float a[3], const float b[3], const float c[3], const float inner[3], int color) {
  const float e[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, g[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
  float n[3] = {e[1] * g[2] - e[2] * g[1], e[2] * g[0] - e[0] * g[2], e[0] * g[1] - e[1] * g[0]};
  float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), away = 0.0f;
  if (len < 1e-6f) return;
  for (int k = 0; k < 3; k++) away += n[k] * ((a[k] + b[k] + c[k]) / 3.0f - inner[k]);
  if (away < 0.0f) len = -len;
  for (int k = 0; k < 3; k++) n[k] /= len;
  n[1] += lift;
  len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
  for (int k = 0; k < 3; k++) n[k] /= len;
  vertex(a, n, color);
  vertex(b, n, color);
  vertex(c, n, color);
}

/* Corners in order around it. */
static void quad(const float a[3], const float b[3], const float c[3], const float d[3], const float inner[3], int color) {
  triangle(a, b, c, inner, color);
  triangle(a, c, d, inner, color);
}

/* An upright box; one that stands on the ground has no bottom. */
static void box(float f0, float f1, float y0, float y1, float r0, float r1, int color) {
  static const int faces[6][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}, {2, 3, 7, 6}, {0, 1, 5, 4}};
  float p[8][3], middle[3];
  for (int i = 0; i < 8; i++) point(i & 1 ? f1 : f0, i & 2 ? y1 : y0, i & 4 ? r1 : r0, p[i]);
  point((f0 + f1) / 2.0f, (y0 + y1) / 2.0f, (r0 + r1) / 2.0f, middle);
  for (int i = 0; i < (y0 > 0.0f ? 6 : 5); i++)
    quad(p[faces[i][0]], p[faces[i][1]], p[faces[i][2]], p[faces[i][3]], middle, color);
}

/* An upright cone or cut cone of n sides round (f, r), radius a below and b above, turned by turn radians. top is the
 * colour of its lid, or -1 for none. */
static void cone(float f, float r, float y0, float y1, float a, float b, int n, float turn, int color, int top) {
  float middle[3], lid[3];
  point(f, (y0 + y1) / 2.0f, r, middle);
  point(f, y1, r, lid);
  for (int i = 0; i < n; i++) {
    const float t0 = turn + TURN * (float)i / (float)n, t1 = turn + TURN * (float)(i + 1) / (float)n;
    const float c0 = cosf(t0), s0 = sinf(t0), c1 = cosf(t1), s1 = sinf(t1);
    float p[4][3];
    point(f + a * c0, y0, r + a * s0, p[0]);
    point(f + a * c1, y0, r + a * s1, p[1]);
    point(f + b * c1, y1, r + b * s1, p[2]);
    point(f + b * c0, y1, r + b * s0, p[3]);
    triangle(p[0], p[1], p[2], middle, color);
    if (b > 0.0f) triangle(p[0], p[2], p[3], middle, color);
    if (b > 0.0f && top >= 0) triangle(p[3], p[2], lid, middle, top);
  }
}

/* ---- Near objects; what each needs in width and height is in choose and boards ---- */

static void tree(float s) {
  cone(0.0f, 0.0f, 0.0f, 1.6f * s, 0.35f * s, 0.3f * s, 4, 0.0f, PROPS_TRUNK, -1);
  cone(0.0f, 0.0f, 1.3f * s, 3.9f * s, 1.9f * s, 0.9f * s, 7, 0.3f, PROPS_LEAF, PROPS_LEAF);
  cone(0.0f, 0.0f, 3.3f * s, 6.2f * s, 1.45f * s, 0.0f, 7, 0.7f, PROPS_LEAF_LIGHT, -1);
}

/* A round bale on its side. */
static void bale(void) {
  const float middle_y = 0.8f, half = 0.75f, radius = middle_y / cosf(TURN / 16.0f); /* one of its 8 sides lies flat */
  float middle[3], left[3], right[3];
  point(0.0f, middle_y, 0.0f, middle);
  point(0.0f, middle_y, -half, left);
  point(0.0f, middle_y, half, right);
  for (int i = 0; i < 8; i++) {
    const float t0 = TURN * ((float)i + 0.5f) / 8.0f, t1 = TURN * ((float)i + 1.5f) / 8.0f;
    const float f0 = radius * cosf(t0), y0 = middle_y + radius * sinf(t0);
    const float f1 = radius * cosf(t1), y1 = middle_y + radius * sinf(t1);
    float p[4][3];
    point(f0, y0, -half, p[0]);
    point(f1, y1, -half, p[1]);
    point(f1, y1, half, p[2]);
    point(f0, y0, half, p[3]);
    quad(p[0], p[1], p[2], p[3], middle, PROPS_HAY);
    triangle(p[0], p[1], left, middle, PROPS_HAY_DARK);
    triangle(p[3], p[2], right, middle, PROPS_HAY_DARK);
  }
}

static void fence(void) {
  for (int i = -1; i <= 1; i++) box(3.0f * (float)i - 0.12f, 3.0f * (float)i + 0.12f, 0.0f, 1.1f, -0.12f, 0.12f, PROPS_WOOD);
  box(-3.4f, 3.4f, 0.75f, 0.95f, -0.06f, 0.06f, PROPS_WHITE);
  box(-3.4f, 3.4f, 0.35f, 0.55f, -0.06f, 0.06f, PROPS_WHITE);
}

/* Two uneven rings of 6 points and a tip; another seed gives another rock. */
static void rock(float s, uint32_t seed) {
  float low[6][3], high[6][3], tip[3], middle[3];
  for (uint32_t i = 0; i < 6; i++) {
    const float t0 = TURN * (float)i / 6.0f, t1 = TURN * ((float)i + 0.5f) / 6.0f;
    const float r0 = 1.25f * s * (0.8f + 0.4f * part(seed, i)), r1 = 1.05f * s * (0.8f + 0.4f * part(seed, 6 + i));
    point(r0 * cosf(t0), 0.0f, r0 * sinf(t0), low[i]);
    point(r1 * cosf(t1), 0.75f * s * (0.8f + 0.4f * part(seed, 20 + i)), r1 * sinf(t1), high[i]);
  }
  point(0.2f * s, 1.45f * s, 0.1f * s, tip);
  point(0.0f, 0.5f * s, 0.0f, middle);
  for (int i = 0; i < 6; i++) {
    const int n = (i + 1) % 6;
    triangle(low[i], low[n], high[i], middle, PROPS_LEAF);
    triangle(low[n], high[n], high[i], middle, PROPS_LEAF);
    triangle(high[i], high[n], tip, middle, PROPS_LEAF_LIGHT);
  }
}

static void heap(float s) { cone(0.0f, 0.0f, 0.0f, 1.5f * s, 2.0f * s, 0.25f * s, 8, 0.2f, PROPS_HAY_DARK, PROPS_HAY_DARK); }

/* The light hangs to the right of the pole. */
static void lamp(void) {
  cone(0.0f, 0.0f, 0.0f, 5.6f, 0.16f, 0.12f, 4, 0.0f, PROPS_DARK, -1);
  box(-0.12f, 0.12f, 5.5f, 5.7f, -0.1f, 1.6f, PROPS_DARK);
  lift = LIFT_FLAT;
  box(-0.35f, 0.35f, 5.2f, 5.5f, 1.0f, 1.9f, PROPS_LIGHT);
  lift = LIFT;
}

/* A board seen by a driver who comes along +f, with two arrows to the right (side 1) or to the left (-1). */
static void board(int side) {
  const float s = (float)side, low = 0.8f, high = 2.5f, half = 1.6f, middle_y = 1.65f;
  float ahead[3], behind[3], face[4][3];
  box(-0.05f, 0.1f, 0.0f, 0.9f, -1.25f, -1.0f, PROPS_DARK);
  box(-0.05f, 0.1f, 0.0f, 0.9f, 1.0f, 1.25f, PROPS_DARK);
  point(5.0f, middle_y, 0.0f, ahead);
  point(-5.0f, middle_y, 0.0f, behind);
  lift = LIFT_FLAT;
  for (int back = 0; back < 2; back++) {
    const float f = back ? 0.1f : 0.0f;
    point(f, low, -half, face[0]);
    point(f, low, half, face[1]);
    point(f, high, half, face[2]);
    point(f, high, -half, face[3]);
    quad(face[0], face[1], face[2], face[3], back ? behind : ahead, back ? PROPS_GREY : PROPS_YELLOW);
  }
  for (int arrow = 0; arrow < 2; arrow++)
    for (int half_arrow = 0; half_arrow < 2; half_arrow++) {
      const float r = -0.95f + 1.1f * (float)arrow, y = half_arrow ? 2.3f : 1.0f, f = -0.06f;
      point(f, y, s * r, face[0]);
      point(f, y, s * (r + 0.5f), face[1]);
      point(f, middle_y, s * (r + 1.05f), face[2]);
      point(f, middle_y, s * (r + 0.55f), face[3]);
      quad(face[0], face[1], face[2], face[3], ahead, PROPS_ARROW);
    }
  lift = LIFT;
}

/* ---- Landmarks: the side towards the track is at -f ---- */

static void barn(void) {
  float gable[2][3][3], middle[3];
  box(-9.0f, 9.0f, 0.0f, 9.0f, -7.0f, 7.0f, PROPS_RED);
  box(-9.3f, -9.0f, 0.0f, 6.0f, -2.5f, 2.5f, PROPS_WHITE);
  point(0.0f, 9.0f, 0.0f, middle);
  for (int i = 0; i < 2; i++) {
    const float f = i ? 9.6f : -9.6f;
    point(f, 9.0f, -7.8f, gable[i][0]);
    point(f, 9.0f, 7.8f, gable[i][1]);
    point(f, 15.0f, 0.0f, gable[i][2]);
    triangle(gable[i][0], gable[i][1], gable[i][2], middle, PROPS_WHITE);
  }
  for (int k = 0; k < 2; k++) quad(gable[0][k], gable[1][k], gable[1][2], gable[0][2], middle, PROPS_ROOF);
  cone(0.0f, 13.0f, 0.0f, 17.0f, 3.4f, 3.4f, 8, 0.0f, PROPS_GREY, -1); /* the silo */
  cone(0.0f, 13.0f, 17.0f, 21.0f, 3.6f, 0.0f, 8, 0.0f, PROPS_WHITE, -1);
}

static void windmill(void) {
  const float hub = 18.0f, f = -4.2f;
  float behind[3];
  cone(0.0f, 0.0f, 0.0f, hub, 5.0f, 3.2f, 8, 0.0f, PROPS_WHITE, -1);
  cone(0.0f, 0.0f, hub, 22.0f, 3.8f, 0.0f, 8, 0.0f, PROPS_ROOF, -1);
  point(20.0f, hub, 0.0f, behind);
  lift = 2.0f;
  for (int i = 0; i < 4; i++) {
    const float t = TURN * (float)i / 4.0f + 0.4f, c = cosf(t), s = sinf(t);
    float p[4][3];
    point(f, hub + 2.0f * s - 0.6f * c, 2.0f * c + 0.6f * s, p[0]);
    point(f, hub + 13.0f * s - 1.3f * c, 13.0f * c + 1.3f * s, p[1]);
    point(f, hub + 13.0f * s + 1.3f * c, 13.0f * c - 1.3f * s, p[2]);
    point(f, hub + 2.0f * s + 0.6f * c, 2.0f * c - 0.6f * s, p[3]);
    quad(p[0], p[1], p[2], p[3], behind, PROPS_RED);
  }
  lift = LIFT;
}

static void water_tower(void) {
  for (int i = 0; i < 4; i++) {
    const float f = i & 1 ? 3.2f : -3.2f, r = i & 2 ? 3.2f : -3.2f;
    box(f - 0.5f, f + 0.5f, 0.0f, 15.0f, r - 0.5f, r + 0.5f, PROPS_DARK);
  }
  cone(0.0f, 0.0f, 15.0f, 22.0f, 5.4f, 5.4f, 10, 0.0f, PROPS_GREY, -1);
  cone(0.0f, 0.0f, 22.0f, 26.0f, 5.8f, 0.0f, 10, 0.0f, PROPS_RED, -1);
}

/* It hangs in the air. */
static void balloon(void) {
  cone(0.0f, 0.0f, 24.0f, 31.0f, 1.6f, 7.0f, 10, 0.0f, PROPS_RED, -1);
  cone(0.0f, 0.0f, 31.0f, 37.0f, 7.0f, 7.0f, 10, 0.0f, PROPS_YELLOW, -1);
  cone(0.0f, 0.0f, 37.0f, 42.0f, 7.0f, 0.0f, 10, 0.0f, PROPS_RED, -1);
  box(-1.2f, 1.2f, 20.0f, 22.2f, -1.2f, 1.2f, PROPS_WOOD);
  box(-1.0f, -0.6f, 22.0f, 25.0f, -0.2f, 0.2f, PROPS_WOOD);
  box(0.6f, 1.0f, 22.0f, 25.0f, -0.2f, 0.2f, PROPS_WOOD);
}

static void crane(void) {
  float p[4][3], below[3];
  box(-1.4f, 1.4f, 0.0f, 30.0f, -1.4f, 1.4f, PROPS_YELLOW);
  box(-1.0f, 1.0f, 28.0f, 30.0f, -11.0f, 26.0f, PROPS_YELLOW);
  box(-1.0f, 1.0f, 30.0f, 37.0f, -1.0f, 1.0f, PROPS_YELLOW);
  box(-1.8f, 1.8f, 23.5f, 28.0f, -11.0f, -7.0f, PROPS_DARK);
  box(-1.6f, 1.6f, 24.0f, 28.0f, -1.8f, 2.2f, PROPS_RED);
  box(-0.4f, 0.4f, 14.0f, 28.0f, 20.6f, 21.4f, PROPS_DARK); /* the rope and its load */
  box(-1.2f, 1.2f, 11.0f, 14.0f, 19.6f, 22.4f, PROPS_RED);
  point(0.0f, 37.0f, -0.6f, p[0]); /* the stay */
  point(0.0f, 37.0f, 0.6f, p[1]);
  point(0.0f, 30.0f, 18.6f, p[2]);
  point(0.0f, 30.0f, 17.4f, p[3]);
  point(20.0f, 30.0f, 0.0f, below);
  quad(p[0], p[1], p[2], p[3], below, PROPS_DARK);
}

static void winding_tower(void) {
  const float hub = 26.0f, f = -1.0f;
  float behind[3];
  for (int i = 0; i < 4; i++) {
    const float g = i & 1 ? 3.4f : -3.4f, r = i & 2 ? 3.4f : -3.4f;
    box(g - 0.6f, g + 0.6f, 0.0f, 22.0f, r - 0.6f, r + 0.6f, PROPS_WOOD);
  }
  box(-4.4f, 4.4f, 20.0f, 21.5f, -4.4f, 4.4f, PROPS_WOOD);
  box(-4.0f, 4.0f, 10.0f, 11.2f, -4.0f, 4.0f, PROPS_WOOD);
  point(20.0f, hub, 0.0f, behind);
  lift = 2.0f;
  for (int i = 0; i < 10; i++) { /* the wheel */
    const float t0 = TURN * (float)i / 10.0f, t1 = TURN * (float)(i + 1) / 10.0f;
    float p[4][3];
    point(f, hub + 5.0f * sinf(t0), 5.0f * cosf(t0), p[0]);
    point(f, hub + 5.0f * sinf(t1), 5.0f * cosf(t1), p[1]);
    point(f, hub + 3.4f * sinf(t1), 3.4f * cosf(t1), p[2]);
    point(f, hub + 3.4f * sinf(t0), 3.4f * cosf(t0), p[3]);
    quad(p[0], p[1], p[2], p[3], behind, PROPS_HAY_DARK);
  }
  lift = LIFT;
  box(-1.2f, -0.8f, 25.5f, 26.5f, -4.0f, 4.0f, PROPS_HAY_DARK);
  box(-1.2f, -0.8f, 22.0f, 30.0f, -0.5f, 0.5f, PROPS_HAY_DARK);
}

static void chimney(void) {
  box(-6.0f, 6.0f, 0.0f, 8.0f, -9.0f, 9.0f, PROPS_DARK);
  cone(0.0f, 2.0f, 0.0f, 24.0f, 2.8f, 2.0f, 8, 0.0f, PROPS_RED, -1);
  cone(0.0f, 2.0f, 24.0f, 27.0f, 2.2f, 2.1f, 8, 0.0f, PROPS_WHITE, PROPS_DARK);
  cone(0.0f, 2.0f, 27.0f, 34.0f, 2.0f, 1.9f, 8, 0.0f, PROPS_RED, PROPS_DARK);
}

static void rock_arch(void) {
  cone(0.0f, -9.0f, 0.0f, 20.0f, 6.5f, 4.5f, 6, 0.2f, PROPS_LEAF, PROPS_LEAF_LIGHT);
  cone(0.0f, 10.0f, 0.0f, 18.0f, 5.5f, 4.5f, 6, 0.6f, PROPS_LEAF, PROPS_LEAF_LIGHT);
  box(-3.6f, 3.6f, 16.0f, 23.0f, -13.0f, 14.0f, PROPS_LEAF_LIGHT);
}

/* On the +x, +z, -x and -z side of the world. */
#define LANDMARKS 4
static void (*const landmark_shapes[TRACKS][LANDMARKS])(void) = {
    {barn, windmill, water_tower, balloon},
    {crane, winding_tower, chimney, rock_arch},
};

/* ---- The list ---- */

static void begin(int kind, float x, float z, float r, float h) {
  if (props_n >= props_max) {
    full = 1;
    return;
  }
  props[props_n] = (struct prop){kind, vertices_n, 0, x, z, r, h};
}

static void end(void) {
  if (props_n >= props_max) return;
  props[props_n].count = vertices_n - props[props_n].first;
  props_n++;
}

/* ---- Far things, out of reach of karts (the world rectangle) and cameras (CAMERA_BACK behind them) ---- */

#define LANDMARK_OUT 24.0f /* units outside the world rectangle */
#define SKYLINE_OUT 32.0f
#define SKYLINE_DEPTH 36.0f
#define CORNER_POINTS 3
#define SIDE_POINTS 6
#define RING (4 * (CORNER_POINTS + SIDE_POINTS))

static void landmarks(int which, const float middle[2], const float half[2]) {
  static const float side[LANDMARKS][2] = {{1.0f, 0.0f}, {0.0f, 1.0f}, {-1.0f, 0.0f}, {0.0f, -1.0f}};
  for (int i = 0; i < LANDMARKS; i++) {
    const float x = middle[0] + side[i][0] * (half[0] + LANDMARK_OUT), z = middle[1] + side[i][1] * (half[1] + LANDMARK_OUT);
    frame(x, z, side[i][0], side[i][1]);
    begin(PROP_LANDMARK, x, z, 0.0f, 0.0f);
    landmark_shapes[which][i]();
    end();
  }
}

/* A ring round the world, with rounded corners so that none is too far away: a slope of hills, or the quarry's steps. It
 * also hides the ground's edge. */
static void skyline(int which, const float middle[2], const float half[2]) {
  static const float corner[4][2] = {{1.0f, 1.0f}, {-1.0f, 1.0f}, {-1.0f, -1.0f}, {1.0f, -1.0f}};
  const int steps = which == TRACK_HAYFIELD ? 1 : 3;
  const float below[3] = {middle[0], -1000.0f, middle[1]}; /* every face looks up */
  float foot[RING][2], out[RING][2], height[RING];
  int n = 0;
  for (int c = 0; c < 4; c++) {
    const float *a = corner[c], *b = corner[(c + 1) % 4];
    for (int i = 0; i < CORNER_POINTS + SIDE_POINTS; i++, n++) {
      const int along = i < CORNER_POINTS ? 0 : i - CORNER_POINTS + 1;
      const float f = (float)along / (float)(SIDE_POINTS + 1);
      const float turn = TURN / 4.0f * (float)c + TURN / 8.0f * (float)(i < CORNER_POINTS ? i : CORNER_POINTS - 1);
      for (int k = 0; k < 2; k++) foot[n][k] = middle[k] + half[k] * (a[k] + (b[k] - a[k]) * f);
      out[n][0] = cosf(turn);
      out[n][1] = sinf(turn);
      height[n] = which == TRACK_HAYFIELD ? 9.0f + 13.0f * part(7, (uint32_t)n) : 16.0f + 9.0f * part(9, (uint32_t)n / 2);
    }
  }
  begin(PROP_SKYLINE, middle[0], middle[1], 0.0f, 0.0f);
  lift = 1.0f;
  for (int i = 0; i < RING; i++) {
    const int pair[2] = {i, (i + 1) % RING};
    for (int s = 0; s < steps; s++) {
      const float d0 = SKYLINE_OUT + SKYLINE_DEPTH * (float)s / (float)steps;
      const float d2 = SKYLINE_OUT + SKYLINE_DEPTH * (float)(s + 1) / (float)steps;
      const float d1 = steps == 1 ? d2 : d0 + 3.0f; /* a step is steep, then level */
      float low[2][3], high[2][3], back[2][3];
      for (int k = 0; k < 2; k++) {
        const int p = pair[k];
        const float y0 = height[p] * (float)s / (float)steps, y1 = height[p] * (float)(s + 1) / (float)steps;
        for (int side = 0; side < 2; side++) {
          low[k][2 * side] = foot[p][side] + out[p][side] * d0;
          high[k][2 * side] = foot[p][side] + out[p][side] * d1;
          back[k][2 * side] = foot[p][side] + out[p][side] * d2;
        }
        low[k][1] = y0;
        high[k][1] = back[k][1] = y1;
      }
      quad(low[0], low[1], high[1], high[0], below, steps == 1 && i % 3 == 0 ? PROPS_HILL_LIGHT : PROPS_HILL);
      if (s + 1 < steps) quad(high[0], high[1], back[1], back[0], below, PROPS_HILL_LIGHT);
    }
  }
  lift = LIFT;
  end();
}

/* ---- Places: integers in 1/16 unit ---- */

#define S(units) ((int32_t)((units) * 16)) /* only for constants */
#define SIXTEENTHS(v) ((float)(v) / 16.0f)
#define Q16_PER_S 4096

typedef struct {
  int32_t x, z;
} place;

static struct {
  place at;
  int32_t r;
} taken[PROPS_MAX]; /* the near objects so far, as integers */

static int32_t lap(const struct track *t) { return t->length / Q16_PER_S; }

/* The place d along the lap and side to the right of the centre line. */
static place place_at(const struct track *t, int32_t d, int32_t side) {
  int32_t x, z;
  track_point_at(t, d * Q16_PER_S, side * Q16_PER_S, &x, &z);
  return (place){x / Q16_PER_S, z / Q16_PER_S};
}

static int segment_at(const struct track *t, int32_t d) {
  d = (d % lap(t) + lap(t)) % lap(t) * Q16_PER_S;
  int s = TRACK_POINTS - 1;
  while (s > 0 && t->cum[s] > d) s--;
  return s;
}

/* No part of the road's centre line is nearer to p than need. */
static int clear_of_road(const struct track *t, place p, int32_t need) {
  for (int i = 0; i < TRACK_POINTS; i++) {
    const int j = (i + 1) % TRACK_POINTS;
    const int64_t ax = t->px[i] / Q16_PER_S, az = t->pz[i] / Q16_PER_S;
    const int64_t bx = t->px[j] / Q16_PER_S - ax, bz = t->pz[j] / Q16_PER_S - az, vx = p.x - ax, vz = p.z - az;
    const int64_t len2 = bx * bx + bz * bz;
    int64_t along = vx * bx + vz * bz;
    along = along < 0 ? 0 : along > len2 ? len2 : along;
    const int64_t dx = vx - along * bx / len2, dz = vz - along * bz / len2;
    if (dx * dx + dz * dz < (int64_t)need * need) return 0;
  }
  return 1;
}

/* No near object is within r + gap of p, circle to circle. */
static int clear_of_others(place p, int32_t r, int32_t gap) {
  for (int i = 0; i < props_n; i++) {
    const int64_t dx = p.x - taken[i].at.x, dz = p.z - taken[i].at.z, need = r + taken[i].r + gap;
    if (dx * dx + dz * dz < need * need) return 0;
  }
  return 1;
}

/* What drivers look along: an eye behind a kart, and the road, every SIGHT_STEP units of the lap, at the road's left edge,
 * in the middle and at the right edge. */
#define SIGHT_STEP 4
#define SIGHT_POINTS (PROPS_LAP / SIGHT_STEP)
#define EYE_BACK 7 /* as the chase camera of scene.c */
#define EYE_HEIGHT S(3)
static place eyes[SIGHT_POINTS][3], road[SIGHT_POINTS][3];
static int sight_n;

static void sight_begin(const struct track *t) {
  sight_n = (int)(lap(t) / S(SIGHT_STEP));
  for (int i = 0; i < sight_n; i++)
    for (int k = 0; k < 3; k++) {
      const int32_t side = S(TRACK_WIDTH / 2) * (k - 1);
      eyes[i][k] = place_at(t, S(SIGHT_STEP) * i - S(EYE_BACK), side);
      road[i][k] = place_at(t, S(SIGHT_STEP) * i, side);
    }
}

/* Something of radius r and height h at p stands before the next PROPS_SIGHT units of road, for some eye. The line from an
 * eye to the road falls from EYE_HEIGHT to 0; it is lowest inside the circle at the circle's far side. */
static int hides_road(place p, int32_t r, int32_t h) {
  const int64_t reach = S(PROPS_SIGHT + 10);
  for (int i = 0; i < sight_n; i++)
    for (int k = 0; k < 3; k++) {
      const place eye = eyes[i][k];
      const int64_t vx = p.x - eye.x, vz = p.z - eye.z;
      if (vx * vx + vz * vz > reach * reach) continue;
      for (int ahead = 1; ahead <= PROPS_SIGHT / SIGHT_STEP; ahead++)
        for (int m = 0; m < 3; m++) {
          const place to = road[(i + ahead) % sight_n][m];
          const int64_t wx = to.x - eye.x, wz = to.z - eye.z, len2 = wx * wx + wz * wz;
          const int64_t along = vx * wx + vz * wz, across = vx * wz - vz * wx;
          if (along <= 0 || along >= len2 || across * across > (int64_t)r * r * len2) continue;
          const int64_t len = kart_isqrt((uint64_t)len2);
          if (EYE_HEIGHT * (len2 - along - r * len) < h * len2) return 1;
        }
    }
  return 0;
}

/* Looks the way of the direction (dx, dz), Q16.16. */
static void begin_near(int kind, place p, int32_t r, int32_t h, int32_t dx, int32_t dz) {
  if (props_n < PROPS_MAX) {
    taken[props_n].at = p;
    taken[props_n].r = r;
  }
  frame(SIXTEENTHS(p.x), SIXTEENTHS(p.z), units(dx), units(dz));
  begin(kind, SIXTEENTHS(p.x), SIXTEENTHS(p.z), SIXTEENTHS(r), SIXTEENTHS(h));
}

/* Boards: up to three on the outer side wherever BEND units of road turn by more than 55 degrees. A long bend gets new
 * ones after BEND_AGAIN units, a bend the other way its own at once. */
#define BEND 30
#define BEND_AGAIN S(45)
#define COS_55 37590 /* Q16.16 */

/* 1 when the road turns sharply to the right between d0 and d1, -1 to the left, else 0. */
static int sharp_turn(const struct track *t, int32_t d0, int32_t d1) {
  const int a = segment_at(t, d0), b = segment_at(t, d1);
  const int64_t ax = t->dirx[a], az = t->dirz[a], bx = t->dirx[b], bz = t->dirz[b];
  if ((ax * bx + az * bz) / KART_ONE >= COS_55) return 0;
  return ax * bz - az * bx > 0 ? 1 : -1;
}

static void boards(const struct track *t) {
  const int32_t r = S(1.75), h = S(2.5);
  int32_t last[2] = {-BEND_AGAIN, -BEND_AGAIN}; /* left, right */
  for (int32_t d = 0; d < lap(t); d += S(1)) {
    const int side = sharp_turn(t, d - S(2), d + S(BEND - 2));
    if (side == 0 || d < last[side > 0] + BEND_AGAIN) continue;
    last[side > 0] = d;
    for (int k = 0; k < 3; k++) {
      const place p = place_at(t, d + S(10 + 7 * k), -side * S(12));
      if (!clear_of_road(t, p, S(11.75)) || !clear_of_others(p, r, S(0.5)) || hides_road(p, r, h)) continue;
      const int seen_from = segment_at(t, d + S(5 * k - 6));
      begin_near(PROP_BOARD, p, r, h, t->dirx[seen_from], t->dirz[seen_from]);
      board(side);
      end();
    }
  }
}

/* What may stand at the k-th place: its kind, its size in sixteenths, the circle and the height that hold it, and how far
 * from the centre line it stands. */
struct choice {
  int kind;
  int32_t size, r, h, side;
};

static struct choice choose(int which, uint32_t k) {
  const uint32_t w = (uint32_t)which;
  const int32_t kind = (int32_t)mix(w + 1, k, 100), size = (int32_t)mix(w + 11, k, 100), away = (int32_t)mix(w + 21, k, 16);
  if (which == TRACK_HAYFIELD) {
    const int32_t s = 14 + size * 8 / 100;
    if (kind < 50) return (struct choice){PROP_TREE, s, 31 * s / 16, 100 * s / 16, S(13.5) + 9 * away};
    if (kind < 75) return (struct choice){PROP_BALE, 16, S(1.25), S(1.75), S(11) + 3 * away};
    return (struct choice){PROP_FENCE, 16, S(3.5), S(1.125), S(12)};
  }
  if (kind < 45) {
    const int32_t s = 14 + size * size * 26 / 10000; /* few large ones */
    return (struct choice){PROP_ROCK, s, 26 * s / 16, 28 * s / 16, S(11.5) + 7 * away};
  }
  if (kind < 70) {
    const int32_t s = 13 + size * 13 / 100;
    return (struct choice){PROP_HEAP, s, 2 * s, 24 * s / 16, S(12.5) + 5 * away};
  }
  return (struct choice){PROP_LAMP, 16, S(2), S(5.75), S(12)};
}

/* The rest: a place every 6.5 units, on the left and the right in turn. What does not fit there is left out. */
static void roadside(const struct track *t, int which) {
  uint32_t k = 0;
  for (int32_t d = S(4); d < lap(t); d += S(6.5), k++) {
    const int side = k % 2 ? 1 : -1;
    const struct choice c = choose(which, k);
    const place p = place_at(t, d, side * c.side);
    const float s = SIXTEENTHS(c.size);
    /* A fence runs along the road, so it needs less than its circle. A lamp's arm is above every eye: only the pole can
     * hide something. */
    if (!clear_of_road(t, p, c.kind == PROP_FENCE ? S(11) : S(9.5) + c.r)) continue;
    if (!clear_of_others(p, c.r, S(0.5))) continue;
    if (hides_road(p, c.kind == PROP_LAMP ? S(0.5) : c.r, c.h)) continue;
    const int along = segment_at(t, d);
    int32_t dx = t->dirx[along], dz = t->dirz[along];
    if (c.kind == PROP_LAMP) { /* its right is the way to the road */
      dx *= -side;
      dz *= -side;
    } else if (c.kind == PROP_BALE && k % 4 < 2) { /* some lie across */
      const int32_t x = dx;
      dx = dz;
      dz = -x;
    }
    begin_near(c.kind, p, c.r, c.h, dx, dz);
    switch (c.kind) {
      case PROP_TREE: tree(s); break;
      case PROP_BALE: bale(); break;
      case PROP_FENCE: fence(); break;
      case PROP_ROCK: rock(s, k); break;
      case PROP_HEAP: heap(s); break;
      default: lamp(); break;
    }
    end();
  }
}

int props_build(const struct track *t, int which, prop_vertex *out, int max, struct prop *list, int list_max, int *n) {
  if (t->length > KART_Q(PROPS_LAP)) return -1;
  vertices = out;
  vertices_n = 0;
  vertices_max = max;
  props = list;
  props_n = 0;
  props_max = list_max < PROPS_MAX ? list_max : PROPS_MAX;
  full = 0;

  sight_begin(t);
  boards(t);
  roadside(t, which);
  const float middle[2] = {(units(t->min_x) + units(t->max_x)) / 2.0f, (units(t->min_z) + units(t->max_z)) / 2.0f};
  const float half[2] = {(units(t->max_x) - units(t->min_x)) / 2.0f, (units(t->max_z) - units(t->min_z)) / 2.0f};
  landmarks(which, middle, half);
  skyline(which, middle, half);
  *n = props_n;
  return full ? -1 : vertices_n;
}

#define STRIP_BACK 7.0f /* from the kart to its camera, as EYE_BACK */
#define STRIP_HALF 1.1f /* a little more than the near plane's half width in the widest view, 1.03 */

int props_in_the_way(const struct prop *p, float x, float z, float dx, float dz) {
  if (p->kind >= PROP_LANDMARK) return 0;
  const float r = p->r + STRIP_HALF, across = (p->z - z) * dx - (p->x - x) * dz;
  float along = (p->x - x) * dx + (p->z - z) * dz;
  along = along < -STRIP_BACK ? along + STRIP_BACK : along > 0.0f ? along : 0.0f; /* beyond the strip's ends */
  return along * along + across * across < r * r;
}

int props_runs(const struct prop *list, int n, float x, float z, float dx, float dz, struct prop_run *runs) {
  int runs_n = 0, open = 0;
  for (int i = 0; i < n; i++) {
    if (props_in_the_way(&list[i], x, z, dx, dz)) {
      open = 0;
      continue;
    }
    if (!open) runs[runs_n++] = (struct prop_run){list[i].first, 0};
    runs[runs_n - 1].count += list[i].count;
    open = 1;
  }
  return runs_n;
}

uint32_t props_hash(const struct prop *list, int n) {
  uint32_t h = 2166136261u; /* FNV-1a over whole words */
  for (int i = 0; i < n; i++) {
    if (list[i].kind >= PROP_LANDMARK) continue;
    const uint32_t word[3] = {(uint32_t)(int32_t)(list[i].x * 16.0f), (uint32_t)(int32_t)(list[i].z * 16.0f), (uint32_t)list[i].kind};
    for (int k = 0; k < 3; k++) h = (h ^ word[k]) * 16777619u;
  }
  return h;
}
