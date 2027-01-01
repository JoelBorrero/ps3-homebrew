/* A race's picture (ticket 062), in place of upstream's drawing in main.c and gfx.h, for speed (docs/fjordrally.md, "Speed"). It shows
 * what upstream's shows, but for what README.md lists.
 * The translator cuts code into chunks of 4 KB, and a jump from one to another is dear: no function with a hot loop may be longer, so
 * the parts are functions of their own (PART). Colours are written 0xffRRGGBB, as upstream's; source.sh turns them round. */
#ifndef FJORDRALLY_DRAW_H
#define FJORDRALLY_DRAW_H

#define PART static __attribute__((noinline))

/* The players' colours: their frames, names and marks. */
static const u32 player_colour[4] = {0xffe8483c, 0xff48a8ff, 0xff60d060, 0xffffd23e};

/* n pixels mixed with one colour: mix(), with the colour's half worked out once. */
static inline void tint(u32 *d, int n, u32 c, int t)
{
  const u32 rb = (c & 0xff00ff) * t, g = (c & 0xff00) * t;
  const int k = 256 - t;
  for (u32 *end = d + n; d < end; d++) {
    const u32 a = *d;
    *d = 0xff000000 | ((((a & 0xff00ff) * k + rb) >> 8) & 0xff00ff) | ((((a & 0xff00) * k + g) >> 8) & 0xff00);
  }
}

static void rect_a(int x, int y, int w, int h, u32 c, int a)
{
  const int x0 = x < 0 ? 0 : x, x1 = x + w > W ? W : x + w, y1 = y + h > H ? H : y + h;
  if (x1 > x0)
    for (int j = y < 0 ? 0 : y; j < y1; j++)
      tint(fb + j * W + x0, x1 - x0, c, a);
}

/* Upstream's blit: a picture k times as large, its foot at sx, sy in the view. Each row knows where its pixels begin and end. */
PART void blit(const View *v, const Spr *s, float sx, float sy, float k, int mirror, int fog, u32 fc)
{
  const float sz = s->n * k;
  if (sz < 2 || sz > 900)
    return;
  const int x0 = (int)floorf(sx - sz / 2), y0 = (int)floorf(sy - sz * FOOT), n = (int)sz, step = (s->n << 16) / n;
  const int left = x0 < 0 ? -x0 : 0, right = x0 + n > v->w ? v->w - x0 : n;
  const int bottom = y0 + n > v->h ? v->h - y0 : n;
  for (int j = y0 < 0 ? -y0 : 0; j < bottom; j++) {
    const int row = (j * step) >> 16;
    const u32 *src = s->px + row * s->n;
    const u8 *span = s->span + SPAN * row;
    int l = span[0], h = span[1];
    if (h <= l)
      continue;
    if (mirror) {
      l = s->n - span[1];
      h = s->n - span[0];
    }
    int i = ((l << 16) + step - 1) / step, m = ((h << 16) + step - 1) / step;
    if (i < left)
      i = left;
    if (m > right)
      m = right;
    if (i >= m)
      continue;
    const int dq = mirror ? -step : step;
    int q = mirror ? ((s->n << 16) - 1) - i * step : i * step;
    u32 *line = fb + (v->y + y0 + j) * W + v->x + x0, *o = line + i, *end = line + m;
    if (fog) {
      do {
        const u32 p = src[q >> 16];
        q += dq;
        if (p)
          *o = mix(p, fc, fog);
      } while (++o < end);
    } else if (span[2]) { /* no hole in this row */
      for (; o + 4 <= end; o += 4) {
        o[0] = src[q >> 16];
        q += dq;
        o[1] = src[q >> 16];
        q += dq;
        o[2] = src[q >> 16];
        q += dq;
        o[3] = src[q >> 16];
        q += dq;
      }
      for (; o < end; q += dq)
        *o++ = src[q >> 16];
    } else {
      do {
        const u32 p = src[q >> 16];
        q += dq;
        if (p)
          *o = p;
      } while (++o < end);
    }
  }
}

typedef struct { float x, y, a; } Cam;
static Cam cam[4];

static void cam_follow(int p, int snap)
{
  const Kart *k = &K[p];
  float to = k->a + k->slip * .5f;
  if (k->fin && k->human && !auto_all)
    to += 2.6f * clampf((rt - k->fin) / 90.f, 0, 1);
  cam[p].a = snap ? to : wrapa(cam[p].a + wrapa(to - cam[p].a) * .13f);
  cam[p].x = k->x - cosf(cam[p].a) * 95;
  cam[p].y = k->y - sinf(cam[p].a) * 95;
}

/* A view's camera, worked out once a picture. */
typedef struct {
  float f, height, cos_a, sin_a;
  int horizon;
} Lens;

PART void draw_sky(View v, Cam c, int horizon)
{
  const int k = v.h > 200 ? 0 : v.w > 300 ? 1 : 2, w = sky_w[k], full = w + sky_view[k].w;
  float turn = (c.a - atanf(v.w / 2 / sky_view[k].f)) / (2 * PI);
  turn -= floorf(turn);
  int at = turn * w;
  if (at >= w)
    at = w - 1;
  for (int y = 0; y < horizon; y++) {
    const int row = BGH - horizon + y;
    memcpy(fb + (v.y + y) * W + v.x, sky[k] + (row < 0 ? 0 : row) * full + at, v.w * sizeof(u32));
  }
}

/* The part *a to *b of a row in which p + x * s stays on the map (both with 16 bits after the point). */
static void on_map(int p, int s, int *a, int *b)
{
  const int64_t size = (int64_t)MS << 16;
  int64_t lo = 0, hi = *b, h = *b;
  if (s == 0) {
    if (p < 0 || p >= size)
      hi = 0;
  } else if (s > 0) {
    if (p < 0)
      lo = (-(int64_t)p + s - 1) / s;
    h = p >= size ? 0 : (size - p + s - 1) / s;
  } else {
    const int64_t back = -(int64_t)s;
    if (p >= size)
      lo = (p - size) / back + 1;
    h = p < 0 ? 0 : p / back + 1;
  }
  if (h < hi)
    hi = h;
  if (lo > *a)
    *a = lo > W ? W : (int)lo;
  if (hi < *b)
    *b = (int)hi;
}

PART void draw_floor(View v, Cam c, const Lens *l)
{
  const float ch = l->cos_a, sh = l->sin_a;
  const int outside = T->wall ? M_WATER : M_OUT;
  for (int y = l->horizon; y < v.h; y++) {
    const float z = l->f * l->height / (y - l->horizon + .6f), scale = z / l->f;
    const int fog = clampf((z - 260) / 1500 * 256, 0, 225);
    const u32 *colour = fogpal[fog];
    const float x0 = c.x + ch * z + sh * scale * v.w / 2, y0 = c.y + sh * z - ch * scale * v.w / 2;
    u32 *d = fb + (v.y + y) * W + v.x, *end = d + v.w;
    if (fabsf(x0) > 30000 || fabsf(y0) > 30000) {
      const u32 far = mix(T->mat[outside], T->fog, fog);
      while (d < end)
        *d++ = far;
      continue;
    }
    int u = x0 * 65536, w = y0 * 65536;
    const int du = -sh * scale * 65536, dw = ch * scale * 65536;
    const u32 none = colour[outside * 8 + 1];
    int a = 0, b = v.w;
    on_map(u, du, &a, &b);
    on_map(w, dw, &a, &b);
    if (a >= b)
      a = b = v.w;
    u32 *from = d + a, *to = d + b;
    while (d < from)
      *d++ = none;
    u += (u32)a * du;
    w += (u32)a * dw;
    const u8 *m = map;
#define PIXEL(I) \
  d[I] = colour[m[(w >> 5 & ~2047) + (u >> 16)]]; \
  u = (int)((u32)u + du); \
  w = (int)((u32)w + dw);
    while (d + 8 <= to) {
      PIXEL(0) PIXEL(1) PIXEL(2) PIXEL(3) PIXEL(4) PIXEL(5) PIXEL(6) PIXEL(7)
      d += 8;
    }
    while (d < to) {
      PIXEL(0)
      d++;
    }
#undef PIXEL
    while (d < end)
      *d++ = none;
  }
}

/* What stands on the floor. */
enum { THING_OBJECT, THING_CRATE, THING_KART, THING_SHOT, THING_PART, THING_BERRY };
typedef struct { float z, sx; int kind, i; } Thing;
#define THINGS 640
static Thing things[THINGS];

/* Which of the 13 pictures shows a turned thing; the others are these mirrored. */
static int turned(float a)
{
  const int n = fabsf(a) * 12 / PI + .5f;
  return n > 12 ? 12 : n;
}

/* Half the width of a shadow's row, as a part of the whole: by half its height, then by the row. */
#define SHADOW 80
static float shadow_row[SHADOW][SHADOW];

static void shadows_init(void)
{
  for (int ry = 1; ry < SHADOW; ry++)
    for (int y = 0; y <= ry; y++)
      shadow_row[ry][y] = sqrtf(1 - (float)y * y / (ry * ry));
}

PART void draw_shadow(View v, const Thing *t, float p, float ground, int horizon)
{
  static const float size[] = {0, 10, 16, 9, 0, 5};
  const float s = t->kind == THING_KART && K[t->i].resp ? 0 : size[t->kind];
  if (s <= 0)
    return;
  const int rx = s * p, whole = s * p * .42f + 1, ry = whole < SHADOW ? whole : SHADOW - 1;
  const float *row = shadow_row[ry];
  for (int y = -ry; y <= ry; y++) {
    const int at = ground + y;
    if (at < horizon || at >= v.h)
      continue;
    const int w = rx * row[y < 0 ? -y : y];
    int a = (int)(t->sx - w), b = (int)(t->sx + w) + 1;
    if (a < 0)
      a = 0;
    if (b > v.w)
      b = v.w;
    if (a < b)
      tint(&fb[(v.y + at) * W + v.x + a], b - a, 0xff101828, 95);
  }
}

PART void draw_shield(View v, const Thing *t, float p, float ground)
{
  for (int e = 0; e < 14; e++) {
    const float an = e * 2 * PI / 14 + rt * .09f;
    const int x = t->sx + cosf(an) * 21 * p, y = ground - (15 + sinf(an) * 17) * p;
    const float z = 1 + p * .9f;
    for (int yy = 0; yy < z; yy++)
      for (int xx = 0; xx < z; xx++)
        if (x + xx >= 0 && x + xx < v.w && y + yy >= 0 && y + yy < v.h)
          fb[(v.y + y + yy) * W + v.x + x + xx] = e & 1 ? 0xff6f9cff : 0xfff6f4ea;
  }
}

PART void draw_kart(View v, Cam c, int me, const Thing *t, float p, float ground, int fog)
{
  const Kart *k = &K[t->i];
  float up = k->hop ? sinf(k->hop / 14.f * PI) * 9 : 0;
  if (k->resp > 45 && k->resp < 62)
    return;
  if (k->resp)
    up = k->resp > 45 ? -4 - (80 - k->resp) * 1.0f : k->resp * 1.2f;
  if (k->inv && (k->inv / 3) & 1 && !k->resp)
    return;
  const float a = wrapa(c.a - k->a - k->vis - (k->spin ? k->spin * .28f : 0)), shake = k->s > 1 && (rt >> 1) & 1 ? .5f : 0;
  const Spr *s = &kart[k->ch][turned(a)];
  blit(&v, s, t->sx, ground - (up + shake) * p, p / s->ppu, a < 0, fog, T->fog);
  if (k->shield && (k->shield > 90 || (k->shield / 6) & 1))
    draw_shield(v, t, p, ground);
  if (k->human && t->i != me && players > 1 && !auto_all && t->z < 600) {
    const char name[3] = {'P', '1' + t->i, 0};
    const int x = v.x + t->sx, y = v.y + ground - 44 * p;
    if (x > v.x + 10 && x < v.x + v.w - 10 && y > v.y && y < v.y + v.h - 8)
      textc(x, y, 1, player_colour[t->i], name);
  }
}

PART void draw_part(View v, const Thing *t, float p, float ground)
{
  const Part *r = &parts[t->i];
  int z = r->r * p * (.5f + r->life / 28.f);
  z = z < 1 ? 1 : z > 18 ? 18 : z;
  const int x = t->sx - z / 2, y = ground - r->z * p - z;
  const int a = x < 0 ? 0 : x, b = x + z > v.w ? v.w : x + z, end = y + z > v.h ? v.h : y + z;
  if (a < b)
    for (int j = y < 0 ? 0 : y; j < end; j++)
      tint(&fb[(v.y + j) * W + v.x + a], b - a, r->c, 210);
}

PART void draw_thing(View v, Cam c, int me, const Thing *t, const Lens *l)
{
  const float p = l->f / t->z, ground = l->horizon + l->height * p;
  const int fog = clampf((t->z - 260) / 1500 * 256, 0, 225);
  draw_shadow(v, t, p, ground, l->horizon);
  switch (t->kind) {
  case THING_OBJECT: {
    const Spr *s = &objspr[objs[t->i].t];
    blit(&v, s, t->sx, ground, p / s->ppu, t->i & 1, fog, T->fog);
    break;
  }
  case THING_CRATE: {
    const Spr *s = &cratespr[(rt + t->i * 5 + 600) / 5 % 6];
    blit(&v, s, t->sx, ground - (4 + 2.5f * sinf(rt * .08f + t->i)) * p, p / s->ppu, 0, fog, T->fog);
    break;
  }
  case THING_BERRY:
    blit(&v, &berryspr, t->sx, ground - (3 + 2 * sinf(rt * .1f + t->i)) * p, p / berryspr.ppu, 0, fog, T->fog);
    break;
  case THING_KART:
    draw_kart(v, c, me, t, p, ground, fog);
    break;
  case THING_SHOT: {
    const Shot *s = &shots[t->i];
    if (s->t == I_GULL) {
      const float a = wrapa(c.a - s->a);
      blit(&v, &gullspr[turned(a)], t->sx, ground - (12 + 3 * sinf(rt * .3f)) * p, p / gullspr[0].ppu, a < 0, fog, T->fog);
    } else {
      const int snow = s->t == I_SNOW;
      blit(&v, &isp[s->t], t->sx, ground, p / isp[s->t].ppu * (snow ? .9f : .8f), snow && (rt >> 2) & 1, fog, T->fog);
    }
    break;
  }
  default:
    draw_part(v, t, p, ground);
  }
}

/* The order of the things from far to near, those of one distance as they came: a merge sort on whole numbers. The distances are over 0,
 * so their bits are in the same order. */
typedef struct { int key, i; } Order;
PART const Order *far_first(int n)
{
  static Order room[2][THINGS];
  Order *from = room[0], *to = room[1];
  for (int i = 0; i < n; i++) {
    memcpy(&from[i].key, &things[i].z, sizeof(int));
    from[i].i = i;
  }
  for (int run = 1; run < n; run *= 2) {
    for (int at = 0; at < n; at += 2 * run) {
      const int mid = at + run < n ? at + run : n, end = at + 2 * run < n ? at + 2 * run : n;
      int a = at, b = mid, o = at;
      while (a < mid && b < end)
        to[o++] = from[b].key > from[a].key ? from[b++] : from[a++];
      while (a < mid)
        to[o++] = from[a++];
      while (b < end)
        to[o++] = from[b++];
    }
    Order *const t = from;
    from = to;
    to = t;
  }
  return from;
}

static int things_count;
static inline void thing_add(View v, Cam c, const Lens *l, float x, float y, int kind, int i)
{
  const float dx = x - c.x, dy = y - c.y, z = dx * l->cos_a + dy * l->sin_a;
  if (z > 22 && z < 1700 && things_count < THINGS) {
    const float sx = v.w / 2 + (-dx * l->sin_a + dy * l->cos_a) * l->f / z;
    if (sx > -160 && sx < v.w + 160)
      things[things_count++] = (Thing){z, sx, kind, i};
  }
}

PART void things_find(View v, Cam c, int me, const Lens *l)
{
  things_count = 0;
  for (int i = 0; i < nobjs; i++)
    thing_add(v, c, l, objs[i].x, objs[i].y, THING_OBJECT, i);
  for (int i = 0; i < ncrates; i++)
    if (!crates[i].t)
      thing_add(v, c, l, crates[i].x, crates[i].y, THING_CRATE, i);
  for (int i = 0; i < nberries; i++)
    if (!berries[i].t)
      thing_add(v, c, l, berries[i].x, berries[i].y, THING_BERRY, i);
  for (int i = 0; i < nk; i++)
    if (i == me || hypotf(K[i].x - c.x, K[i].y - c.y) >= 62)
      thing_add(v, c, l, K[i].x, K[i].y, THING_KART, i);
  for (int i = 0; i < 40; i++)
    if (shots[i].t)
      thing_add(v, c, l, shots[i].x, shots[i].y, THING_SHOT, i);
  for (int i = 0; i < 260; i++)
    if (parts[i].life)
      thing_add(v, c, l, parts[i].x, parts[i].y, THING_PART, i);
}

/* What a camera sees; me is the kart that it follows, or -1. */
PART void draw_world(View v, Cam c, int me)
{
  const int big = v.h > 200;
  Lens l = {big ? 240 : v.w > 300 ? 138 : 126, big ? 48 : 46, cosf(c.a), sinf(c.a), big ? 84 : (int)(v.h * .32f)};
  if (me >= 0 && me < nk) {
    l.f *= 1 - .2f * K[me].zoom;
    if (K[me].shk)
      l.horizon += (rt & 2 ? 1 : -1) * (1 + K[me].shk / (big ? 5 : 9));
  }
  draw_sky(v, c, l.horizon);
  draw_floor(v, c, &l);
  things_find(v, c, me, &l);
  const Order *o = far_first(things_count);
  for (int i = 0; i < things_count; i++)
    draw_thing(v, c, me, &things[o[i].i], &l);
}

/* ---- the signs over a view */

static const char *nth(int n)
{
  return n == 1 ? "ST" : n == 2 ? "ND" : n == 3 ? "RD" : "TH";
}

/* A time in steps as text; good until the fourth call after this one. */
static const char *time_text(int t)
{
  static char room[4][24];
  static int next;
  char *s = room[next = (next + 1) & 3];
  if (t)
    snprintf(s, sizeof room[0], "%d:%02d.%02d", t / 3600, t / 60 % 60, t % 60 * 100 / 60);
  else
    strcpy(s, "-:--.--");
  return s;
}

static void draw_item(int x, int y, const Kart *k)
{
  const int t = k->roll ? 1 + (k->roll / 4) % (I_N - 1) : k->item;
  const View v = {x + 2, y + 2, 30, 30};
  if (!t)
    return;
  rect_a(x, y, 34, 34, 0xff10182c, 150);
  frame(x, y, 34, 34, 0xfff4f1e6);
  frame(x + 1, y + 1, 32, 32, 0xffe8a030);
  blit(&v, &isp[t], 15, 26, .68f, 0, 0, 0);
  if (t == I_SNOW3 && !k->roll) {
    const char left[3] = {'X', '0' + k->cnt, 0};
    text(x + 20, y + 24, 1, 0xffffffff, left);
  }
}

static void draw_minimap(int x, int y)
{
  for (int j = 0; j < 64; j++)
    for (int i = 0; i < 64; i++) {
      const u32 c = mini[j * 64 + i];
      u32 *d = &fb[(y + j) * W + x + i];
      if (c)
        *d = mix(*d, c, 190);
    }
  for (int q = nk - 1; q >= 0; q--) {
    const int px = x + K[q].x / 32, py = y + K[q].y / 32, h = K[q].human;
    rect(px - 1 - h, py - 1 - h, 3 + 2 * h, 3 + 2 * h, h ? 0xffffffff : 0xff10141f);
    rect(px - h, py - h, 1 + 2 * h, 1 + 2 * h, chars[K[q].ch].body);
  }
}

/* The lines of a kart that is fast. The view comes by its address: by value GCC takes it apart with an instruction that recomp.py does
 * not translate. */
PART void draw_speed(const View *v, const Kart *k)
{
  const u32 c = k->burn ? 0xffc8f4ff : 0xfffff0c0;
  for (int i = 0; i < (v->w > 300 ? 26 : 13); i++) {
    const float an = hash2(i, rt / 3) * 2 * PI, from = .62f + .25f * hash2(i + 50, rt / 3), ch = cosf(an), sh = sinf(an);
    int x = (v->w / 2 + ch * from * v->w / 2) * 65536, y = (v->h / 2 + sh * from * v->h / 2) * 65536, t = 0;
    const int dx = ch * 65536, dy = sh * 65536 * v->h / v->w, dt = k->zoom * 230 * 65536 * 2 / v->w;
    while ((u32)x < (u32)v->w << 16 && (u32)y < (u32)v->h << 16) {
      u32 *d = &fb[(v->y + (y >> 16)) * W + v->x + (x >> 16)];
      *d = mix(*d, c, t >> 16 & 255);
      x += dx;
      y += dy;
      t += dt;
    }
  }
}

static const u32 rank_colour[8] = {0xffffd23e, 0xffe4e8f0, 0xffe89a5a, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff};

/* The words in the middle: the countdown, a new lap, the wrong way, the place at the end. */
static void draw_words(View v, const Kart *k, int lap)
{
  const int big = v.h > 200, x = v.x + v.w / 2, y = v.y + v.h / 2 - (big ? 20 : 8), size = big ? 3 : 2;
  char b[24];
  if (rt < 60) {
    if (rt >= -180) {
      snprintf(b, sizeof b, "%d", (-rt + 59) / 60);
      textc(x, big ? y - 20 : y - 6, big ? 6 : 3, rt < 0 ? 0xffffd23e : 0xff7cf08c, rt < 0 ? b : "GO!");
    }
  } else if (k->fin && nk > 1) {
    snprintf(b, sizeof b, "%d%s PLACE", k->rank, nth(k->rank));
    textc(x, v.y + 20, big ? 4 : 2, rank_colour[k->rank - 1], b);
  } else if (k->fin) {
    textc(x, v.y + 20, 3, 0xffffd23e, "FINISH!");
  } else if (k->wrong > 50 && (rt / 15) & 1) {
    textc(x, y, size, 0xffff5040, "WRONG WAY!");
  } else if (k->lapt < 100 && lap > 1) {
    textc(x, y - 10, size, 0xffffffff, lap == laps ? "FINAL LAP!" : "NEXT LAP");
  }
}

static void draw_signs(View v, int p)
{
  const Kart *k = &K[p];
  const int big = v.h > 200;
  int lap = k->prog < 0 ? 1 : k->prog / N + 1, x = v.x + 8;
  char b[24];
  if (lap > laps)
    lap = laps;
  if (nk > 1 && !k->fin) {
    snprintf(b, sizeof b, "%d%s", k->rank, nth(k->rank));
    text(x, v.y + v.h - (big ? 40 : 24), big ? 5 : 3, rank_colour[k->rank - 1], b);
  }
  if (players > 1) { /* whose view this is */
    snprintf(b, sizeof b, "P%d", p + 1);
    text(x, v.y + 7, 1, player_colour[p], b);
    x += 18;
  }
  snprintf(b, sizeof b, "LAP %d/%d", lap, laps);
  text(x, v.y + 7, 1, 0xffffffff, b);
  if (big) {
    text(x, v.y + 18, 1, 0xffffe08a, time_text(k->fin ? k->fin : rt > 0 ? rt : 0));
    if (mode == MODE_TIME) {
      text(x, v.y + 29, 1, 0xffb8c8e0, "BEST");
      text(x + 36, v.y + 29, 1, 0xffb8c8e0, time_text(besttime[trk]));
    }
  }
  if (k->zoom > .25f)
    draw_speed(&v, k);
  if (!k->fin) {
    const int bw = big ? 90 : 56, bx = v.x + v.w / 2 - bw / 2, by = v.y + v.h - (big ? 13 : 9), bh = big ? 7 : 4, full = k->turbo >= 100;
    /* Where the road is seen in small views no box may stand: there it is in the corner, beside the small map of two players. */
    if (big)
      draw_item(v.x + v.w / 2 - 17, v.y + 5, k);
    else
      draw_item(v.x + v.w - (players == 2 ? 108 : 39), v.y + 5, k);
    if (big && k->item && !k->roll && !used_item)
      textc(v.x + v.w / 2, v.y + 43, 1, 0xffffffff, "CIRCLE: USE");
    rect_a(bx - 1, by - 1, bw + 2, bh + 2, 0xff0e1730, 220);
    rect(bx, by, bw * k->turbo / 100, bh, k->burn ? 0xffe8fbff : full && (rt / 8) & 1 ? 0xffffffff : k->turbo > 12 ? 0xff40c8ff : 0xff6a7890);
    if (big)
      textc(v.x + v.w / 2, by - 10, 1, full ? 0xffffe08a : 0xffb8dcf4, full ? "TURBO READY!" : "TURBO");
  }
  draw_words(v, k, lap);
}

static void draw_race(void)
{
  const int n = auto_all ? 1 : players;
  const u32 gap = 0xff10141f;
  View v[4] = {{0, 0, W, H}};
  if (n == 2) {
    v[0] = (View){0, 0, W, 119};
    v[1] = (View){0, 121, W, 119};
  } else if (n > 2) {
    for (int i = 0; i < 4; i++)
      v[i] = (View){(i & 1) * 201, (i >> 1) * 121, 199, 119};
    rect(199, 0, 2, H, gap);
    if (n == 3)
      rect(201, 121, 199, 119, gap);
  }
  if (n > 1)
    rect(0, 119, W, 2, gap);
  for (int i = 0; i < n; i++) {
    draw_world(v[i], cam[i], i);
    if (!auto_all)
      draw_signs(v[i], i);
  }
  if (auto_all)
    return;
  if (n == 1)
    draw_minimap(W - 70, H - 70);
  else if (n == 2)
    draw_minimap(W - 68, H / 2 - 32);
  else if (n == 3)
    draw_minimap(268, 150);
}

#endif
