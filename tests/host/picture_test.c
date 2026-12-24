/* Host test for ticket 042: the picture hook of the SDL2 wrappers (translator/runtime/sdl.c, RT_SDL_HOST_PICTURE; the rules
 * are in docs/translator.md, "The picture hook (042)") and the arithmetic for the RSX in apps/sdlrender/source/picture.c.
 * No SDL and no RSX are involved. As in sdl_view_test.c, the wrappers run inside a hand-made guest program started through
 * rt_start. Three parts:
 * - picture.h's values, and its remap word through a small model of the RSX's rule. The model and the word have the same
 *   source, PSL1GHT's header, so only a screen confirms them;
 * - every cell of the state table, the factors and the edges, by hand: each present must come through the expected hook, with
 *   exactly the picture that this file draws itself from the rules;
 * - two child processes that play the same random calls, one with noting off. Every presented frame must be the same.
 * tests/big-endian/picture_test.c runs the same file on a big-endian CPU, with the same expected output. Prints what it checks;
 * exits 0 only when every check passes. */
#define _POSIX_C_SOURCE 200809L
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PICTURE
#include "../../translator/runtime/runtime.c"

#include <sys/wait.h>

#include "../../apps/sdlrender/source/picture.c"
#include "../../engine/src/font8x8.c"
#include "../../engine/src/sprite.c"

#define MAIN_ADDR UINT64_C(0x10000)
#define RECT_S (MAIN_ADDR + 0x100) /* guest SDL_Rects, 16 bytes each */
#define RECT_D (MAIN_ADDR + 0x110)
#define POINTS (MAIN_ADDR + 0x140) /* 4 points */
#define OUT (MAIN_ADDR + 0x200)    /* LockTexture's pixels and pitch */

#define ABGR8888 UINT64_C(0x16762004)
#define ARGB8888 UINT64_C(0x16362004)
#define XBGR8888 UINT64_C(0x16561804)
#define XRGB8888 UINT64_C(0x16161804)
#define STATIC_ 0
#define STREAMING 1
#define TARGET 2

#define W 1280
#define H 720
#define MOST (640 * 360 * 4) /* the largest texture here, in bytes */

static int failures;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    failures++;
}

/* ---- picture.h */

/* What the RSX's rule makes of a texel's 4 bytes in memory, for an A8R8G8B8 texture: out holds the shader's A, R, G, B. */
static void remap(uint32_t word, const uint8_t texel[4], uint8_t out[4])
{
  for (unsigned i = 0; i < 4; i++) { /* A, R, G, B, as in the word */
    const unsigned type = word >> (8 + 2 * i) & 3, from = word >> (2 * i) & 3;
    out[i] = type == 2 ? texel[from] : type == 1 ? 255 : 0;
  }
}

static int remaps(uint32_t word, unsigned a, unsigned r, unsigned g, unsigned b)
{
  static const uint8_t texel[4] = {0x11, 0x22, 0x33, 0x44};
  uint8_t out[4];
  remap(word, texel, out);
  return out[0] == a && out[1] == r && out[2] == g && out[3] == b;
}

static void values(void)
{
  static const uint8_t colour[4] = {0x11, 0x22, 0x33, 0x44};
  expect(picture_background(colour) == 0x44112233u, "the background word of the bytes R 11, G 22, B 33, A 44 is 0x44112233");
  expect(picture_pitch(1) == 64 && picture_pitch(16) == 64 && picture_pitch(17) == 128 && picture_pitch(47) == 192 &&
             picture_pitch(160) == 640 && picture_pitch(640) == 2560 && picture_pitch(1280) == 5120,
         "the pitch of widths 1, 16, 17, 47, 160, 640 and 1280: 64, 64, 128, 192, 640, 2560 and 5120");
  expect(remaps(0xaae4u, 0x11, 0x22, 0x33, 0x44), "the remap model: the identity 0xaae4 changes nothing");
  /* gcm_sys.h's example: alpha 0, red from blue, green from green, blue from red. */
  expect(remaps(2u << 10 | 3u << 2 | 2u << 12 | 2u << 4 | 2u << 14 | 1u << 6, 0, 0x44, 0x33, 0x22),
         "the remap model: the header's example swaps red and blue, with alpha 0");
  expect(remaps(PICTURE_REMAP_RGBA, 0x44, 0x11, 0x22, 0x33), "the remap word puts the bytes R, G, B, A in their places");

  sprite_vertex q[SPRITE_QUAD_VERTICES];
  static const float want[SPRITE_QUAD_VERTICES][4] = {{64, 8, 0, 0},     {64, 608, 0, 1}, {534, 8, 1, 0},
                                                      {534, 8, 1, 0}, {64, 608, 0, 1}, {534, 608, 1, 1}};
  picture_quad(q, 64, 8, 470, 600);
  int ok = 1;
  for (int i = 0; i < SPRITE_QUAD_VERTICES; i++)
    ok = ok && q[i].x == want[i][0] && q[i].y == want[i][1] && q[i].u == want[i][2] && q[i].v == want[i][3] &&
         q[i].r == 1 && q[i].g == 1 && q[i].b == 1 && q[i].a == 1;
  expect(ok, "the quad of a 470x600 box at (64, 8): its corners, the whole texture, white");
}

/* ---- What the hooks get */

enum { NONE, FB, HOOK };
static int came;                      /* the hook of the last present */
static const uint8_t *shown;          /* and its 1280x720 picture */
static uint8_t composed[W * H * 4];
static int bad_picture;               /* a picture broke guest.h's rules */

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  came = stride == W * 4 ? FB : NONE;
  shown = rgba;
}

void rt_sdl_host_picture(const rt_sdl_picture *p)
{
  came = HOOK;
  if ((uintptr_t)p->pixels % 16 || p->stride != picture_pitch(p->width) || p->x < 0 || p->y < 0 || p->x + p->w > W ||
      p->y + p->h > H || (uint32_t)p->w % p->width || (uint32_t)p->h % p->height || (uint32_t)p->w < 2 * p->width ||
      (uint32_t)p->w > 16 * p->width || (uint32_t)p->h < 2 * p->height || (uint32_t)p->h > 16 * p->height)
    bad_picture = 1;
  picture_compose(composed, p);
  shown = composed;
}

/* ---- Calls */

static uint64_t win, ren;
static uint64_t pix; /* MOST bytes of guest memory */
static int counting; /* the random part: count what the calls do to the note */
static unsigned drawn_late, noted;

static void call(guest_cpu *cpu, void (*fn)(guest_cpu *, uint64_t), uint64_t a0, uint64_t a1, uint64_t a2,
                 uint64_t a3, uint64_t a4, uint64_t a5)
{
  const sdl_renderer *r = counting ? sdl_get(ren, SDL_K_RENDERER, "test", 0) : NULL;
  const int before = r ? r->noted : 0;
  cpu->x[0] = a0;
  cpu->x[1] = a1;
  cpu->x[2] = a2;
  cpu->x[3] = a3;
  cpu->x[4] = a4;
  cpu->x[5] = a5;
  fn(cpu, MAIN_ADDR);
  if (r && before == SDL_NOTED_PICTURE && r->noted == SDL_NOTED_NOTHING)
    drawn_late++;
  if (r && before != SDL_NOTED_PICTURE && r->noted == SDL_NOTED_PICTURE)
    noted++;
}

static uint64_t arg(int32_t v)
{
  return (uint32_t)v;
}

static uint64_t rect(uint64_t at, int32_t x, int32_t y, int32_t w, int32_t h)
{
  g_st32(at, (uint32_t)x, 0);
  g_st32(at + 4, (uint32_t)y, 0);
  g_st32(at + 8, (uint32_t)w, 0);
  g_st32(at + 12, (uint32_t)h, 0);
  return at;
}

static void set_float(guest_cpu *cpu, int n, float f)
{
  uint32_t bits;
  memcpy(&bits, &f, 4);
  cpu->v[n][0] = bits;
  cpu->v[n][1] = 0;
}

static void scale(guest_cpu *cpu, float sx, float sy)
{
  set_float(cpu, 0, sx);
  set_float(cpu, 1, sy);
  call(cpu, rt_sdl_SDL_RenderSetScale, ren, 0, 0, 0, 0, 0);
}

static void colour(guest_cpu *cpu, unsigned r, unsigned g, unsigned b, unsigned a)
{
  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, r, g, b, a, 0);
}

static void clear(guest_cpu *cpu, unsigned r, unsigned g, unsigned b, unsigned a)
{
  colour(cpu, r, g, b, a);
  call(cpu, rt_sdl_SDL_RenderClear, ren, 0, 0, 0, 0, 0);
}

static void fill(guest_cpu *cpu, int32_t x, int32_t y, int32_t w, int32_t h)
{
  call(cpu, rt_sdl_SDL_RenderFillRect, ren, rect(RECT_D, x, y, w, h), 0, 0, 0, 0);
}

static void copy(guest_cpu *cpu, uint64_t t, int32_t x, int32_t y, int32_t w, int32_t h)
{
  call(cpu, rt_sdl_SDL_RenderCopy, ren, t, 0, rect(RECT_D, x, y, w, h), 0, 0);
}

static void copy_ex(guest_cpu *cpu, uint64_t t, int32_t x, int32_t y, int32_t w, int32_t h, double angle, unsigned flip)
{
  memcpy(&cpu->v[0][0], &angle, 8);
  cpu->v[0][1] = 0;
  call(cpu, rt_sdl_SDL_RenderCopyEx, ren, t, 0, rect(RECT_D, x, y, w, h), 0, flip);
}

static void target(guest_cpu *cpu, uint64_t t)
{
  call(cpu, rt_sdl_SDL_SetRenderTarget, ren, t, 0, 0, 0, 0);
}

static void viewport(guest_cpu *cpu, int32_t x, int32_t y, int32_t w, int32_t h)
{
  call(cpu, rt_sdl_SDL_RenderSetViewport, ren, w ? rect(RECT_D, x, y, w, h) : 0, 0, 0, 0, 0);
}

static void clip(guest_cpu *cpu, int32_t x, int32_t y, int32_t w, int32_t h)
{
  call(cpu, rt_sdl_SDL_RenderSetClipRect, ren, w ? rect(RECT_D, x, y, w, h) : 0, 0, 0, 0, 0);
}

static void logical(guest_cpu *cpu, int32_t w, int32_t h)
{
  call(cpu, rt_sdl_SDL_RenderSetLogicalSize, ren, arg(w), arg(h), 0, 0, 0);
}

static uint64_t texture(guest_cpu *cpu, uint64_t format, int access, int32_t w, int32_t h)
{
  call(cpu, rt_sdl_SDL_CreateTexture, ren, format, arg(access), arg(w), arg(h), 0);
  return cpu->x[0];
}

/* ---- By hand: the picture that this file draws itself */

static uint8_t want[W * H * 4];

static void want_fill(int x0, int y0, int w, int h, unsigned r, unsigned g, unsigned b, unsigned a)
{
  for (int y = y0; y < y0 + h; y++)
    for (int x = x0; x < x0 + w; x++) {
      uint8_t *o = want + (y * W + x) * 4;
      o[0] = (uint8_t)r;
      o[1] = (uint8_t)g;
      o[2] = (uint8_t)b;
      o[3] = (uint8_t)a;
    }
}

static void want_clear(unsigned r, unsigned g, unsigned b, unsigned a)
{
  want_fill(0, 0, W, H, r, g, b, a);
}

/* Texel (x, y) of the hand-made textures, all different within 16x8. Its alpha is not 255. */
static void texel_of(int x, int y, uint8_t o[4])
{
  o[0] = (uint8_t)(16 + x * 13);
  o[1] = (uint8_t)(100 + y * 17);
  o[2] = (uint8_t)(200 - x * 3 - y * 5);
  o[3] = (uint8_t)(250 - x);
}

/* The w x h texture with its corner at (x0, y0), k times wider and l times higher, inside the box (cx0, cy0) to (cx1, cy1). */
static void want_copy_in(int w, int h, int x0, int y0, int k, int l, int cx0, int cy0, int cx1, int cy1)
{
  for (int y = 0; y < h * l; y++)
    for (int x = 0; x < w * k; x++)
      if (x0 + x >= cx0 && x0 + x < cx1 && y0 + y >= cy0 && y0 + y < cy1)
        texel_of(x / k, y / l, want + ((y0 + y) * W + x0 + x) * 4);
}

static void want_copy(int w, int h, int x0, int y0, int k, int l)
{
  want_copy_in(w, h, x0, y0, k, l, 0, 0, W, H);
}

static uint64_t filled(guest_cpu *cpu, uint64_t format, int access, int w, int h)
{
  const uint64_t t = texture(cpu, format, access, w, h);
  unsigned char *p = rt_ptr(pix, (uint64_t)w * (uint64_t)h * 4);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++)
      texel_of(x, y, p + (y * w + x) * 4);
  call(cpu, rt_sdl_SDL_UpdateTexture, t, 0, pix, arg(w * 4), 0, 0);
  return t;
}

/* Presents: the frame comes through this hook and is `want`. */
static void shows(guest_cpu *cpu, int hook, const char *what)
{
  char line[200];
  came = NONE;
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  const int same = came != NONE && memcmp(shown, want, sizeof want) == 0;
  snprintf(line, sizeof line, "%s: %s", what, hook == HOOK ? "the picture hook" : "the framebuffer hook");
  expect(came == hook && same, line);
  if (came != hook)
    printf("     it came through the %s hook\n", came == HOOK ? "picture" : came == FB ? "framebuffer" : "wrong");
  if (!same)
    printf("     the picture is wrong\n");
}

static uint64_t tex;  /* 8x6 */
static uint64_t tex2; /* 5x3 */
static uint64_t tgt;  /* 16x16, a render target */

/* A clear and a copy, noted: the texture 10 times wider and 12 times higher at (100, 50), on (200, 100, 20, 77). */
static void note(guest_cpu *cpu)
{
  clear(cpu, 200, 100, 20, 77);
  copy(cpu, tex, 100, 50, 80, 72);
  want_clear(200, 100, 20, 77);
  want_copy(8, 6, 100, 50, 10, 12);
}

/* The other drawing of the state table, with its own colour. */
static void other(guest_cpu *cpu)
{
  colour(cpu, 1, 2, 3, 4);
  fill(cpu, 90, 40, 30, 20);
  want_fill(90, 40, 30, 20, 1, 2, 3, 4);
}

static void copy_on_top(guest_cpu *cpu)
{
  copy(cpu, tex2, 140, 60, 15, 9);
  want_copy(5, 3, 140, 60, 3, 3);
}

/* A clear, a fill and a copy that would fit, all into the target. */
static void draw_in_target(guest_cpu *cpu)
{
  target(cpu, tgt);
  clear(cpu, 9, 9, 9, 9);
  copy(cpu, tex2, 0, 0, 15, 9);
  fill(cpu, 0, 0, 3, 3);
  clear(cpu, 8, 8, 8, 8);
  copy(cpu, tex2, 1, 1, 10, 6);
  target(cpu, 0);
}

static void setup(guest_cpu *cpu)
{
  call(cpu, rt_c_malloc, MOST, 0, 0, 0, 0, 0);
  pix = cpu->x[0];
  call(cpu, rt_sdl_SDL_Init, 0x20, 0, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_CreateWindow, 0, 0, 0, W, H, 0);
  win = cpu->x[0];
  call(cpu, rt_sdl_SDL_CreateRenderer, win, arg(-1), 0xa, 0, 0, 0);
  ren = cpu->x[0];
}

static void states(guest_cpu *cpu)
{
  printf("state: nothing\n");
  want_clear(0, 0, 0, 0);
  shows(cpu, FB, "present, the first frame");
  copy(cpu, tex, 100, 50, 80, 72);
  want_copy(8, 6, 100, 50, 10, 12);
  shows(cpu, FB, "a copy without a clear, present");
  other(cpu);
  shows(cpu, FB, "a fill, present");
  draw_in_target(cpu);
  shows(cpu, FB, "drawing with a texture as the target, present");
  note(cpu);
  shows(cpu, HOOK, "a clear and a copy that fits, present");

  printf("state: clear noted\n");
  clear(cpu, 50, 60, 70, 80);
  clear(cpu, 200, 60, 10, 90);
  want_clear(200, 60, 10, 90);
  shows(cpu, FB, "another clear, present: the second colour");
  shows(cpu, FB, "present again: the same");
  clear(cpu, 50, 60, 70, 80);
  note(cpu);
  shows(cpu, HOOK, "another clear, a copy that fits, present: the second colour behind it");
  clear(cpu, 210, 60, 10, 91);
  want_clear(210, 60, 10, 91);
  other(cpu);
  shows(cpu, FB, "a fill with another colour, present: the clear keeps its own");
  clear(cpu, 211, 60, 10, 91);
  copy_ex(cpu, tex, 100, 50, 80, 72, 0.0, 0);
  want_clear(211, 60, 10, 91);
  want_copy(8, 6, 100, 50, 10, 12);
  shows(cpu, FB, "SDL_RenderCopyEx, present");
  clear(cpu, 212, 60, 10, 91);
  colour(cpu, 1, 1, 1, 1);
  draw_in_target(cpu);
  want_clear(212, 60, 10, 91);
  shows(cpu, FB, "drawing with a texture as the target, present: the clear");
  clear(cpu, 213, 60, 10, 91);
  draw_in_target(cpu);
  copy(cpu, tex, 100, 50, 80, 72);
  want_clear(213, 60, 10, 91);
  want_copy(8, 6, 100, 50, 10, 12);
  shows(cpu, HOOK, "drawing with a texture as the target, then the copy, present");

  printf("state: picture noted\n");
  note(cpu);
  clear(cpu, 30, 200, 10, 5);
  want_clear(30, 200, 10, 5);
  shows(cpu, FB, "a clear, present: the picture is gone");
  note(cpu);
  clear(cpu, 30, 201, 10, 5);
  copy(cpu, tex2, 140, 60, 15, 9);
  want_clear(30, 201, 10, 5);
  want_copy(5, 3, 140, 60, 3, 3);
  shows(cpu, HOOK, "a clear and another copy that fits, present: only the second picture");
  note(cpu);
  copy_on_top(cpu);
  shows(cpu, FB, "a second copy that fits, present: both");
  note(cpu);
  other(cpu);
  shows(cpu, FB, "a fill, present: the picture below it");
  shows(cpu, FB, "present again: the same");
  note(cpu);
  draw_in_target(cpu);
  shows(cpu, HOOK, "drawing with a texture as the target, present");

  printf("state: picture kept\n");
  note(cpu);
  shows(cpu, HOOK, "present");
  shows(cpu, HOOK, "present again");
  shows(cpu, HOOK, "and again");
  draw_in_target(cpu);
  shows(cpu, HOOK, "drawing with a texture as the target, present");
  other(cpu);
  shows(cpu, FB, "a fill, present: the picture below it");
  note(cpu);
  shows(cpu, HOOK, "present");
  copy_on_top(cpu);
  shows(cpu, FB, "a second copy that fits, present: both");
  note(cpu);
  shows(cpu, HOOK, "present");
  clear(cpu, 31, 200, 10, 5);
  want_clear(31, 200, 10, 5);
  shows(cpu, FB, "a clear, present: the picture is gone");
}

/* What the program changes after the copy is not in the picture, shown or drawn late. */
static void kept_values(guest_cpu *cpu)
{
  printf("after the copy\n");
  for (int late = 0; late < 2; late++) {
    note(cpu);
    colour(cpu, 5, 6, 7, 8);
    call(cpu, rt_sdl_SDL_SetRenderDrawBlendMode, ren, 1, 0, 0, 0, 0);
    viewport(cpu, 300, 200, 400, 300);
    clip(cpu, 10, 10, 50, 50);
    if (late) {
      fill(cpu, 0, 0, 400, 300);
      for (int y = 210; y < 260; y++) /* 8 of 255 over the clear, by the rule of BLEND */
        want_fill(310, y, 50, 1, (5 * 8 + 200 * 247 + 127) / 255, (6 * 8 + 100 * 247 + 127) / 255,
                  (7 * 8 + 20 * 247 + 127) / 255, 8 + 77 * 247 / 255);
    }
    shows(cpu, late ? FB : HOOK, late ? "the colour, blending, viewport and clip change, a fill" :
                                        "the colour, blending, viewport and clip change");
    call(cpu, rt_sdl_SDL_SetRenderDrawBlendMode, ren, 0, 0, 0, 0, 0);
    viewport(cpu, 0, 0, 0, 0);
    clip(cpu, 0, 0, 0, 0);

    note(cpu);
    logical(cpu, 320, 180);
    if (late) {
      colour(cpu, 1, 2, 3, 4);
      fill(cpu, 0, 0, 2, 2);
      want_fill(0, 0, 8, 8, 1, 2, 3, 4);
    }
    shows(cpu, late ? FB : HOOK, late ? "the logical size changes, a fill" : "the logical size changes");
    logical(cpu, 0, 0);

    const uint64_t t = filled(cpu, ABGR8888, STREAMING, 8, 6);
    clear(cpu, 200, 100, 20, 77);
    copy(cpu, t, 100, 50, 80, 72);
    want_clear(200, 100, 20, 77);
    want_copy(8, 6, 100, 50, 10, 12);
    call(cpu, rt_sdl_SDL_SetTextureAlphaMod, t, 128, 0, 0, 0, 0);
    call(cpu, rt_sdl_SDL_SetTextureColorMod, t, 1, 2, 3, 0, 0);
    call(cpu, rt_sdl_SDL_SetTextureBlendMode, t, 1, 0, 0, 0, 0);
    if (late)
      other(cpu);
    shows(cpu, late ? FB : HOOK, late ? "the texture's mods and blending change, a fill" : "the texture's mods and blending change");
    call(cpu, rt_sdl_SDL_DestroyTexture, t, 0, 0, 0, 0, 0);

    static const char *const how[4][2] = {{"SDL_UpdateTexture", "SDL_UpdateTexture, a fill"},
                                          {"the texture is locked and unlocked", "the texture is locked and unlocked, a fill"},
                                          {"the texture is destroyed", "the texture is destroyed, a fill"},
                                          {"the texture is drawn on", "the texture is drawn on, a fill"}};
    for (int i = 0; i < 4; i++) {
      const uint64_t u = filled(cpu, ABGR8888, i == 3 ? TARGET : STREAMING, 8, 6);
      clear(cpu, 200, 100, 20, 77);
      copy(cpu, u, 100, 50, 80, 72);
      want_clear(200, 100, 20, 77);
      want_copy(8, 6, 100, 50, 10, 12);
      if (i == 0) {
        memset(rt_ptr(pix, 192), 0xee, 192);
        call(cpu, rt_sdl_SDL_UpdateTexture, u, 0, pix, 32, 0, 0);
      } else if (i == 1) {
        call(cpu, rt_sdl_SDL_LockTexture, u, 0, OUT, OUT + 8, 0, 0);
        call(cpu, rt_sdl_SDL_UnlockTexture, u, 0, 0, 0, 0, 0); /* its buffer is all zero */
      } else if (i == 3) {
        target(cpu, u);
        clear(cpu, 9, 9, 9, 9);
        target(cpu, 0);
      }
      if (i == 2)
        call(cpu, rt_sdl_SDL_DestroyTexture, u, 0, 0, 0, 0, 0);
      if (late)
        other(cpu);
      shows(cpu, late ? FB : HOOK, how[i][late]);
      if (i != 2)
        call(cpu, rt_sdl_SDL_DestroyTexture, u, 0, 0, 0, 0, 0);
    }
  }
}

/* A clear and a w x h texture at (x, y), k times wider and l times higher. */
static void one(guest_cpu *cpu, uint64_t t, int w, int h, int x, int y, int k, int l, int hook, const char *what)
{
  clear(cpu, 10, 20, 30, 40);
  copy(cpu, t, x, y, w * k, h * l);
  want_clear(10, 20, 30, 40);
  want_copy(w, h, x, y, k, l);
  shows(cpu, hook, what);
}

static void factors(guest_cpu *cpu)
{
  printf("factors\n");
  one(cpu, tex, 8, 6, 33, 44, 1, 1, FB, "1 and 1");
  one(cpu, tex, 8, 6, 33, 44, 2, 2, HOOK, "2 and 2");
  one(cpu, tex, 8, 6, 33, 44, 16, 16, HOOK, "16 and 16");
  one(cpu, tex, 8, 6, 33, 44, 17, 17, FB, "17 and 17");
  one(cpu, tex, 8, 6, 33, 44, 2, 16, HOOK, "2 and 16");
  one(cpu, tex, 8, 6, 33, 44, 16, 3, HOOK, "16 and 3");
  one(cpu, tex, 8, 6, 33, 44, 1, 2, FB, "1 and 2");
  one(cpu, tex, 8, 6, 33, 44, 2, 1, FB, "2 and 1");
  one(cpu, tex, 8, 6, 33, 44, 16, 17, FB, "16 and 17");
  one(cpu, tex, 8, 6, 33, 44, 17, 16, FB, "17 and 16");
  one(cpu, tex2, 5, 3, 33, 44, 7, 9, HOOK, "7 and 9, an odd width");
  clear(cpu, 10, 20, 30, 40);
  copy(cpu, tex, 0, 0, 20, 12);
  want_clear(10, 20, 30, 40);
  for (int y = 0; y < 12; y++)
    for (int x = 0; x < 20; x++)
      texel_of(x * 8 / 20, y / 2, want + (y * W + x) * 4);
  shows(cpu, FB, "2.5 and 2");
  clear(cpu, 10, 20, 30, 40);
  copy(cpu, tex, 0, 0, 16, 15);
  want_clear(10, 20, 30, 40);
  for (int y = 0; y < 15; y++)
    for (int x = 0; x < 16; x++)
      texel_of(x / 2, y * 6 / 15, want + (y * W + x) * 4);
  shows(cpu, FB, "2 and 2.5");
  const uint64_t large = filled(cpu, ABGR8888, STATIC_, 640, 360);
  one(cpu, large, 640, 360, 0, 0, 2, 2, HOOK, "2 and 2 for 640x360, the largest picture");
  call(cpu, rt_sdl_SDL_DestroyTexture, large, 0, 0, 0, 0, 0);

  printf("edges\n");
  one(cpu, tex, 8, 6, 0, 300, 4, 5, HOOK, "at the left edge");
  one(cpu, tex, 8, 6, -1, 300, 4, 5, FB, "one pixel over the left edge");
  one(cpu, tex, 8, 6, W - 32, 300, 4, 5, HOOK, "at the right edge");
  one(cpu, tex, 8, 6, W - 31, 300, 4, 5, FB, "one pixel over the right edge");
  one(cpu, tex, 8, 6, 300, 0, 4, 5, HOOK, "at the top edge");
  one(cpu, tex, 8, 6, 300, -1, 4, 5, FB, "one pixel over the top edge");
  one(cpu, tex, 8, 6, 300, H - 30, 4, 5, HOOK, "at the bottom edge");
  one(cpu, tex, 8, 6, 300, H - 29, 4, 5, FB, "one pixel over the bottom edge");
}

static void views(guest_cpu *cpu)
{
  printf("the view\n");
  logical(cpu, 640, 360);
  clear(cpu, 10, 20, 30, 40);
  copy(cpu, tex, 10, 20, 8, 6);
  want_clear(10, 20, 30, 40);
  want_copy(8, 6, 20, 40, 2, 2);
  shows(cpu, HOOK, "a logical size of 640x360 makes 1 and 1 into 2 and 2");
  logical(cpu, 0, 0);
  scale(cpu, 0.5f, 1.0f);
  clear(cpu, 10, 20, 30, 40);
  copy(cpu, tex, 20, 20, 16, 12);
  want_clear(10, 20, 30, 40);
  want_copy(8, 6, 10, 20, 1, 2);
  shows(cpu, FB, "a scale of 0.5 across makes 2 and 2 into 1 and 2");
  scale(cpu, 1.0f, 1.0f);
  viewport(cpu, 200, 100, 24, 24);
  clear(cpu, 10, 20, 30, 40);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, 0, 0, 0, 0);
  want_clear(10, 20, 30, 40);
  want_copy(8, 6, 200, 100, 3, 4);
  shows(cpu, HOOK, "the whole of a viewport of 24x24 (dstrect NULL)");
  clear(cpu, 10, 20, 30, 40);
  copy(cpu, tex, 1, 0, 24, 24);
  want_clear(10, 20, 30, 40);
  want_copy_in(8, 6, 201, 100, 3, 4, 200, 100, 224, 124);
  shows(cpu, FB, "the viewport cuts one column off");
  viewport(cpu, 0, 0, 0, 0);
  clip(cpu, 50, 60, 24, 24);
  one(cpu, tex, 8, 6, 50, 60, 3, 4, HOOK, "a clip rect just as large");
  clear(cpu, 10, 20, 30, 40);
  copy(cpu, tex, 50, 59, 24, 24);
  want_clear(10, 20, 30, 40);
  want_copy_in(8, 6, 50, 59, 3, 4, 50, 60, 74, 84);
  shows(cpu, FB, "the clip rect cuts one row off");
  clip(cpu, 0, 0, 0, 0);

  printf("the texture\n");
  clear(cpu, 10, 20, 30, 40);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, rect(RECT_S, 0, 0, 8, 6), rect(RECT_D, 50, 60, 24, 24), 0, 0);
  want_clear(10, 20, 30, 40);
  want_copy(8, 6, 50, 60, 3, 4);
  shows(cpu, HOOK, "a srcrect that is the whole texture");
  clear(cpu, 10, 20, 30, 40);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, rect(RECT_S, 0, 0, 4, 6), rect(RECT_D, 50, 60, 24, 24), 0, 0);
  want_clear(10, 20, 30, 40);
  for (int y = 0; y < 24; y++)
    for (int x = 0; x < 24; x++)
      texel_of(x / 6, y / 4, want + ((60 + y) * W + 50 + x) * 4);
  shows(cpu, FB, "a srcrect that is half of it");
  static const uint64_t formats[4] = {ABGR8888, ARGB8888, XBGR8888, XRGB8888};
  static const char *const names[4] = {"ABGR8888", "ARGB8888", "XBGR8888: alpha 255", "XRGB8888: alpha 255"};
  for (int i = 0; i < 4; i++) {
    const uint64_t t = filled(cpu, formats[i], STATIC_, 8, 6);
    clear(cpu, 10, 20, 30, 40);
    copy(cpu, t, 50, 60, 24, 24);
    want_clear(10, 20, 30, 40);
    want_copy(8, 6, 50, 60, 3, 4);
    for (int y = 60; y < 84; y++)
      for (int x = 50; x < 74; x++) {
        uint8_t *o = want + (y * W + x) * 4, red = o[0];
        if (i & 1) { /* the same bytes, B first */
          o[0] = o[2];
          o[2] = red;
        }
        if (i >= 2)
          o[3] = 255;
      }
    shows(cpu, i < 2 ? HOOK : FB, names[i]);
    call(cpu, rt_sdl_SDL_DestroyTexture, t, 0, 0, 0, 0, 0);
  }
  static const char *const plain[4] = {"blending", "an alpha mod of 254", "a colour mod of 254", "none of them any more"};
  for (int i = 0; i < 4; i++) {
    call(cpu, rt_sdl_SDL_SetTextureBlendMode, tex, i == 0, 0, 0, 0, 0);
    call(cpu, rt_sdl_SDL_SetTextureAlphaMod, tex, i == 1 ? 254 : 255, 0, 0, 0, 0);
    call(cpu, rt_sdl_SDL_SetTextureColorMod, tex, 255, i == 2 ? 254 : 255, 255, 0, 0);
    clear(cpu, 10, 20, 30, 40);
    copy(cpu, tex, 50, 60, 24, 24);
    want_clear(10, 20, 30, 40);
    want_copy(8, 6, 50, 60, 3, 4);
    for (int y = 60; y < 84; y++)
      for (int x = 50; x < 74; x++) {
        uint8_t *o = want + (y * W + x) * 4;
        const unsigned a = o[3], na = 255 - a;
        if (i == 0) {
          o[0] = (uint8_t)((o[0] * a + 10 * na + 127) / 255);
          o[1] = (uint8_t)((o[1] * a + 20 * na + 127) / 255);
          o[2] = (uint8_t)((o[2] * a + 30 * na + 127) / 255);
          o[3] = (uint8_t)(a + 40 * na / 255);
        } else if (i == 1) {
          o[3] = (uint8_t)(a * 254 / 255);
        } else if (i == 2) {
          o[1] = (uint8_t)(o[1] * 254 / 255);
        }
      }
    shows(cpu, i < 3 ? FB : HOOK, plain[i]);
  }
}

static void ends(guest_cpu *cpu)
{
  printf("the end of the renderer\n");
  note(cpu);
  came = NONE;
  call(cpu, rt_sdl_SDL_DestroyRenderer, ren, 0, 0, 0, 0, 0);
  expect(came == NONE, "a noted picture is not shown");
  call(cpu, rt_sdl_SDL_CreateRenderer, win, arg(-1), 0xa, 0, 0, 0);
  ren = cpu->x[0];
  want_clear(0, 0, 0, 0);
  shows(cpu, FB, "a new renderer's first frame");
  expect(!bad_picture, "every picture followed guest.h: alignment, stride, box and factors");
}

/* ---- Random calls, in two processes */

#define FRAMES 300 /* calls of play_frame; some present twice */
#define SLOTS 6
#define ENOUGH 60 /* "many" */

typedef struct {
  uint64_t hash, clock;
  uint32_t kind; /* bit 0: the picture hook; bit 1: a picture was drawn late since the last present; bit 2: one was noted */
  uint32_t last;
} record;

static uint32_t seed;

/* 0 to n - 1. */
static int rnd(int n)
{
  seed ^= seed << 13;
  seed ^= seed >> 17;
  seed ^= seed << 5;
  return (int)((seed >> 8) % (uint32_t)n);
}

/* The next 8 random numbers, drawn in order; pick(k, n) is number k as 0 to n - 1. C does not say in which order a call's
 * arguments are worked out, so no call has two rnd()s among them. */
static int drawn[8];

static void draw(void)
{
  for (int i = 0; i < 8; i++)
    drawn[i] = rnd(1 << 24);
}

static int pick(int k, int n)
{
  return drawn[k] % n;
}

static struct {
  uint64_t t;
  int w, h, access;
} slot[SLOTS];

/* 8 bytes at a time, little-endian on every host. */
static uint64_t hash_of(const uint8_t *p, size_t n)
{
  uint64_t h = UINT64_C(14695981039346656037);
  for (size_t i = 0; i < n; i += 8) {
    uint64_t w;
    memcpy(&w, p + i, 8);
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    w = __builtin_bswap64(w);
#endif
    h = (h ^ w) * UINT64_C(1099511628211);
    h ^= h >> 32;
  }
  return h;
}

static void random_pixels(int bytes)
{
  unsigned char *p = rt_ptr(pix, (uint64_t)bytes);
  for (int i = 0; i < bytes; i += 4) {
    const uint32_t v = (uint32_t)rnd(1 << 24) * 257u;
    p[i] = (unsigned char)v;
    p[i + 1] = (unsigned char)(v >> 8);
    p[i + 2] = (unsigned char)(v >> 16);
    p[i + 3] = (unsigned char)(v >> 24);
  }
}

static void new_slot(guest_cpu *cpu, int i)
{
  static const int sizes[8][2] = {{8, 6}, {47, 50}, {160, 120}, {2, 2}, {17, 9}, {64, 36}, {1, 1}, {320, 180}};
  static const uint64_t formats[8] = {ABGR8888, ABGR8888, ABGR8888, ARGB8888, ARGB8888, ABGR8888, XBGR8888, XRGB8888};
  const int s = rnd(8), f = rnd(14); /* one in seven has an X format */
  slot[i].w = sizes[s][0];
  slot[i].h = sizes[s][1];
  slot[i].access = rnd(3);
  slot[i].t = texture(cpu, formats[f < 12 ? f % 6 : f - 6], slot[i].access, slot[i].w, slot[i].h);
  random_pixels(slot[i].w * slot[i].h * 4);
  call(cpu, rt_sdl_SDL_UpdateTexture, slot[i].t, 0, pix, arg(slot[i].w * 4), 0, 0);
}

static void random_colour(guest_cpu *cpu)
{
  draw();
  colour(cpu, (unsigned)pick(0, 256), (unsigned)pick(1, 256), (unsigned)pick(2, 256), pick(3, 3) ? 255 : (unsigned)pick(4, 256));
}

/* A copy with whole factors, mostly within range and on the screen. */
static void random_fit(guest_cpu *cpu)
{
  const int i = rnd(SLOTS), fits = rnd(4);
  int k = fits ? 2 + rnd(5) : 1 + rnd(17), l = rnd(2) ? k : 1 + rnd(17);
  while (fits && k > 2 && slot[i].w * k > W)
    k--;
  while (fits && l > 2 && slot[i].h * l > H)
    l--;
  const int w = slot[i].w * k, h = slot[i].h * l;
  draw();
  copy(cpu, slot[i].t, w < W ? pick(0, W - w + 1) : 0, h < H ? pick(1, H - h + 1) : 0, w, h);
}

static void random_call(guest_cpu *cpu)
{
  const int i = rnd(SLOTS), x = rnd(1200) - 20, y = rnd(700) - 20;
  const int what = rnd(14);
  draw();
  switch (what) {
  case 0:
    random_colour(cpu); /* draws again */
    fill(cpu, x, y, 1 + pick(5, 300), 1 + pick(6, 200));
    break;
  case 1:
    call(cpu, rt_sdl_SDL_SetRenderDrawBlendMode, ren, (uint64_t)rnd(2), 0, 0, 0, 0);
    break;
  case 2:
    call(cpu, rt_sdl_SDL_RenderDrawLine, ren, arg(x), arg(y), arg(pick(0, W)), arg(pick(1, H)), 0);
    break;
  case 3:
    call(cpu, rt_sdl_SDL_RenderDrawRect, ren, rect(RECT_D, x, y, 1 + pick(0, 200), 1 + pick(1, 200)), 0, 0, 0, 0);
    break;
  case 4:
    for (unsigned n = 0; n < 8; n++)
      g_st32(POINTS + n * 4, (uint32_t)pick((int)n, 700), 0);
    call(cpu, rt_sdl_SDL_RenderDrawPoints, ren, POINTS, 4, 0, 0, 0);
    break;
  case 5: /* any part to any box */
    call(cpu, rt_sdl_SDL_RenderCopy, ren, slot[i].t,
         pick(0, 2) ? rect(RECT_S, pick(1, 9) - 1, pick(2, 9) - 1, 1 + pick(3, 40), 1 + pick(4, 40)) : 0,
         rect(RECT_D, x, y, 1 + pick(5, 400), 1 + pick(6, 300)), 0, 0);
    break;
  case 6:
    copy_ex(cpu, slot[i].t, x, y, 1 + pick(0, 200), 1 + pick(1, 150), (double)pick(2, 360), (unsigned)pick(3, 4));
    break;
  case 7: { /* drawing with a texture as the target, which may be destroyed there */
    int t = 0;
    while (t < SLOTS && slot[t].access != TARGET)
      t++;
    if (t == SLOTS)
      break;
    target(cpu, slot[t].t);
    if (rnd(2)) {
      random_colour(cpu);
      call(cpu, rt_sdl_SDL_RenderClear, ren, 0, 0, 0, 0, 0);
    }
    fill(cpu, pick(0, 20), pick(1, 20), 1 + pick(2, 20), 1 + pick(3, 20));
    if (i != t)
      copy(cpu, slot[i].t, 0, 0, slot[i].w * 2, slot[i].h * 2);
    if (rnd(4) == 0) {
      call(cpu, rt_sdl_SDL_DestroyTexture, slot[t].t, 0, 0, 0, 0, 0);
      new_slot(cpu, t);
    } else {
      target(cpu, 0);
    }
    break;
  }
  case 8:
    random_pixels(64);
    call(cpu, rt_sdl_SDL_UpdateTexture, slot[i].t, rect(RECT_S, pick(0, 9) - 1, pick(1, 9) - 1, 4, 4), pix, 16, 0, 0);
    break;
  case 9:
    if (slot[i].access != STREAMING)
      break;
    call(cpu, rt_sdl_SDL_LockTexture, slot[i].t, 0, OUT, OUT + 8, 0, 0);
    g_st32(g_ld64(OUT, 0), (uint32_t)rnd(1 << 24), 0);
    if (rnd(2))
      fill(cpu, x, y, 20, 20);
    call(cpu, rt_sdl_SDL_UnlockTexture, slot[i].t, 0, 0, 0, 0, 0);
    break;
  case 10: {
    const int plain = rnd(5);
    call(cpu, rt_sdl_SDL_SetTextureAlphaMod, slot[i].t, plain ? 255 : (uint64_t)rnd(256), 0, 0, 0, 0);
    call(cpu, rt_sdl_SDL_SetTextureColorMod, slot[i].t, plain ? 255 : (uint64_t)rnd(256), 255, 255, 0, 0);
    call(cpu, rt_sdl_SDL_SetTextureBlendMode, slot[i].t, plain ? 0 : (uint64_t)rnd(2), 0, 0, 0, 0);
    break;
  }
  case 11:
    call(cpu, rt_sdl_SDL_DestroyTexture, slot[i].t, 0, 0, 0, 0, 0);
    new_slot(cpu, i);
    break;
  case 12:
    random_fit(cpu);
    break;
  default:
    random_colour(cpu);
    call(cpu, rt_sdl_SDL_RenderClear, ren, 0, 0, 0, 0, 0);
    if (rnd(2))
      random_fit(cpu);
  }
}

static void random_view(guest_cpu *cpu)
{
  static const float scales[4] = {0.5f, 1.5f, 2.0f, 3.0f};
  draw();
  switch (pick(4, 4)) {
  case 0:
    viewport(cpu, pick(0, 200) - 20, pick(1, 200) - 20, 300 + pick(2, 1000), 300 + pick(3, 500));
    break;
  case 1:
    clip(cpu, pick(0, 200) - 20, pick(1, 200) - 20, 300 + pick(2, 1000), 300 + pick(3, 500));
    break;
  case 2:
    scale(cpu, scales[pick(0, 4)], scales[pick(1, 4)]);
    break;
  default:
    logical(cpu, 320 + 160 * pick(0, 4), 180 + 90 * pick(1, 4));
  }
}

static void present(guest_cpu *cpu, int out, int last)
{
  record r;
  memset(&r, 0, sizeof r);
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  r.hash = hash_of(shown, sizeof composed);
  r.clock = sdl_clock;
  r.kind = (came == HOOK ? 1u : 0u) | (drawn_late ? 2u : 0u) | (noted ? 4u : 0u);
  r.last = (uint32_t)last;
  drawn_late = noted = 0;
  if (write(out, &r, sizeof r) != (ssize_t)sizeof r)
    _exit(1);
}

static void play(guest_cpu *cpu, int out)
{
  seed = 0x2042u;
  for (int i = 0; i < SLOTS; i++)
    new_slot(cpu, i);
  counting = 1;
  for (int f = 0; f < FRAMES; f++) {
    if (rnd(4)) { /* the whole screen again */
      logical(cpu, 0, 0);
      clip(cpu, 0, 0, 0, 0);
    }
    if (rnd(5) == 0)
      random_view(cpu);
    if (rnd(10)) {
      random_colour(cpu);
      call(cpu, rt_sdl_SDL_RenderClear, ren, 0, 0, 0, 0, 0);
    }
    if (rnd(10))
      random_fit(cpu);
    if (rnd(5) < 3)
      for (int n = rnd(4); n >= 0; n--)
        random_call(cpu);
    if (rnd(6) == 0)
      present(cpu, out, 0);
    present(cpu, out, f == FRAMES - 1);
  }
}

static int read_record(int in, record *r)
{
  size_t have = 0;
  while (have < sizeof *r) {
    const ssize_t n = read(in, (char *)r + have, sizeof *r - have);
    if (n <= 0)
      return 0;
    have += (size_t)n;
  }
  return 1;
}

static void random_calls(guest_cpu *cpu)
{
  printf("random calls, with noting and without\n");
  fflush(stdout);
  int fd[2][2], ok = 1;
  pid_t pid[2];
  for (int i = 0; i < 2; i++) {
    if (pipe(fd[i]) != 0 || (pid[i] = fork()) < 0) {
      expect(0, "two child processes");
      return;
    }
    if (pid[i] == 0) {
      for (int k = 0; k <= i; k++)
        close(fd[k][0]);
      sdl_noting = i == 0;
      play(cpu, fd[i][1]);
      _exit(bad_picture);
    }
    close(fd[i][1]);
  }
  unsigned n = 0, hook = 0, late = 0, never = 0, without = 0, differ = 0;
  uint64_t all = 0;
  record a, b;
  do {
    if (!read_record(fd[0][0], &a) || !read_record(fd[1][0], &b)) {
      ok = 0;
      break;
    }
    n++;
    hook += a.kind & 1;
    late += a.kind >> 1 & 1;
    never += a.kind == 0;
    without += b.kind != 0;
    if (a.hash != b.hash || a.clock != b.clock || a.last != b.last) {
      if (!differ++)
        printf("     frame %u is the first that differs\n", n);
    }
    all = (all ^ a.hash) * UINT64_C(1099511628211);
  } while (!a.last);
  for (int i = 0; i < 2; i++) {
    int status = 1;
    close(fd[i][0]);
    ok = waitpid(pid[i], &status, 0) == pid[i] && status == 0 && ok;
  }
  expect(ok, "both ran to the end, and every picture followed guest.h");
  printf("     %u frames: %u through the picture hook, %u with a picture drawn late, %u with none noted; hash %016llx\n", n,
         hook, late, never, (unsigned long long)all);
  expect(hook >= ENOUGH && late >= ENOUGH && never >= ENOUGH, "many of each");
  expect(without == 0, "without noting no picture is noted");
  expect(ok && differ == 0, "every frame and its time are the same in both");
}

/* The guest program's main. */
static void guest_main(guest_cpu *cpu)
{
  setup(cpu);
  random_calls(cpu); /* first: the children start from a new renderer */
  tex = filled(cpu, ABGR8888, STATIC_, 8, 6);
  tex2 = filled(cpu, ABGR8888, STATIC_, 5, 3);
  tgt = texture(cpu, ABGR8888, TARGET, 16, 16);
  states(cpu);
  kept_values(cpu);
  factors(cpu);
  views(cpu);
  ends(cpu);
  cpu->x[0] = (uint64_t)failures;
  cpu->pc = RT_RET_MAIN;
}

static const unsigned char segment_bytes[0x1000];
static const rt_segment segments[] = {{MAIN_ADDR, sizeof segment_bytes, sizeof segment_bytes, segment_bytes, 5}};
static const rt_chunk chunks[] = {{MAIN_ADDR, MAIN_ADDR + 4, guest_main}};
static const rt_program program = {segments, 1, NULL, 0, segment_bytes, chunks, 1, MAIN_ADDR, 0, 0};

int main(void)
{
  static guest_cpu cpu;
  values();
  printf("the guest program:\n");
  fflush(stdout);
  rt_start(&cpu, &program); /* exits with the number of failed checks */
}
