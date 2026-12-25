/* The race tracks; see ../include/kart/track.h. Portable C11, integers only (Q16.16, products in int64_t).
 * Byte order: plain integers in the machine's own order. */
#include "../include/kart/track.h"

#include "../include/kart/fixed.h"

const char *const track_names[TRACKS] = {"HAYFIELD", "COPPER QUARRY"};

/* The centre lines, in units, written for this project. Travel is from point 0 towards point 1 along a straight (+x).
 * */
const int16_t track_points[TRACKS][TRACK_POINTS][2] = {
    /* HAYFIELD: left around the loop. */
    {
        {0, 0},       {30, 0},      {60, 0},      {90, 0},     /* the long straight, finish line at point 0 */
        {116, -6},    {132, -24},   {136, -48},                /* the first sweeping left */
        {122, -66},   {126, -88},                              /* the S-bend */
        {142, -104},  {140, -128},  {122, -142},  {100, -138}, /* the hairpin */
        {92, -118},   {86, -96},    {64, -86},                 /* the second S */
        {40, -92},    {18, -108},   {-6, -112},   {-30, -102}, /* the back sweep */
        {-48, -84},   {-60, -60},   {-56, -24},   {-30, 0},    /* the long left back onto the straight */
    },
    /* COPPER QUARRY: right around the loop. */
    {
        {0, 0},       {36, 0},      {72, 0},                   /* the straight, finish line at point 0 */
        {104, 5},     {132, 21},    {152, 47},    {158, 79},   /* the long fast right */
        {148, 110},   {124, 133},   {94, 142},
        {60, 142},    {51, 126},    {62, 107},    {53, 92},    /* the first tight part: right, then left */
        {26, 91},     {-4, 95},     {-34, 106},   {-65, 104},  /* the fast sweep */
        {-94, 90},    {-96, 71},    {-112, 63},   {-115, 25},  /* the second tight part: right, left, right */
        {-92, 8},     {-46, 0},                                /* fast back onto the straight */
    },
};

uint32_t kart_isqrt(uint64_t v) {
  uint64_t r = 0, bit = (uint64_t)1 << 62;
  while (bit > v) bit >>= 2;
  while (bit != 0) {
    if (v >= r + bit) {
      v -= r + bit;
      r = (r >> 1) + bit;
    } else {
      r >>= 1;
    }
    bit >>= 2;
  }
  return (uint32_t)r;
}

/* The squared distance (Q32.32) from (x, z) to segment i, and the clamped distance along it. */
static int64_t point_seg2(const struct track *t, int i, int32_t x, int32_t z, int32_t *along_out) {
  const int64_t rx = (int64_t)x - t->px[i], rz = (int64_t)z - t->pz[i];
  int64_t along = (rx * t->dirx[i] + rz * t->dirz[i]) / KART_ONE;
  if (along < 0) along = 0;
  if (along > t->len[i]) along = t->len[i];
  const int64_t cx = (int64_t)t->px[i] + along * t->dirx[i] / KART_ONE;
  const int64_t cz = (int64_t)t->pz[i] + along * t->dirz[i] / KART_ONE;
  const int64_t dx = (int64_t)x - cx, dz = (int64_t)z - cz;
  if (along_out != 0) *along_out = (int32_t)along;
  return dx * dx + dz * dz;
}

/* The sign of the turn from (a to b) to (a to c): 1, -1 or 0. */
static int orient(int64_t ax, int64_t az, int64_t bx, int64_t bz, int64_t cx, int64_t cz) {
  const int64_t c = (bx - ax) * (cz - az) - (bz - az) * (cx - ax);
  return c > 0 ? 1 : c < 0 ? -1 : 0;
}

static int next_point(int i) {
  return (i + 1) % TRACK_POINTS;
}

int64_t track_segment_gap2(const struct track *t, int i, int j) {
  const int i1 = next_point(i), j1 = next_point(j);
  const int o1 = orient(t->px[i], t->pz[i], t->px[i1], t->pz[i1], t->px[j], t->pz[j]);
  const int o2 = orient(t->px[i], t->pz[i], t->px[i1], t->pz[i1], t->px[j1], t->pz[j1]);
  const int o3 = orient(t->px[j], t->pz[j], t->px[j1], t->pz[j1], t->px[i], t->pz[i]);
  const int o4 = orient(t->px[j], t->pz[j], t->px[j1], t->pz[j1], t->px[i1], t->pz[i1]);
  if (o1 * o2 < 0 && o3 * o4 < 0) return 0;
  int64_t best = point_seg2(t, j, t->px[i], t->pz[i], 0), d;
  if ((d = point_seg2(t, j, t->px[i1], t->pz[i1], 0)) < best) best = d;
  if ((d = point_seg2(t, i, t->px[j], t->pz[j], 0)) < best) best = d;
  if ((d = point_seg2(t, i, t->px[j1], t->pz[j1], 0)) < best) best = d;
  return best;
}

int track_init(struct track *t, int which) {
  if (which < 0 || which >= TRACKS) return -1;
  int32_t cum = 0;
  for (int i = 0; i < TRACK_POINTS; i++) {
    t->px[i] = KART_Q(track_points[which][i][0]);
    t->pz[i] = KART_Q(track_points[which][i][1]);
  }
  t->min_x = t->max_x = t->px[0];
  t->min_z = t->max_z = t->pz[0];
  for (int i = 0; i < TRACK_POINTS; i++) {
    const int n = next_point(i);
    const int64_t dx = (int64_t)t->px[n] - t->px[i], dz = (int64_t)t->pz[n] - t->pz[i];
    const int32_t len = (int32_t)kart_isqrt((uint64_t)(dx * dx + dz * dz));
    if (len <= 0) return -1;
    t->len[i] = len;
    t->dirx[i] = (int32_t)(dx * KART_ONE / len);
    t->dirz[i] = (int32_t)(dz * KART_ONE / len);
    t->cum[i] = cum;
    cum += len;
    if (t->px[i] < t->min_x) t->min_x = t->px[i];
    if (t->px[i] > t->max_x) t->max_x = t->px[i];
    if (t->pz[i] < t->min_z) t->min_z = t->pz[i];
    if (t->pz[i] > t->max_z) t->max_z = t->pz[i];
  }
  t->length = cum;
  t->half_width = KART_Q(TRACK_WIDTH) / 2;
  t->min_x -= KART_Q(TRACK_WORLD_MARGIN);
  t->max_x += KART_Q(TRACK_WORLD_MARGIN);
  t->min_z -= KART_Q(TRACK_WORLD_MARGIN);
  t->max_z += KART_Q(TRACK_WORLD_MARGIN);
  /* No search can jump across the infield: segments that share no point are farther apart than the width plus a
   * margin. */
  const int64_t gap = KART_Q(TRACK_WIDTH + TRACK_MARGIN);
  for (int i = 0; i < TRACK_POINTS; i++)
    for (int j = i + 2; j < TRACK_POINTS; j++) {
      if (i == 0 && j == TRACK_POINTS - 1) continue; /* neighbours across the line */
      if (track_segment_gap2(t, i, j) <= gap * gap) return -1;
    }
  return 0;
}

void track_locate(const struct track *t, int32_t x, int32_t z, int32_t hint, struct track_pos *out) {
  int32_t best_seg = 0, best_along = 0;
  int64_t best = -1;
  const int32_t h = ((hint % TRACK_POINTS) + TRACK_POINTS) % TRACK_POINTS;
  for (int k = -2; k <= 2; k++) {
    const int s = (h + k + TRACK_POINTS) % TRACK_POINTS;
    int32_t along;
    const int64_t d2 = point_seg2(t, s, x, z, &along);
    if (best < 0 || d2 < best) {
      best = d2;
      best_seg = s;
      best_along = along;
    }
  }
  out->seg = best_seg;
  out->along = best_along;
  out->dist = t->cum[best_seg] + best_along;
  if (out->dist >= t->length) out->dist -= t->length;
  out->dist2 = best;
  out->on_track = best <= (int64_t)t->half_width * t->half_width;
}

int track_on_asphalt(const struct track *t, int32_t x, int32_t z, int32_t *seg) {
  int64_t best = -1;
  int32_t best_seg = 0;
  for (int s = 0; s < TRACK_POINTS; s++) {
    const int64_t d2 = point_seg2(t, s, x, z, 0);
    if (best < 0 || d2 < best) {
      best = d2;
      best_seg = s;
    }
  }
  *seg = best_seg;
  return best <= (int64_t)t->half_width * t->half_width;
}

void track_point_at(const struct track *t, int32_t d, int32_t side, int32_t *x, int32_t *z) {
  d %= t->length;
  if (d < 0) d += t->length;
  int s = TRACK_POINTS - 1;
  while (s > 0 && t->cum[s] > d) s--;
  const int32_t a = d - t->cum[s];
  *x = t->px[s] + kart_mul(a, t->dirx[s]) - kart_mul(side, t->dirz[s]);
  *z = t->pz[s] + kart_mul(a, t->dirz[s]) + kart_mul(side, t->dirx[s]);
}
