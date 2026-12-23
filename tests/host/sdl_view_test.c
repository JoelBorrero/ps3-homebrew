/* Host test for ticket 035's SDL2 wrappers (translator/runtime/sdl.c): rotated and flipped copies, the view (scale,
 * logical size, viewport, clip rect), render targets, points, lines, outlines, colour mod and the queries. No SDL is
 * involved. As in sdl_wrappers_test.c, the wrappers run inside a hand-made guest program started through rt_start, and
 * the picture is read through the framebuffer hook. Each expected picture below is drawn in characters and was worked
 * out by hand from the rules in docs/translator.md, "SDL2 render part 2 (035)"; the comments give the working. The
 * calls that must stop (exit 3) run in a child process, with stderr closed. tests/big-endian/sdl_view_test.c runs the
 * same file on a big-endian CPU. Prints what it checks; exits 0 only when every check passes. */
#define _POSIX_C_SOURCE 200809L
#define RT_NX_HOST_FRAMEBUFFER
#include "../../translator/runtime/runtime.c"

#include <sys/wait.h>

#define MAIN_ADDR UINT64_C(0x10000)
#define RECT_S (MAIN_ADDR + 0x100) /* guest SDL_Rects, 16 bytes each */
#define RECT_D (MAIN_ADDR + 0x110)
#define CENTER (MAIN_ADDR + 0x120) /* an SDL_Point */
#define RECTS (MAIN_ADDR + 0x140)  /* an array of up to 4 rects, or 8 points */
#define OUT (MAIN_ADDR + 0x200)    /* 4 ints for the queries */
#define PIX (MAIN_ADDR + 0x400)    /* guest pixel data for UpdateTexture */
#define GARBAGE UINT64_C(0xdeadbeef00000000) /* upper register bits the caller leaves undefined */

#define ABGR8888 UINT64_C(0x16762004)
#define ARGB8888 UINT64_C(0x16362004)
#define STATIC_ 0
#define STREAMING 1
#define TARGET 2

static int failures;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    failures++;
}

static const uint8_t *fb;
static uint32_t fb_stride;

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  fb = rgba;
  fb_stride = stride;
}

static uint64_t win, ren;
static uint64_t tex;  /* 3x2, NONE: the texels A B C over D E F */
static uint64_t tgt;  /* 8x8, a render target */

static void call(guest_cpu *cpu, void (*fn)(guest_cpu *, uint64_t), uint64_t a0, uint64_t a1, uint64_t a2,
                 uint64_t a3, uint64_t a4, uint64_t a5)
{
  cpu->x[0] = a0;
  cpu->x[1] = a1;
  cpu->x[2] = a2;
  cpu->x[3] = a3;
  cpu->x[4] = a4;
  cpu->x[5] = a5;
  fn(cpu, MAIN_ADDR);
}

/* A negative int as a caller may leave it: garbage above its 32 bits. */
static uint64_t arg(int32_t v)
{
  return GARBAGE | (uint32_t)v;
}

static void rect(uint64_t at, int32_t x, int32_t y, int32_t w, int32_t h)
{
  g_st32(at, (uint32_t)x, 0);
  g_st32(at + 4, (uint32_t)y, 0);
  g_st32(at + 8, (uint32_t)w, 0);
  g_st32(at + 12, (uint32_t)h, 0);
}

static void point(uint64_t at, int32_t x, int32_t y)
{
  g_st32(at, (uint32_t)x, 0);
  g_st32(at + 4, (uint32_t)y, 0);
}

/* ---- Pictures in characters: '.' the background, 'A' to 'F' the texels, '#' the solid draw colour, '1' the blended
 * draw colour drawn once over the background. */

static void colour_of(char c, unsigned rgba[4])
{
  static const unsigned dot[4] = {0, 0, 0, 255}, solid[4] = {250, 240, 230, 255}, once[4] = {100, 50, 25, 255};
  if (c >= 'A' && c <= 'F') {
    const unsigned i = (unsigned)(c - 'A');
    rgba[0] = 16 + 8 * i;
    rgba[1] = 100 + i;
    rgba[2] = 200 - 3 * i;
    rgba[3] = 255;
    return;
  }
  memcpy(rgba, c == '#' ? solid : c == '1' ? once : dot, sizeof dot);
}

static int px(int x, int y, unsigned r, unsigned g, unsigned b, unsigned a)
{
  const uint8_t *p = fb + (size_t)y * fb_stride + (size_t)x * 4;
  return p[0] == r && p[1] == g && p[2] == b && p[3] == a;
}

static int is(int x, int y, char c)
{
  unsigned e[4];
  colour_of(c, e);
  return px(x, y, e[0], e[1], e[2], e[3]);
}

/* Presents, and checks the screen from (x, y): one string per row, rows separated by '/'. Nothing else is looked at,
 * so each picture has a border of background around what is drawn. */
static void shows(guest_cpu *cpu, int x, int y, const char *rows, const char *what)
{
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  int ok = 1, cx = x, cy = y;
  for (const char *p = rows; *p; p++) {
    if (*p == '/') {
      cx = x;
      cy++;
    } else {
      ok = ok && is(cx++, cy, *p);
    }
  }
  expect(ok, what);
  if (ok)
    return;
  cx = x;
  cy = y;
  printf("     want %s\n     got  ", rows);
  for (const char *p = rows; *p; p++) {
    if (*p == '/') {
      putchar('/');
      cx = x;
      cy++;
      continue;
    }
    const char *c = ".ABCDEF#1";
    while (*c && !is(cx, cy, *c))
      c++;
    putchar(*c ? *c : '?');
    cx++;
  }
  putchar('\n');
}

/* ---- Short names for the calls */

static void set_float(guest_cpu *cpu, int n, float f)
{
  uint32_t bits;
  memcpy(&bits, &f, 4);
  cpu->v[n][0] = GARBAGE | bits;
  cpu->v[n][1] = GARBAGE;
}

static void scale(guest_cpu *cpu, float sx, float sy)
{
  set_float(cpu, 0, sx);
  set_float(cpu, 1, sy);
  call(cpu, rt_sdl_SDL_RenderSetScale, ren, 0, 0, 0, 0, 0);
}

static void viewport(guest_cpu *cpu, int32_t x, int32_t y, int32_t w, int32_t h)
{
  rect(RECT_D, x, y, w, h);
  call(cpu, rt_sdl_SDL_RenderSetViewport, ren, RECT_D, 0, 0, 0, 0);
}

static void clip(guest_cpu *cpu, int32_t x, int32_t y, int32_t w, int32_t h)
{
  rect(RECT_D, x, y, w, h);
  call(cpu, rt_sdl_SDL_RenderSetClipRect, ren, RECT_D, 0, 0, 0, 0);
}

static void target(guest_cpu *cpu, uint64_t t)
{
  call(cpu, rt_sdl_SDL_SetRenderTarget, ren, t, 0, 0, 0, 0);
}

static void logical(guest_cpu *cpu, int32_t w, int32_t h)
{
  call(cpu, rt_sdl_SDL_RenderSetLogicalSize, ren, arg(w), arg(h), 0, 0, 0);
}

static void clear(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, 0, 0, 0, 255, 0);
  call(cpu, rt_sdl_SDL_RenderClear, ren, 0, 0, 0, 0, 0);
}

/* The next drawing is '#', written as it is. */
static void solid(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_SetRenderDrawBlendMode, ren, 0, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, 250, 240, 230, 255, 0);
}

/* The next drawing is 200, 100, 50, 128 under BLEND. Once over the background: R (200*128 + 0*127 + 127) / 255 = 100,
 * G (100*128 + 127) / 255 = 50, B (50*128 + 127) / 255 = 25, A 128 + 255*127/255 = 255, which is '1'. A second time
 * would give R (200*128 + 100*127 + 127) / 255 = 150: a pixel drawn twice shows. */
static void blended(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_SetRenderDrawBlendMode, ren, 1, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, 200, 100, 50, 128, 0);
}

/* The screen with its first view, cleared; the next drawing is '#'. */
static void fresh(guest_cpu *cpu)
{
  target(cpu, 0);
  scale(cpu, 1.0f, 1.0f);
  call(cpu, rt_sdl_SDL_RenderSetViewport, ren, 0, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_RenderSetClipRect, ren, 0, 0, 0, 0, 0);
  clear(cpu);
  solid(cpu);
}

static void fill(guest_cpu *cpu, int32_t x, int32_t y, int32_t w, int32_t h)
{
  rect(RECT_D, x, y, w, h);
  call(cpu, rt_sdl_SDL_RenderFillRect, ren, RECT_D, 0, 0, 0, 0);
}

static void fill_all(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_RenderFillRect, ren, 0, 0, 0, 0, 0);
}

static void line(guest_cpu *cpu, int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
  call(cpu, rt_sdl_SDL_RenderDrawLine, ren, arg(x1), arg(y1), arg(x2), arg(y2), 0);
}

static void outline(guest_cpu *cpu, int32_t x, int32_t y, int32_t w, int32_t h)
{
  rect(RECT_D, x, y, w, h);
  call(cpu, rt_sdl_SDL_RenderDrawRect, ren, RECT_D, 0, 0, 0, 0);
}

/* RenderCopyEx; src and center are guest addresses or 0. */
static void copy_ex(guest_cpu *cpu, uint64_t t, uint64_t src, int32_t x, int32_t y, int32_t w, int32_t h, double angle,
                    uint64_t center, unsigned flip)
{
  rect(RECT_D, x, y, w, h);
  memcpy(&cpu->v[0][0], &angle, 8);
  cpu->v[0][1] = GARBAGE;
  call(cpu, rt_sdl_SDL_RenderCopyEx, ren, t, src, RECT_D, center, GARBAGE | flip);
}

static void turned(guest_cpu *cpu, int32_t x, int32_t y, double angle, unsigned flip)
{
  copy_ex(cpu, tex, 0, x, y, 3, 2, angle, 0, flip);
}

/* ---- The checks */

static void setup(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_Init, 0x20, 0, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_CreateWindow, 0, 0, 0, 1280, 720, 0);
  win = cpu->x[0];
  call(cpu, rt_sdl_SDL_CreateRenderer, win, arg(-1), GARBAGE | 0xa, 0, 0, 0);
  ren = cpu->x[0];
  expect(ren != 0, "SDL_CreateRenderer(ACCELERATED | TARGETTEXTURE): a handle");
  call(cpu, rt_sdl_SDL_CreateTexture, ren, ABGR8888, STATIC_, 3, 2, 0);
  tex = cpu->x[0];
  unsigned char *p = rt_ptr(PIX, 24);
  for (int i = 0; i < 6; i++) {
    unsigned c[4];
    colour_of((char)('A' + i), c);
    for (int k = 0; k < 4; k++)
      p[i * 4 + k] = (unsigned char)c[k];
  }
  call(cpu, rt_sdl_SDL_UpdateTexture, tex, 0, PIX, 12, 0, 0);
  call(cpu, rt_sdl_SDL_CreateTexture, ren, ARGB8888, GARBAGE | TARGET, 8, 8, 0);
  tgt = cpu->x[0];
  expect(tgt != 0, "SDL_CreateTexture(SDL_TEXTUREACCESS_TARGET): a handle");
}

static void rotation(guest_cpu *cpu)
{
  fresh(cpu);
  turned(cpu, 10, 10, 0.0, 0);
  expect(cpu->x[0] == 0, "RenderCopyEx returns 0");
  shows(cpu, 9, 9, "...../.ABC./.DEF./.....", "angle 0: the texture as it is");

  /* The 3x2 rect at (10, 10) turns around (11.5, 11). For pixel (x, y): dx = x - 11, dy = y - 10.5.
   * 90: u = 1.5 + dy = y - 9 and v = 1 - dx = 12 - x, whole numbers, on the texel edges. u is in [0, 3) for y = 9, 10,
   * 11 (columns 0, 1, 2) and v in [0, 2) for x = 12, 11 (rows 0, 1). */
  fresh(cpu);
  turned(cpu, 10, 10, 90.0, 0);
  shows(cpu, 10, 8, "..../.DA./.EB./.FC./....", "90 degrees: a 3x2 rect becomes 2x3, clockwise");
  /* 180: u = 1.5 - dx = 12.5 - x, v = 1 - dy = 11.5 - y. */
  fresh(cpu);
  turned(cpu, 10, 10, 180.0, 0);
  shows(cpu, 9, 9, "...../.FED./.CBA./.....", "180 degrees");
  /* 270: u = 1.5 - dy = 12 - y (y = 12, 11, 10 give 0, 1, 2), v = 1 + dx = x - 10 (x = 10, 11 give 0, 1). */
  fresh(cpu);
  turned(cpu, 10, 10, 270.0, 0);
  shows(cpu, 9, 9, "..../.CF./.BE./.AD./....", "270 degrees");
  fresh(cpu);
  turned(cpu, 10, 10, -90.0, 0);
  shows(cpu, 9, 9, "..../.CF./.BE./.AD./....", "-90 degrees is 270");
  fresh(cpu);
  turned(cpu, 10, 10, 360000000090.0, 0); /* 90 + 360 * 10^9 */
  shows(cpu, 10, 8, "..../.DA./.EB./.FC./....", "90 degrees plus a thousand million turns is exactly 90");

  fresh(cpu);
  turned(cpu, 10, 10, 0.0, 1);
  shows(cpu, 9, 9, "...../.CBA./.FED./.....", "SDL_FLIP_HORIZONTAL");
  fresh(cpu);
  turned(cpu, 10, 10, 0.0, 2);
  shows(cpu, 9, 9, "...../.DEF./.ABC./.....", "SDL_FLIP_VERTICAL");
  fresh(cpu);
  turned(cpu, 10, 10, 0.0, 3);
  shows(cpu, 9, 9, "...../.FED./.CBA./.....", "both flips");
  /* The 90 degree picture with column 2 - floor(u). */
  fresh(cpu);
  turned(cpu, 10, 10, 90.0, 1);
  shows(cpu, 10, 8, "..../.FC./.EB./.DA./....", "SDL_FLIP_HORIZONTAL at 90 degrees: flipped, then turned");

  /* Around the rect's own corner (20, 20): dx = x - 19.5, dy = y - 19.5; u = dy (y = 20, 21, 22 give 0, 1, 2),
   * v = -dx (x = 19 gives 0.5, x = 18 gives 1.5). */
  fresh(cpu);
  point(CENTER, 0, 0);
  copy_ex(cpu, tex, 0, 20, 20, 3, 2, 90.0, CENTER, 0);
  shows(cpu, 17, 19, "..../.DA./.EB./.FC./....", "90 degrees around the rect's corner");

  /* Scale (2, 1): the rect (5, 5) 3x2 is 6x2 pixels at (10, 5), around (13, 6). dx = x - 12.5, dy = y - 5.5.
   * u = 3 + dy * 2 = 2y - 8: y = 4, 5, 6 give columns 0, 2, 4, texels 0, 1, 2. v = 1 - dx / 2 = 7.25 - x / 2:
   * x = 11, 12 give 1.75 and 1.25, x = 13, 14 give 0.75 and 0.25. */
  fresh(cpu);
  scale(cpu, 2.0f, 1.0f);
  turned(cpu, 5, 5, 90.0, 0);
  shows(cpu, 10, 3, "....../.DDAA./.EEBB./.FFCC./......", "90 degrees at scale (2, 1): turned first, then scaled");

  /* One texel over 4x4 at (30, 30), 45 degrees around (32, 32): dx and dy are halves, and a pixel is inside when
   * |dx + dy| and |dx - dy| are below 2 / 0.7071 = 2.83, so when |dx| + |dy| <= 2. */
  fresh(cpu);
  rect(RECT_S, 0, 0, 1, 1);
  copy_ex(cpu, tex, RECT_S, 30, 30, 4, 4, 45.0, 0, 0);
  shows(cpu, 29, 29, "....../..AA../.AAAA./.AAAA./..AA../......", "45 degrees");
  /* The same, seen through a clip rect from x = 32 on. */
  fresh(cpu);
  clip(cpu, 32, 0, 100, 100);
  copy_ex(cpu, tex, RECT_S, 30, 30, 4, 4, 45.0, 0, 0);
  shows(cpu, 29, 29, "....../...A../...AA./...AA./...A../......", "45 degrees, cut by a clip rect");

  /* One texel over 8x2 at (40, 40), 30 degrees around (44, 41): dx = x - 43.5, dy = y - 40.5. Inside when dx is in
   * (1.732 dy - 2, 1.732 dy + 2) (from v) and in [-4.619 - 0.577 dy, 4.619 - 0.577 dy) (from u).
   * dy = 0.5: -0.5 to 2.5, x = 43 to 46. dy = 1.5: 1.5 to 3.5, x = 45 to 47. dy = 2.5: 2.5, x = 46. dy = 3.5: none.
   * The other half is the mirror image: dy = -0.5: x = 41 to 44; -1.5: x = 40 to 42; -2.5: x = 41. */
  fresh(cpu);
  copy_ex(cpu, tex, RECT_S, 40, 40, 8, 2, 30.0, 0, 0);
  shows(cpu, 39, 37,
        "........../..A......./.AAA....../..AAAA..../....AAAA../......AAA./.......A../..........",
        "30 degrees: the right end goes down");

  /* Angle 0 without flips against RenderCopy: an uneven stretch, partly off the left edge, at an uneven scale. */
  fresh(cpu);
  scale(cpu, 1.3f, 1.7f);
  rect(RECT_S, 1, 0, 5, 5);
  copy_ex(cpu, tex, RECT_S, -3, 10, 29, 13, 0.0, 0, 0);
  point(CENTER, 7, -4);
  copy_ex(cpu, tex, RECT_S, -3, 110, 29, 13, 0.0, CENTER, 0);
  rect(RECT_D, -3, 210, 29, 13);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, RECT_S, RECT_D, 0, 0);
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  /* At scale 1.7 the rects start at rows 17, 187 and 357 and are 22 rows high; compared with a row on each side. */
  int same = 1;
  for (int y = -1; y < 23; y++) {
    same = same && memcmp(fb + (size_t)(17 + y) * fb_stride, fb + (size_t)(357 + y) * fb_stride, 200) == 0;
    same = same && memcmp(fb + (size_t)(187 + y) * fb_stride, fb + (size_t)(357 + y) * fb_stride, 200) == 0;
  }
  expect(same && is(0, 357, 'B') && is(33, 378, 'F') && is(34, 378, '.') && is(0, 379, '.'),
         "angle 0 gives exactly RenderCopy's pixels, whatever the centre");
}

static void lines(guest_cpu *cpu)
{
  /* (10, 10) to (14, 12): major 4, minor 2, d = 0, then -4, 0, -4: both, x, both, x. */
  fresh(cpu);
  line(cpu, 10, 10, 14, 12);
  shows(cpu, 9, 9, "......./.#...../..##.../....##./.......", "a line of slope 1/2");
  /* From the other end the ties fall the other way: (14, 12), (13, 11), (12, 11), (11, 10), (10, 10). */
  fresh(cpu);
  line(cpu, 14, 12, 10, 10);
  shows(cpu, 9, 9, "......./.##..../...##../.....#./.......", "the same line backwards");
  fresh(cpu);
  line(cpu, 10, 10, 12, 14);
  shows(cpu, 9, 9, "...../.#.../..#../..#../...#./...#./.....", "a line of slope 2");
  fresh(cpu);
  line(cpu, 2, 1, -2, 1);
  shows(cpu, 0, 0, "..../###./....", "a horizontal line that leaves the screen");
  fresh(cpu);
  blended(cpu);
  line(cpu, 5, 5, 5, 5);
  shows(cpu, 4, 4, ".../.1./...", "a one-point line");

  fresh(cpu);
  blended(cpu);
  point(RECTS, 10, 10);
  point(RECTS + 8, 13, 10);
  point(RECTS + 16, 13, 12);
  call(cpu, rt_sdl_SDL_RenderDrawLines, ren, RECTS, GARBAGE | 3, 0, 0, 0);
  shows(cpu, 9, 9, "....../.1111./....1./....1./......", "a joint under BLEND is drawn once");
  fresh(cpu);
  blended(cpu);
  point(RECTS + 8, 12, 10);
  point(RECTS + 16, 12, 12);
  point(RECTS + 24, 10, 10);
  call(cpu, rt_sdl_SDL_RenderDrawLines, ren, RECTS, 4, 0, 0, 0);
  shows(cpu, 9, 9, "...../.111./..11./...1./.....", "a closed polyline under BLEND draws its first point once");
  fresh(cpu);
  call(cpu, rt_sdl_SDL_RenderDrawLines, ren, RECTS, 1, 0, 0, 0);
  call(cpu, rt_sdl_SDL_RenderDrawLines, ren, RECTS, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_RenderDrawLines, ren, RECTS, arg(-1), 0, 0, 0);
  shows(cpu, 9, 9, ".../.../...", "DrawLines with a count of 1, 0 or -1 draws nothing");

  fresh(cpu);
  blended(cpu);
  outline(cpu, 10, 10, 4, 3);
  shows(cpu, 9, 9, "....../.1111./.1..1./.1111./......", "an outline under BLEND draws each corner once");
  fresh(cpu);
  blended(cpu);
  rect(RECTS, 1, 1, 1, 1);
  rect(RECTS + 16, 3, 1, 1, 3);
  rect(RECTS + 32, 5, 1, 3, 1);
  rect(RECTS + 48, 5, 3, 2, 2);
  call(cpu, rt_sdl_SDL_RenderDrawRects, ren, RECTS, GARBAGE | 4, 0, 0, 0);
  shows(cpu, 0, 0, "........./.1.1.111./...1...../...1.11../.....11../.........",
        "DrawRects under BLEND: 1x1, 1x3, 3x1 and 2x2 outlines");
  fresh(cpu);
  outline(cpu, 10, 10, 0, 3);
  outline(cpu, 10, 10, 3, -1);
  call(cpu, rt_sdl_SDL_RenderDrawRects, ren, RECTS, arg(-2), 0, 0, 0);
  shows(cpu, 9, 9, "...../...../.....", "an outline without width or height, or a negative count, draws nothing");
  fresh(cpu);
  viewport(cpu, 20, 20, 5, 4);
  call(cpu, rt_sdl_SDL_RenderDrawRect, ren, 0, 0, 0, 0, 0);
  shows(cpu, 19, 19, "......./.#####./.#...#./.#...#./.#####./.......", "DrawRect(NULL) outlines the viewport");
  /* 5x5 pixels at scale 2 are 2.5 units, rounded down to 2: the outline of 2x2 units is all of its 4x4 pixels. */
  fresh(cpu);
  viewport(cpu, 20, 20, 5, 5);
  scale(cpu, 2.0f, 2.0f);
  call(cpu, rt_sdl_SDL_RenderDrawRect, ren, 0, 0, 0, 0, 0);
  shows(cpu, 19, 19, "......./.####../.####../.####../.####../......./.......", "DrawRect(NULL) at scale 2");

  fresh(cpu);
  call(cpu, rt_sdl_SDL_RenderDrawPoint, ren, arg(1), arg(1), 0, 0, 0);
  call(cpu, rt_sdl_SDL_RenderDrawPoint, ren, arg(-1), arg(2), 0, 0, 0);
  point(RECTS, 3, 2);
  point(RECTS + 8, 5, 1);
  call(cpu, rt_sdl_SDL_RenderDrawPoints, ren, RECTS, GARBAGE | 2, 0, 0, 0);
  call(cpu, rt_sdl_SDL_RenderDrawPoints, ren, RECTS + 8, 0, 0, 0, 0);
  shows(cpu, 0, 0, "......./.#...#./...#.../.......", "DrawPoint and DrawPoints, one of them off the screen");
}

static void scales(guest_cpu *cpu)
{
  fresh(cpu);
  scale(cpu, 2.0f, 2.0f);
  fill(cpu, 1, 1, 2, 1); /* x 2 to 6, y 2 to 4 */
  call(cpu, rt_sdl_SDL_RenderDrawPoint, ren, 4, 0, 0, 0, 0); /* x 8 to 10, y 0 to 2 */
  shows(cpu, 0, 0, "........##./........##./..####...../..####...../...........", "a rect and a point at scale 2");
  fresh(cpu);
  scale(cpu, 2.0f, 2.0f);
  rect(RECT_D, 1, 1, 3, 2);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, 0, RECT_D, 0, 0);
  shows(cpu, 1, 1, "......../.AABBCC./.AABBCC./.DDEEFF./.DDEEFF./........", "RenderCopy at scale 2");
  /* Edges at 1.5: floor(1.5 e + 0.5) is 0, 2, 3, 5, 6, 8, 9 for e = 0 to 6, and -1 for e = -1.
   * (1, 1) 1x1: 2 to 3. (2, 2) 1x1: 3 to 5. (3, 0) 3x1: x 5 to 9, y 0 to 2. (-1, 3) 2x1: x -1 to 2, y 5 to 6. */
  fresh(cpu);
  scale(cpu, 1.5f, 1.5f);
  rect(RECTS, 1, 1, 1, 1);
  rect(RECTS + 16, 2, 2, 1, 1);
  rect(RECTS + 32, 3, 0, 3, 1);
  rect(RECTS + 48, -1, 3, 2, 1);
  call(cpu, rt_sdl_SDL_RenderFillRects, ren, RECTS, 4, 0, 0, 0);
  shows(cpu, 0, 0, ".....####./.....####./..#......./...##...../...##...../##......../..........",
        "rects at scale 1.5: each edge is rounded, so neighbours meet");
  /* At 0.5 the point 0 covers 0 to 1, the point 1 from 1 to 1 (nothing), the point 2 from 1 to 2. */
  fresh(cpu);
  scale(cpu, 0.5f, 0.5f);
  call(cpu, rt_sdl_SDL_RenderDrawPoint, ren, 1, 0, 0, 0, 0);
  shows(cpu, 0, 0, ".../...", "at scale 0.5 the point (1, 0) rounds to nothing");
  call(cpu, rt_sdl_SDL_RenderDrawPoint, ren, 2, 0, 0, 0, 0);
  shows(cpu, 0, 0, ".#./...", "at scale 0.5 the point (2, 0) is pixel 1");
}

static void logical_sizes(guest_cpu *cpu)
{
  /* 854 * 720 = 614880 >= 480 * 1280 = 614400: 1280 wide, 614400 / 854 = 719 high, at (0, 0). */
  fresh(cpu);
  logical(cpu, 854, 480);
  fill_all(cpu);
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  expect(is(0, 0, '#') && is(1279, 0, '#') && is(0, 718, '#') && is(1279, 718, '#') && is(0, 719, '.') &&
             is(1279, 719, '.'),
         "logical size 854x480: the box is 1280x719 at (0, 0)");
  fresh(cpu);
  logical(cpu, 854, 480);
  fill(cpu, 853, 0, 1, 1); /* 853 * 1280 / 854 = 1278.501 and 854 * 1280 / 854 = 1280: 1279 to 1280 */
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  expect(is(1279, 0, '#') && is(1278, 0, '.'), "logical size 854x480: the last column reaches the screen's edge");

  /* 640 * 720 = 460800 < 480 * 1280: 460800 / 480 = 960 wide, 720 high, at (160, 0), scale 1.5. */
  fresh(cpu);
  logical(cpu, 640, 480);
  fill_all(cpu);
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  expect(is(159, 0, '.') && is(160, 0, '#') && is(1119, 719, '#') && is(1120, 719, '.'),
         "logical size 640x480: the box is 960x720 at (160, 0), and the bars are not drawn");
  fresh(cpu);
  logical(cpu, 640, 480);
  fill(cpu, 2, 2, 1, 1); /* 3 to 5 in the box */
  shows(cpu, 162, 2, "..../.##./.##./....", "logical size 640x480: the scale is 1.5, from the box's corner");
  logical(cpu, 0, 480);
  fill(cpu, 2, 2, 1, 1);
  shows(cpu, 1, 1, ".../.#./...", "a logical size with a side of 0 resets the viewport and the scale");

  /* 1280 * 720 >= 360 * 1280: 1280 wide, 360 high, at (0, 180). The clip rect stays as it was set, now from there. */
  fresh(cpu);
  clip(cpu, 1, 0, 2, 720);
  logical(cpu, 1280, 360);
  fill_all(cpu);
  shows(cpu, 0, 178, "..../..../.##./.##.", "logical size 1280x360: the box starts at row 180; the clip rect is kept");
  expect(is(1, 539, '#') && is(1, 540, '.'), "logical size 1280x360: the box ends at row 540");

  logical(cpu, 640, 480);
  logical(cpu, -1, 0);
  clear(cpu);
  solid(cpu);
  fill(cpu, 2, 2, 1, 1);
  shows(cpu, 1, 1, ".../.#./...", "a logical size of (-1, 0) resets too: the side of 0 comes first");

  /* 1920x1080: scale 2/3 as a float, a little above it. 1920 units end at floor(1280.5) = 1280, the viewport's end, so
   * the right column is unit 1919: from floor(1279.33 + 0.5) = 1279 to 1280. The same for row 719. */
  fresh(cpu);
  logical(cpu, 1920, 1080);
  call(cpu, rt_sdl_SDL_RenderDrawRect, ren, 0, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  expect(is(0, 300, '#') && is(1279, 300, '#') && is(1278, 300, '.') && is(640, 0, '#') && is(640, 719, '#') &&
             is(640, 718, '.'),
         "logical size 1920x1080: DrawRect(NULL) reaches the screen's right and bottom edges");
  /* 1920x1200: 1920 * 720 / 1200 = 1152 wide, columns 64 to 1215, scale 0.6. Unit 1919: floor(1151.4 + 0.5) = 1151 to
   * 1152, so column 1215. Unit 1199 down: floor(719.4 + 0.5) = 719. */
  fresh(cpu);
  logical(cpu, 1920, 1200);
  call(cpu, rt_sdl_SDL_RenderDrawRect, ren, 0, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  expect(is(63, 300, '.') && is(64, 300, '#') && is(1214, 300, '.') && is(1215, 300, '#') && is(1216, 300, '.') &&
             is(640, 0, '#') && is(640, 718, '.') && is(640, 719, '#'),
         "logical size 1920x1200: DrawRect(NULL) reaches all four sides of the box");
  /* 800x600: 960 wide, columns 160 to 1119, scale 1.2. Unit 799: floor(958.8 + 0.5) = 959 to 960, so column 1119. */
  fresh(cpu);
  logical(cpu, 800, 600);
  call(cpu, rt_sdl_SDL_RenderDrawRect, ren, 0, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  expect(is(160, 300, '#') && is(1118, 300, '.') && is(1119, 300, '#') && is(1120, 300, '.') && is(640, 718, '.') &&
             is(640, 719, '#'),
         "logical size 800x600: DrawRect(NULL) reaches all four sides of the box");
}

static void views(guest_cpu *cpu)
{
  fresh(cpu);
  viewport(cpu, 10, 10, 6, 5);
  fill(cpu, -2, 1, 5, 2); /* cut at the viewport's left edge */
  shows(cpu, 7, 9, "......../......../...###../...###../........", "a viewport moves and cuts what is drawn");
  fresh(cpu);
  viewport(cpu, 10, 10, 6, 5);
  clip(cpu, 2, 1, 3, 2);
  fill_all(cpu);
  shows(cpu, 9, 9, "......../......../...###../...###../......../......../........",
        "a clip rect is relative to the viewport");
  fresh(cpu);
  viewport(cpu, 10, 10, 6, 5);
  clip(cpu, 4, 3, INT32_MAX, INT32_MAX);
  fill_all(cpu);
  shows(cpu, 9, 9, "......../......../......../......../.....##./.....##./........",
        "a clip rect that leaves the viewport is cut to it");
  clip(cpu, 0, 0, 0, 5);
  fill(cpu, 0, 0, 2, 2);
  shows(cpu, 9, 9, "......../......../......../......../.....##./.....##./........", "a clip width of 0 draws nothing");
  clip(cpu, 0, 0, -1, 5);
  fill(cpu, 0, 0, 1, 1);
  shows(cpu, 9, 9, "......../.#....../......../......../.....##./.....##./........",
        "a clip width of -1 turns clipping off");
  clip(cpu, 1, 1, 1, 1);
  clear(cpu);
  solid(cpu);
  shows(cpu, 9, 9, "......../......../......../......../......../......../........",
        "RenderClear ignores the viewport and the clip rect");
  call(cpu, rt_sdl_SDL_RenderSetClipRect, ren, 0, 0, 0, 0, 0);
  viewport(cpu, 10, 10, 0, 5);
  fill_all(cpu);
  viewport(cpu, 10, 10, 5, -5);
  fill(cpu, 0, 0, 3, 3);
  call(cpu, rt_sdl_SDL_RenderDrawRect, ren, 0, 0, 0, 0, 0);
  shows(cpu, 9, 9, "...../...../...../.....", "a viewport without width or height leaves nothing to draw on");
  /* At scale 1.5: the viewport is floor(1.5) = 1, floor(4.5) = 4 wide and high. The clip rect is floor(1.5) = 1, so
   * column 2 of the screen, floor(1.5) = 1 wide, and higher than the viewport. */
  fresh(cpu);
  scale(cpu, 1.5f, 1.5f);
  viewport(cpu, 1, 1, 3, 3);
  fill_all(cpu);
  shows(cpu, 0, 0, "....../.####./.####./.####./.####./......", "a viewport set at scale 1.5 is rounded down");
  clear(cpu);
  solid(cpu);
  clip(cpu, 1, 0, 1, 9);
  fill_all(cpu);
  shows(cpu, 0, 0, "....../..#.../..#.../..#.../..#.../......", "a clip rect set at scale 1.5 is rounded down");
  scale(cpu, 1.0f, 1.0f);
  clear(cpu);
  solid(cpu);
  fill_all(cpu);
  shows(cpu, 0, 0, "....../..#.../..#.../..#.../..#.../......", "a later scale changes neither");
}

/* Copies the target texture to (40, 40) of the screen and sets the screen up as fresh() does. */
static void show_target(guest_cpu *cpu)
{
  fresh(cpu);
  rect(RECT_D, 40, 40, 8, 8);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tgt, 0, RECT_D, 0, 0);
}

static void targets(guest_cpu *cpu)
{
  fresh(cpu);
  scale(cpu, 2.0f, 2.0f);
  viewport(cpu, 5, 5, 4, 4); /* pixels 10 to 18 */
  clip(cpu, 1, 1, 1, 1);     /* pixels 12 to 14 */
  target(cpu, tgt);
  expect(cpu->x[0] == 0, "SetRenderTarget returns 0");
  clear(cpu);
  solid(cpu);
  scale(cpu, 3.0f, 3.0f);
  clip(cpu, 0, 0, 1, 1);
  target(cpu, tgt); /* already set: the view stays */
  fill_all(cpu);
  target(cpu, 0);
  fill_all(cpu);
  shows(cpu, 9, 9, "......./......./......./...##../...##../......./.......",
        "SetRenderTarget(NULL) restores the screen's viewport, scale and clip rect");
  show_target(cpu);
  shows(cpu, 39, 39, "........../.###....../.###....../.###....../........../........../........../........../"
                     "........../..........",
        "a clip rect set on a target cuts what is drawn there; setting the same target again keeps it");

  target(cpu, tgt);
  fill(cpu, 4, 4, 1, 1);
  target(cpu, 0);
  show_target(cpu);
  shows(cpu, 39, 39, "........../.###....../.###....../.###....../........../.....#..../........../........../"
                     "........../..........",
        "a target entered again keeps its pixels, but not its scale or clip rect");

  /* From one target straight to another: the second starts whole too, and the screen's view is still the kept one. */
  fresh(cpu);
  viewport(cpu, 10, 10, 2, 2);
  call(cpu, rt_sdl_SDL_CreateTexture, ren, ABGR8888, TARGET, 4, 4, 0);
  const uint64_t other = cpu->x[0];
  target(cpu, tgt);
  clip(cpu, 0, 0, 0, 0);
  target(cpu, other);
  rect(RECT_D, 1, 0, 3, 2);
  clear(cpu);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, 0, RECT_D, 0, 0);
  g_st32(OUT, 0, 0);
  g_st32(OUT + 4, 0, 0);
  call(cpu, rt_sdl_SDL_GetRendererOutputSize, ren, OUT, OUT + 4, 0, 0, 0);
  expect(cpu->x[0] == 0 && g_ld32(OUT, 0) == 4 && g_ld32(OUT + 4, 0) == 4,
         "GetRendererOutputSize gives the current target's size");
  target(cpu, 0);
  solid(cpu);
  fill_all(cpu);
  shows(cpu, 9, 9, "..../.##./.##./....", "from target to target to NULL: the screen's view is restored");
  call(cpu, rt_sdl_SDL_RenderSetViewport, ren, 0, 0, 0, 0, 0);
  rect(RECT_D, 30, 30, 4, 4);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, other, 0, RECT_D, 0, 0);
  shows(cpu, 29, 29, "....../..ABC./..DEF./....../....../......", "a texture copied to a target, then to the screen");
  target(cpu, other);
  rect(RECT_D, 0, 2, 3, 2);
  call(cpu, rt_sdl_SDL_UpdateTexture, other, RECT_D, PIX, 12, 0, 0);
  target(cpu, 0);
  rect(RECT_D, 30, 30, 4, 4);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, other, 0, RECT_D, 0, 0);
  shows(cpu, 29, 29, "....../..ABC./..DEF./.ABC../.DEF../......", "UpdateTexture of the current target");

  viewport(cpu, 10, 10, 1, 2);
  target(cpu, other);
  call(cpu, rt_sdl_SDL_DestroyTexture, other, 0, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_GetRendererOutputSize, ren, OUT, OUT + 4, 0, 0, 0);
  expect(g_ld32(OUT, 0) == 1280 && g_ld32(OUT + 4, 0) == 720, "destroying the current target goes back to the screen");
  clear(cpu);
  solid(cpu);
  fill_all(cpu);
  shows(cpu, 9, 9, ".../.#./.#./...", "destroying the current target restores the screen's view");
}

/* SDL_GetRenderDrawBlendMode (040): 4 bytes, little-endian. It speaks only when it fails, so that 035's expected
 * output stays. */
static void draw_blend_mode(guest_cpu *cpu)
{
  int ok = 1;
  for (uint32_t mode = 0; mode < 2; mode++) {
    call(cpu, rt_sdl_SDL_SetRenderDrawBlendMode, ren, GARBAGE | mode, 0, 0, 0, 0);
    memset(rt_ptr(OUT, 16), 0xee, 16);
    call(cpu, rt_sdl_SDL_GetRenderDrawBlendMode, ren, OUT + 4, 0, 0, 0, 0);
    ok = ok && cpu->x[0] == 0 && g_ld32(OUT, 0) == 0xeeeeeeee && g_ld8(OUT + 4, 0) == mode &&
         g_ld32(OUT + 4, 0) == mode && g_ld32(OUT + 8, 0) == 0xeeeeeeee;
  }
  if (!ok)
    expect(0, "SDL_GetRenderDrawBlendMode");
}

/* SDL_RenderCopy's shortcut for a copy that changes no texel (040): a colour mod of blue alone is no such copy, and an
 * enlarged copy whose left column is clipped away repeats its rows from the right column. As above, silent when right. */
static void plain_copies(guest_cpu *cpu)
{
  fresh(cpu);
  rect(RECT_S, 0, 0, 1, 1); /* A: 16, 100, 200, 255 */
  for (unsigned c = 0; c < 3; c++) {
    call(cpu, rt_sdl_SDL_SetTextureColorMod, tex, c == 0 ? 51 : 255, c == 1 ? 51 : 255, c == 2 ? 51 : 255, 0, 0);
    rect(RECT_D, (int32_t)c, 0, 1, 1);
    call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, RECT_S, RECT_D, 0, 0);
  }
  call(cpu, rt_sdl_SDL_SetTextureColorMod, tex, 255, 255, 255, 0, 0);
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  if (!px(0, 0, 3, 100, 200, 255) || !px(1, 0, 16, 20, 200, 255) || !px(2, 0, 16, 100, 40, 255))
    expect(0, "RenderCopy with one channel modded");

  static const char want[4][8] = {".ABBCC.", ".ABBCC.", ".DEEFF.", ".DEEFF."};
  int ok = 1;
  fresh(cpu);
  clip(cpu, 1, 0, 20, 20);
  rect(RECT_D, 0, 0, 6, 4);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, 0, RECT_D, 0, 0);
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  for (int y = 0; y < 4; y++)
    for (int x = 0; x < 7; x++)
      ok = ok && is(x, y, want[y][x]);
  if (!ok)
    expect(0, "an enlarged RenderCopy with its left column clipped away");
  fresh(cpu);
}

static void mods_and_queries(guest_cpu *cpu)
{
  fresh(cpu);
  call(cpu, rt_sdl_SDL_SetTextureColorMod, tex, GARBAGE | 0x180, GARBAGE | 0xff, 10, 0, 0); /* 128, 255, 10 */
  expect(cpu->x[0] == 0, "SetTextureColorMod returns 0");
  rect(RECT_S, 2, 1, 1, 1); /* F: 56, 105, 185, 255 */
  copy_ex(cpu, tex, RECT_S, 0, 0, 1, 1, 0.0, 0, 0);
  rect(RECT_D, 1, 0, 1, 1);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, RECT_S, RECT_D, 0, 0);
  /* 56 * 128 / 255 = 28, 105, 185 * 10 / 255 = 7. */
  call(cpu, rt_sdl_SDL_SetTextureBlendMode, tex, 1, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_SetTextureAlphaMod, tex, 100, 0, 0, 0, 0);
  rect(RECT_D, 2, 0, 1, 1);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, RECT_S, RECT_D, 0, 0);
  /* Over black: (28 * 100 + 127) / 255 = 11, (105 * 100 + 127) / 255 = 41, (7 * 100 + 127) / 255 = 3. */
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  expect(px(0, 0, 28, 105, 7, 255) && px(1, 0, 28, 105, 7, 255), "colour mod: each channel is c * mod / 255");
  expect(px(2, 0, 11, 41, 3, 255), "colour mod comes before the blend");
  call(cpu, rt_sdl_SDL_SetTextureColorMod, tex, 255, 255, 255, 0, 0);
  call(cpu, rt_sdl_SDL_SetTextureAlphaMod, tex, 255, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_SetTextureBlendMode, tex, 0, 0, 0, 0, 0);

  unsigned char *o = rt_ptr(OUT, 16);
  memset(o, 0xee, 16);
  call(cpu, rt_sdl_SDL_QueryTexture, tgt, OUT, OUT + 4, OUT + 8, OUT + 12, 0);
  static const unsigned char all[16] = {0x04, 0x20, 0x36, 0x16, 2, 0, 0, 0, 8, 0, 0, 0, 8, 0, 0, 0};
  expect(cpu->x[0] == 0 && memcmp(o, all, 16) == 0,
         "QueryTexture: format, access, width and height, little-endian");
  memset(o, 0xee, 16);
  call(cpu, rt_sdl_SDL_QueryTexture, tex, 0, 0, OUT + 4, OUT + 8, 0);
  static const unsigned char size[16] = {0xee, 0xee, 0xee, 0xee, 3, 0, 0, 0, 2, 0, 0, 0, 0xee, 0xee, 0xee, 0xee};
  expect(cpu->x[0] == 0 && memcmp(o, size, 16) == 0, "QueryTexture(NULL, NULL, &w, &h) stores only the size");
  call(cpu, rt_sdl_SDL_QueryTexture, tex, 0, 0, 0, 0, 0);
  expect(cpu->x[0] == 0, "QueryTexture with four NULL pointers returns 0");
  memset(o, 0xee, 16);
  call(cpu, rt_sdl_SDL_GetRendererOutputSize, ren, 0, OUT + 4, 0, 0, 0);
  static const unsigned char high[12] = {0xee, 0xee, 0xee, 0xee, 0xd0, 0x02, 0, 0, 0xee, 0xee, 0xee, 0xee};
  expect(cpu->x[0] == 0 && memcmp(o, high, 12) == 0, "GetRendererOutputSize(NULL, &h) stores only the height");
  call(cpu, rt_sdl_SDL_GetRendererOutputSize, ren, OUT, 0, 0, 0, 0);
  expect(cpu->x[0] == 0 && g_ld32(OUT, 0) == 1280, "GetRendererOutputSize(&w, NULL) stores the width");
}

/* ---- Stops */

/* Runs fn(cpu) in a child process; whether the child exits with status 3 (the runtime's stop). */
static int stops(guest_cpu *cpu, void (*fn)(guest_cpu *))
{
  fflush(stdout);
  pid_t pid = fork();
  if (pid == 0) {
    fclose(stderr);
    fn(cpu);
    _exit(0);
  }
  int status = 0;
  if (pid < 0 || waitpid(pid, &status, 0) != pid)
    return 0;
  return WIFEXITED(status) && WEXITSTATUS(status) == 3;
}

static double infinite(void)
{
  const uint64_t bits = UINT64_C(0x7ff0000000000000);
  double d;
  memcpy(&d, &bits, 8);
  return d;
}

static void bad_flip(guest_cpu *cpu) { turned(cpu, 0, 0, 0.0, 4); }
static void angle_infinite(guest_cpu *cpu) { turned(cpu, 0, 0, infinite(), 0); }
static void angle_nan(guest_cpu *cpu) { turned(cpu, 0, 0, infinite() - infinite(), 0); }
static void angle_far(guest_cpu *cpu) { turned(cpu, 0, 0, -1.1e12, 0); }
static void scale_zero(guest_cpu *cpu) { scale(cpu, 1.0f, 0.0f); }
static void scale_negative(guest_cpu *cpu) { scale(cpu, -1.0f, 1.0f); }
static void scale_infinite(guest_cpu *cpu) { scale(cpu, (float)infinite(), 1.0f); }
static void scale_nan(guest_cpu *cpu) { scale(cpu, 1.0f, (float)(infinite() - infinite())); }
static void logical_negative(guest_cpu *cpu) { logical(cpu, 640, -480); }
static void edge_far(guest_cpu *cpu) { fill(cpu, 0, 0, (1 << 30) + 1, 1); }
static void edge_far_scaled(guest_cpu *cpu)
{
  scale(cpu, 2.0f, 2.0f);
  fill(cpu, -(1 << 29) - 1, 0, 1, 1);
}
static void viewport_far(guest_cpu *cpu) { viewport(cpu, 1, 0, 1 << 30, 1); }
static void center_far(guest_cpu *cpu)
{
  point(CENTER, 0, (1 << 30) + 1);
  copy_ex(cpu, tex, 0, 0, 0, 3, 2, 10.0, CENTER, 0);
}
static void line_far(guest_cpu *cpu) { line(cpu, 0, 0, 16385, 0); }
static void lines_far(guest_cpu *cpu)
{
  point(RECTS, 0, 0);
  point(RECTS + 8, 0, -16385);
  call(cpu, rt_sdl_SDL_RenderDrawLines, ren, RECTS, 2, 0, 0, 0);
}
static void null_points(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_RenderDrawPoints, ren, 0, 1, 0, 0, 0); }
static void null_lines(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_RenderDrawLines, ren, 0, 2, 0, 0, 0); }
static void null_rects(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_RenderDrawRects, ren, 0, 0, 0, 0, 0); }
static void static_target(guest_cpu *cpu) { target(cpu, tex); }
static void renderer_target(guest_cpu *cpu) { target(cpu, ren); }
static void copy_onto_itself(guest_cpu *cpu)
{
  target(cpu, tgt);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tgt, 0, 0, 0, 0);
}
static void copy_ex_onto_itself(guest_cpu *cpu)
{
  target(cpu, tgt);
  copy_ex(cpu, tgt, 0, 0, 0, 3, 2, 0.0, 0, 0);
}
static void present_target(guest_cpu *cpu)
{
  target(cpu, tgt);
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
}
static void lock_target(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_LockTexture, tgt, 0, OUT, OUT + 8, 0, 0); }
static void present_screen(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0); }

static void within_limits(guest_cpu *cpu)
{
  fill(cpu, 0, 0, 1 << 30, 1);
  turned(cpu, 0, 0, 1e12, 3);
  line(cpu, -16384, 0, 16384, 0);
}

static void stop_cases(guest_cpu *cpu)
{
  fresh(cpu);
  expect(!stops(cpu, present_screen), "a supported call does not stop");
  expect(!stops(cpu, within_limits), "an edge of 2^30, an angle of 1e12 and a line coordinate of 16384 do not stop");
  expect(stops(cpu, bad_flip), "RenderCopyEx with flip 4 stops");
  expect(stops(cpu, angle_infinite), "RenderCopyEx with an infinite angle stops");
  expect(stops(cpu, angle_nan), "RenderCopyEx with a NaN angle stops");
  expect(stops(cpu, angle_far), "RenderCopyEx with an angle beyond 1e12 stops");
  expect(stops(cpu, center_far), "RenderCopyEx with a centre beyond 2^30 stops");
  expect(stops(cpu, scale_zero), "RenderSetScale with 0 stops");
  expect(stops(cpu, scale_negative), "RenderSetScale with a negative scale stops");
  expect(stops(cpu, scale_infinite), "RenderSetScale with an infinity stops");
  expect(stops(cpu, scale_nan), "RenderSetScale with a NaN stops");
  expect(stops(cpu, logical_negative), "RenderSetLogicalSize with a negative side stops");
  expect(stops(cpu, edge_far), "a rect edge beyond 2^30 stops");
  expect(stops(cpu, edge_far_scaled), "a rect edge beyond -2^30 after scaling stops");
  expect(stops(cpu, viewport_far), "a viewport edge beyond 2^30 stops");
  expect(stops(cpu, line_far), "RenderDrawLine beyond 16384 stops");
  expect(stops(cpu, lines_far), "RenderDrawLines beyond -16384 stops");
  expect(stops(cpu, null_points), "RenderDrawPoints(NULL) stops");
  expect(stops(cpu, null_lines), "RenderDrawLines(NULL) stops");
  expect(stops(cpu, null_rects), "RenderDrawRects(NULL) stops, whatever the count");
  expect(stops(cpu, static_target), "SetRenderTarget with a static texture stops");
  expect(stops(cpu, renderer_target), "SetRenderTarget with a handle that is not a texture stops");
  expect(stops(cpu, copy_onto_itself), "RenderCopy of the current target onto itself stops");
  expect(stops(cpu, copy_ex_onto_itself), "RenderCopyEx of the current target onto itself stops");
  expect(stops(cpu, present_target), "RenderPresent while a target is set stops");
  expect(stops(cpu, lock_target), "LockTexture of a target texture stops");
}

static void teardown(guest_cpu *cpu)
{
  target(cpu, tgt);
  call(cpu, rt_sdl_SDL_DestroyRenderer, ren, 0, 0, 0, 0, 0);
  expect(sdl_find(tgt)->dead && sdl_find(tex)->dead, "DestroyRenderer with a target set destroys its textures");
  call(cpu, rt_sdl_SDL_CreateRenderer, win, 0, 8, 0, 0, 0);
  ren = cpu->x[0];
  call(cpu, rt_sdl_SDL_CreateTexture, ren, ABGR8888, TARGET, 4, 4, 0);
  tgt = cpu->x[0];
  target(cpu, tgt);
  call(cpu, rt_sdl_SDL_Quit, 0, 0, 0, 0, 0, 0);
  expect(sdl_find(tgt)->dead && sdl_find(ren)->dead, "SDL_Quit with a target set");
}

/* The guest program's main. */
static void guest_main(guest_cpu *cpu)
{
  setup(cpu);
  rotation(cpu);
  lines(cpu);
  scales(cpu);
  logical_sizes(cpu);
  views(cpu);
  targets(cpu);
  mods_and_queries(cpu);
  draw_blend_mode(cpu);
  plain_copies(cpu);
  stop_cases(cpu);
  teardown(cpu);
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
  printf("the guest program:\n");
  fflush(stdout);
  rt_start(&cpu, &program); /* exits with the number of failed checks */
}
