/* Host test for ticket 036's SDL2 wrappers (translator/runtime/sdl.c): surfaces, their guest structs, fills, blits,
 * colour keys, textures made from surfaces, the X formats, and the reuse of destroyed handles. No SDL is involved. As
 * in sdl_wrappers_test.c, the wrappers run inside a hand-made guest program started through rt_start. Every expected
 * value was worked out by hand from the rules in docs/translator.md, "SDL2 surfaces (036)"; the comments give the
 * working. The calls that must stop (exit 3) run in a child process, and what they write to stderr is checked too.
 * tests/big-endian/sdl_surface_test.c runs the same file on a big-endian CPU. Prints what it checks; exits 0 only when
 * every check passes. */
#define _POSIX_C_SOURCE 200809L
#define RT_NX_HOST_FRAMEBUFFER
#include "../../translator/runtime/runtime.c"

#include <sys/wait.h>

#define MAIN_ADDR UINT64_C(0x10000)
#define RECT_S (MAIN_ADDR + 0x100) /* guest SDL_Rects, 16 bytes each */
#define RECT_D (MAIN_ADDR + 0x110)
#define OUT (MAIN_ADDR + 0x200)    /* the queries' and LockTexture's out pointers */
#define PIX (MAIN_ADDR + 0x400)    /* guest pixel data for UpdateTexture */
#define GARBAGE UINT64_C(0xdeadbeef00000000) /* upper register bits the caller leaves undefined */

#define ARGB 0x16362004u /* in memory B, G, R, A */
#define ABGR 0x16762004u /* R, G, B, A */
#define XRGB 0x16161804u /* B, G, R, X */
#define XBGR 0x16561804u /* R, G, B, X */
static const uint32_t formats[4] = {ARGB, ABGR, XRGB, XBGR};
static const char *const names[4] = {"ARGB8888", "ABGR8888", "XRGB8888", "XBGR8888"};

#define NONE 0
#define BLEND 1
#define MIN INT32_MIN
#define MAX INT32_MAX

static int failures;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    failures++;
}

static void expect_for(int ok, const char *who, const char *what)
{
  printf("%s %s: %s\n", ok ? "ok  " : "FAIL", who, what);
  if (!ok)
    failures++;
}

static const uint8_t *fb;

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  (void)stride;
  fb = rgba;
}

/* ---- Short names for the calls. ints and Uint8s go with garbage above their type's bits. */

static uint64_t win, ren;

typedef void wrapper(guest_cpu *, uint64_t);

static uint64_t call(guest_cpu *cpu, wrapper *fn, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4)
{
  cpu->x[0] = a0;
  cpu->x[1] = a1;
  cpu->x[2] = a2;
  cpu->x[3] = a3;
  cpu->x[4] = a4;
  fn(cpu, MAIN_ADDR);
  return cpu->x[0];
}

static uint64_t arg(int64_t v)
{
  return GARBAGE | (uint32_t)v;
}

static uint64_t byte(unsigned v)
{
  return GARBAGE | 0xabcdef00u | v;
}

static uint64_t make(guest_cpu *cpu, int32_t w, int32_t h, uint32_t format)
{
  return call(cpu, rt_sdl_SDL_CreateRGBSurfaceWithFormat, arg(0x7fff), arg(w), arg(h), arg(7), GARBAGE | format);
}

static uint64_t make_masks(guest_cpu *cpu, int32_t w, int32_t h, int32_t depth, uint32_t r, uint32_t g, uint32_t b,
                           uint32_t a)
{
  cpu->x[5] = GARBAGE | g;
  cpu->x[6] = GARBAGE | b;
  cpu->x[7] = GARBAGE | a;
  return call(cpu, rt_sdl_SDL_CreateRGBSurface, arg(0), arg(w), arg(h), arg(depth), GARBAGE | r);
}

static void drop(guest_cpu *cpu, uint64_t s)
{
  call(cpu, rt_sdl_SDL_FreeSurface, s, 0, 0, 0, 0);
}

static void rect(uint64_t at, int32_t x, int32_t y, int32_t w, int32_t h)
{
  g_st32(at, (uint32_t)x, 0);
  g_st32(at + 4, (uint32_t)y, 0);
  g_st32(at + 8, (uint32_t)w, 0);
  g_st32(at + 12, (uint32_t)h, 0);
}

static int rect_is(uint64_t at, int32_t x, int32_t y, int32_t w, int32_t h)
{
  return (uint32_t)g_ld32(at, 0) == (uint32_t)x && (uint32_t)g_ld32(at + 4, 0) == (uint32_t)y &&
         (uint32_t)g_ld32(at + 8, 0) == (uint32_t)w && (uint32_t)g_ld32(at + 12, 0) == (uint32_t)h;
}

static uint64_t fill(guest_cpu *cpu, uint64_t s, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color)
{
  rect(RECT_D, x, y, w, h);
  return call(cpu, rt_sdl_SDL_FillRect, s, RECT_D, GARBAGE | color, 0, 0);
}

static uint64_t fill_all(guest_cpu *cpu, uint64_t s, uint32_t color)
{
  return call(cpu, rt_sdl_SDL_FillRect, s, 0, GARBAGE | color, 0, 0);
}

static uint64_t blit(guest_cpu *cpu, uint64_t s, uint64_t srcrect, uint64_t d, uint64_t dstrect)
{
  return call(cpu, rt_sdl_SDL_UpperBlit, s, srcrect, d, dstrect, 0);
}

static void mode(guest_cpu *cpu, uint64_t s, int m)
{
  call(cpu, rt_sdl_SDL_SetSurfaceBlendMode, s, arg(m), 0, 0, 0);
}

static void mods(guest_cpu *cpu, uint64_t s, unsigned r, unsigned g, unsigned b, unsigned a)
{
  call(cpu, rt_sdl_SDL_SetSurfaceColorMod, s, byte(r), byte(g), byte(b), 0);
  call(cpu, rt_sdl_SDL_SetSurfaceAlphaMod, s, byte(a), 0, 0, 0);
}

static void key(guest_cpu *cpu, uint64_t s, int flag, uint32_t k)
{
  call(cpu, rt_sdl_SDL_SetColorKey, s, arg(flag), GARBAGE | k, 0, 0);
}

/* A surface's fields and pixels, read as the guest reads them: through the struct, little-endian. */
static uint32_t field(uint64_t s, unsigned offset)
{
  return (uint32_t)g_ld32(s + offset, 0);
}

static uint64_t pixels(uint64_t s)
{
  return g_ld64(s + 32, 0);
}

static uint64_t pixel_at(uint64_t s, int x, int y)
{
  return pixels(s) + (uint64_t)y * field(s, 24) + (uint64_t)x * 4;
}

static uint32_t get(uint64_t s, int x, int y)
{
  return (uint32_t)g_ld32(pixel_at(s, x, y), 0);
}

static void set(uint64_t s, int x, int y, uint32_t v)
{
  g_st32(pixel_at(s, x, y), v, 0);
}

/* Pictures in characters, for ARGB8888: the pixel of character c is 0xff0000<c>, opaque, so a BLEND blit copies it
 * exactly: (c * 255 + d * 0 + 127) / 255 = c, and the alpha 255 + d * 0 / 255. Rows are separated by '/'. */
static void draw(uint64_t s, const char *rows)
{
  int x = 0, y = 0;
  for (const char *p = rows; *p; p++) {
    if (*p == '/') {
      x = 0;
      y++;
    } else {
      set(s, x++, y, 0xff000000u | (uint8_t)*p);
    }
  }
}

static int looks(uint64_t s, const char *rows)
{
  int x = 0, y = 0, ok = 1;
  for (const char *p = rows; *p; p++) {
    if (*p == '/') {
      x = 0;
      y++;
    } else {
      ok = ok && get(s, x++, y) == (0xff000000u | (uint8_t)*p);
    }
  }
  if (!ok) {
    printf("     want %s\n     got  ", rows);
    for (y = 0; y < (int)field(s, 20); y++)
      for (x = 0; x < (int)field(s, 16); x++)
        printf("%08x%c", (unsigned)get(s, x, y), x + 1 == (int)field(s, 16) ? '/' : ' ');
    printf("\n");
  }
  return ok;
}

/* Runs fn(cpu) in a child process; whether it exits with status 3 (the runtime's stop) after writing text to stderr. */
static int stops(guest_cpu *cpu, void (*fn)(guest_cpu *), const char *text)
{
  int fds[2];
  char said[512];
  size_t n = 0;
  ssize_t k;
  fflush(stdout);
  if (pipe(fds))
    return 0;
  const pid_t pid = fork();
  if (pid == 0) {
    dup2(fds[1], 2);
    fn(cpu);
    _exit(0);
  }
  close(fds[1]);
  while (n < sizeof said - 1 && (k = read(fds[0], said + n, sizeof said - 1 - n)) > 0)
    n += (size_t)k;
  said[n] = 0;
  close(fds[0]);
  int status = 0;
  if (pid < 0 || waitpid(pid, &status, 0) != pid)
    return 0;
  if (WIFEXITED(status) && WEXITSTATUS(status) == 3 && strstr(said, text))
    return 1;
  printf("     status 0x%x, stderr: %s\n", (unsigned)status, said);
  return 0;
}

/* Whether fn(cpu) runs to its end in a child process. */
static int runs(guest_cpu *cpu, void (*fn)(guest_cpu *))
{
  fflush(stdout);
  const pid_t pid = fork();
  if (pid == 0) {
    fn(cpu);
    _exit(0);
  }
  int status = 0;
  return pid > 0 && waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

/* ---- The structs. All of this runs before SDL_Init: surfaces do not need it. */

/* SDL_PixelFormat, byte by byte, with one live surface: format, a gap, palette; 32 bits and 4 bytes a pixel, a gap; the
 * R, G, B and A masks; the losses and the shifts of R, G, B, A; refcount; next. */
#define PIXEL_FORMAT(f0, f1, f2, r0, r2, b0, b2, a3, aloss, rs, bs, as)                                              \
  {f0, f1, f2, 0x16, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 32, 4, 0, 0, r0, 0, r2, 0, 0, 0xff, 0, 0, b0, 0, b2, 0,     \
   0, 0, 0, a3, 0, 0, 0, aloss, rs, 8, bs, as, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}
static const unsigned char format_bytes[4][56] = {
    PIXEL_FORMAT(0x04, 0x20, 0x36, 0, 0xff, 0xff, 0, 0xff, 0, 16, 0, 24),
    PIXEL_FORMAT(0x04, 0x20, 0x76, 0xff, 0, 0, 0xff, 0xff, 0, 0, 16, 24),
    PIXEL_FORMAT(0x04, 0x18, 0x16, 0, 0xff, 0xff, 0, 0, 8, 16, 0, 0),
    PIXEL_FORMAT(0x04, 0x18, 0x56, 0xff, 0, 0, 0xff, 0, 8, 0, 16, 0)};

/* Whether s is a new surface of w x h: every byte of its 96, given its format and pixel pointers. */
static int is_new(uint64_t s, int32_t w, int32_t h)
{
  const unsigned char *p = rt_ptr(s, 96);
  unsigned char want[96] = {0};
  memcpy(want + 8, p + 8, 8);   /* format */
  memcpy(want + 32, p + 32, 8); /* pixels */
  want[0] = w && h ? 8 : 0;     /* flags: SDL_SIMD_ALIGNED with pixels */
  want[16] = want[72] = (unsigned char)w;
  want[20] = want[76] = (unsigned char)h;
  want[24] = (unsigned char)(w * 4);
  want[88] = 1;                 /* refcount */
  int ok = g_ld64(s + 8, 0) != 0 && (pixels(s) != 0) == (w && h) && memcmp(p, want, 96) == 0;
  for (int y = 0; ok && w && y < h; y++)
    for (int x = 0; x < w; x++)
      ok = ok && get(s, x, y) == 0;
  return ok;
}

static void structs(guest_cpu *cpu)
{
  for (int i = 0; i < 4; i++) {
    const uint64_t s = make(cpu, 3, 2, formats[i]), f = g_ld64(s + 8, 0);
    expect_for(is_new(s, 3, 2), names[i], "a new 3x2 surface's 96 bytes, and zeroed pixels");
    expect_for(memcmp(rt_ptr(f, 56), format_bytes[i], 56) == 0, names[i], "the 56 bytes of its format");
    const uint64_t t = make(cpu, 1, 1, formats[i]);
    const int two = g_ld64(t + 8, 0) == f && field(f, 44) == 2;
    drop(cpu, t);
    const int one = field(f, 44) == 1;
    drop(cpu, s);
    expect_for(two && one && field(f, 44) == 0, names[i], "one block per format, refcount its live surfaces");
  }

  static const struct {
    uint32_t r, g, b, a, format;
  } masks[] = {{0xff0000, 0xff00, 0xff, 0xff000000, ARGB}, {0xff, 0xff00, 0xff0000, 0xff000000, ABGR},
               {0xff0000, 0xff00, 0xff, 0, XRGB},          {0xff, 0xff00, 0xff0000, 0, XBGR},
               {0, 0, 0, 0, XRGB},                         {0, 0, 0, 0xff000000, XRGB}};
  int ok = 1;
  for (size_t i = 0; i < sizeof masks / sizeof masks[0]; i++) {
    const uint64_t s = make_masks(cpu, 3, 2, 32, masks[i].r, masks[i].g, masks[i].b, masks[i].a);
    ok = ok && is_new(s, 3, 2) && field(g_ld64(s + 8, 0), 0) == masks[i].format;
    drop(cpu, s);
  }
  expect(ok, "SDL_CreateRGBSurface: the four mask sets, and R, G, B all 0 (A 0 or not) as XRGB8888");

  const uint64_t a = make(cpu, 0, 5, ARGB), b = make(cpu, 3, 0, XBGR), c = make(cpu, 0, 0, ABGR);
  const uint64_t d = make(cpu, 2, 2, ARGB);
  expect(is_new(a, 0, 5) && is_new(b, 3, 0) && is_new(c, 0, 0), "sides of 0: pixels NULL, flags 0, the pitch w * 4");
  rect(RECT_D, 1, 1, 9, 9);
  int none = fill_all(cpu, a, 0xffffffff) == 0 && blit(cpu, a, 0, d, RECT_D) == 0 && rect_is(RECT_D, 1, 1, 0, 0);
  none = none && blit(cpu, d, 0, b, RECT_D) == 0 && blit(cpu, c, 0, c, 0) == 0;
  expect(none && get(d, 1, 1) == 0, "sides of 0: fills and blits do nothing");
  drop(cpu, a);
  drop(cpu, b);
  drop(cpu, c);
  drop(cpu, d);
}

static void colours(guest_cpu *cpu)
{
  static const uint32_t rgb[4] = {0xff112233, 0xff332211, 0x00112233, 0x00332211};
  static const uint32_t rgba[4] = {0x44112233, 0x44332211, 0x00112233, 0x00332211};
  for (int i = 0; i < 4; i++) {
    const uint64_t s = make(cpu, 1, 1, formats[i]), f = g_ld64(s + 8, 0);
    drop(cpu, s); /* the block outlives its surfaces */
    expect_for(call(cpu, rt_sdl_SDL_MapRGB, f, byte(0x11), byte(0x22), byte(0x33), byte(0x44)) == rgb[i] &&
                   call(cpu, rt_sdl_SDL_MapRGBA, f, byte(0x11), byte(0x22), byte(0x33), byte(0x44)) == rgba[i],
               names[i], "MapRGB and MapRGBA of 0x11, 0x22, 0x33, 0x44");
  }
}

static void fills(guest_cpu *cpu)
{
  const uint32_t hash = 0xff000000u | '#';
  const uint64_t s = make(cpu, 4, 3, ARGB);
  static const struct {
    int32_t x, y, w, h;
    const char *rows, *what;
  } cases[] = {{-1, 1, 2, 1, "..../#.../....", "a fill off the left"},
               {3, 1, 5, 1, "..../...#/....", "a fill off the right"},
               {1, -2, 1, 3, ".#../..../....", "a fill off the top"},
               {2, 2, 1, 9, "..../..../..#.", "a fill off the bottom"},
               {-1, -1, MAX, MAX, "####/####/####", "a fill from (-1, -1) with sides of INT32_MAX"},
               {MIN, 0, MAX, 3, "..../..../....", "a fill from INT32_MIN that ends at -1"},
               {MAX, MAX, MAX, MAX, "..../..../....", "a fill at INT32_MAX"},
               {1, 1, 0, 2, "..../..../....", "a fill of width 0"},
               {3, 2, -2, -2, "..../..../....", "a fill of negative sizes"}};
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    draw(s, "..../..../....");
    const uint64_t rc = fill(cpu, s, cases[i].x, cases[i].y, cases[i].w, cases[i].h, hash);
    expect(rc == 0 && looks(s, cases[i].rows) && rect_is(RECT_D, cases[i].x, cases[i].y, cases[i].w, cases[i].h),
           cases[i].what);
  }
  fill_all(cpu, s, hash);
  expect(looks(s, "####/####/####"), "SDL_FillRect(NULL) fills the whole surface");
  drop(cpu, s);

  const uint64_t x = make(cpu, 1, 1, XRGB);
  mode(cpu, x, BLEND);
  mods(cpu, x, 1, 2, 3, 4);
  set(x, 0, 0, 0x01020304);
  call(cpu, rt_sdl_SDL_LockSurface, x, 0, 0, 0, 0);
  fill_all(cpu, x, 0x12345678);
  static const unsigned char bytes[4] = {0x78, 0x56, 0x34, 0x12};
  expect(memcmp(rt_ptr(pixels(x), 4), bytes, 4) == 0,
         "a fill writes the value as it is, X byte included, with no blend or mods, on a locked surface too");
  drop(cpu, x);
}

static void clipping(guest_cpu *cpu)
{
  static const struct {
    int32_t s[4], d[2], out[4];
    const char *rows, *what;
  } cases[] = {
      {{0, 0, 4, 3}, {1, 1}, {1, 1, 4, 3}, "...../.abcd/.efgh/.ijkl", "a whole blit"},
      /* w 3 - 1, x 1 + 1 */
      {{-1, 0, 3, 2}, {1, 1}, {2, 1, 2, 2}, "...../..ab./..ef./.....", "a source off the left moves the destination"},
      /* h 3 - 2, y 0 + 2 */
      {{1, -2, 2, 3}, {0, 0}, {0, 2, 2, 1}, "...../...../bc.../.....", "a source off the top moves the destination"},
      {{3, 2, 5, 5}, {0, 0}, {0, 0, 1, 1}, "l..../...../...../.....", "a source off the bottom right"},
      {{0, 0, 4, 3}, {-2, 1}, {0, 1, 2, 3}, "...../cd.../gh.../kl...", "a destination off the left"},
      {{0, 0, 4, 3}, {1, -1}, {1, 0, 4, 2}, ".efgh/.ijkl/...../.....", "a destination off the top"},
      {{0, 0, 4, 3}, {3, 0}, {3, 0, 2, 3}, "...ab/...ef/...ij/.....", "a destination off the right"},
      {{0, 0, 4, 3}, {0, 2}, {0, 2, 4, 2}, "...../...../abcd./efgh.", "a destination off the bottom"},
      /* w 4 - 1 and x -2 + 1 = -1; then w 3 - 1, the source's x 0 + 1 */
      {{-1, 0, 4, 1}, {-2, 0}, {0, 0, 2, 1}, "bc.../...../...../.....", "both off the left"},
      {{0, 0, 4, 3}, {-4, 1}, {0, 1, 0, 0}, "...../...../...../.....", "wholly off the left"},
      {{0, 0, 4, 3}, {5, 1}, {5, 1, 0, 0}, "...../...../...../.....", "wholly off the right"},
      {{0, 0, 4, 3}, {1, -3}, {1, 0, 0, 0}, "...../...../...../.....", "wholly off the top"},
      {{0, 0, 4, 3}, {1, 4}, {1, 4, 0, 0}, "...../...../...../.....", "wholly off the bottom"},
      {{10, 0, 2, 1}, {1, 1}, {1, 1, 0, 0}, "...../...../...../.....", "a source rect outside its surface"},
      {{0, 0, -3, 1}, {1, 1}, {1, 1, 0, 0}, "...../...../...../.....", "a negative source width"},
      /* w INT32_MAX - 2^31 = -1; x 1 + 2^31 = 0x80000001 */
      {{MIN, 0, MAX, 1}, {1, 1}, {MIN + 1, 1, 0, 0}, "...../...../...../.....",
       "a source at INT32_MIN: the low 32 bits of x are written back"},
      {{0, 0, MAX, MAX}, {MIN, MAX}, {0, MAX, 0, 0}, "...../...../...../.....",
       "a destination at INT32_MIN, INT32_MAX"},
      {{0, 0, MAX, MAX}, {0, 0}, {0, 0, 4, 3}, "abcd./efgh./ijkl./.....", "a source of INT32_MAX by INT32_MAX"}};
  const uint64_t s = make(cpu, 4, 3, ARGB), d = make(cpu, 5, 4, ARGB);
  static const char empty[] = "...../...../...../.....";
  draw(s, "abcd/efgh/ijkl");
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    const int32_t *r = cases[i].s, *o = cases[i].out;
    draw(d, empty);
    rect(RECT_S, r[0], r[1], r[2], r[3]);
    rect(RECT_D, cases[i].d[0], cases[i].d[1], 77, -5); /* the destination's size is not read */
    const uint64_t rc = blit(cpu, s, RECT_S, d, RECT_D);
    expect_for(rc == 0 && looks(d, cases[i].rows) && rect_is(RECT_D, o[0], o[1], o[2], o[3]) &&
                   rect_is(RECT_S, r[0], r[1], r[2], r[3]),
               "SDL_UpperBlit", cases[i].what);
  }
  draw(d, empty);
  blit(cpu, s, 0, d, 0);
  expect(looks(d, "abcd./efgh./ijkl./....."), "SDL_UpperBlit: NULL rects");
  draw(d, empty);
  rect(RECT_S, 1, 1, 2, 2);
  blit(cpu, s, RECT_S, d, RECT_S);
  int ok = looks(d, "...../.fg../.jk../.....") && rect_is(RECT_S, 1, 1, 2, 2);
  draw(d, empty);
  rect(RECT_S, -1, 0, 3, 1); /* w 3 - 1, the destination's x -1 + 1 */
  blit(cpu, s, RECT_S, d, RECT_S);
  expect(ok && looks(d, "ab.../...../...../.....") && rect_is(RECT_S, 0, 0, 2, 1),
         "SDL_UpperBlit: one rect as both source and destination");

  static const struct {
    int32_t s[4], x, y;
    const char *rows, *what;
  } selfs[] = {{{0, 0, 3, 3}, 1, 0, "aabc/eefg/iijk", "right"},
               {{1, 0, 3, 3}, 0, 0, "bcdd/fghh/jkll", "left"},
               {{0, 0, 4, 2}, 0, 1, "abcd/abcd/efgh", "down"},
               {{0, 1, 4, 2}, 0, 0, "efgh/ijkl/ijkl", "up"}};
  for (size_t i = 0; i < 4; i++) {
    draw(s, "abcd/efgh/ijkl");
    rect(RECT_S, selfs[i].s[0], selfs[i].s[1], selfs[i].s[2], selfs[i].s[3]);
    rect(RECT_D, selfs[i].x, selfs[i].y, 0, 0);
    blit(cpu, s, RECT_S, s, RECT_D);
    expect_for(looks(s, selfs[i].rows), "a surface onto itself", selfs[i].what);
  }
  drop(cpu, s);
  drop(cpu, d);
}

/* Blits the pixel v of format sf over the pixel under of format df, with a mode and mods, and returns the result. */
static uint32_t over(guest_cpu *cpu, uint32_t sf, uint32_t v, uint32_t df, uint32_t under, int m, unsigned r,
                     unsigned g, unsigned b, unsigned a)
{
  const uint64_t s = make(cpu, 1, 1, sf), d = make(cpu, 1, 1, df);
  set(s, 0, 0, v);
  set(d, 0, 0, under);
  mode(cpu, s, m);
  mods(cpu, s, r, g, b, a);
  mode(cpu, d, m == NONE ? BLEND : NONE); /* the destination's mode and mods do not count */
  mods(cpu, d, 1, 2, 3, 4);
  blit(cpu, s, 0, d, 0);
  const uint32_t got = get(d, 0, 0);
  drop(cpu, s);
  drop(cpu, d);
  return got;
}

static void blending(guest_cpu *cpu)
{
  /* The colour 0x11, 0x22, 0x33 with alpha 0x44, or an X byte 0x55, from each format to each. */
  static const uint32_t from[4] = {0x44112233, 0x44332211, 0x55112233, 0x55332211};
  static const uint32_t to[4][4] = {{0x44112233, 0x44332211, 0x00112233, 0x00332211},
                                    {0x44112233, 0x44332211, 0x00112233, 0x00332211},
                                    {0xff112233, 0xff332211, 0x00112233, 0x00332211},
                                    {0xff112233, 0xff332211, 0x00112233, 0x00332211}};
  for (int i = 0; i < 4; i++) {
    int ok = 1;
    for (int j = 0; j < 4; j++)
      ok = ok && over(cpu, formats[i], from[i], formats[j], 0x99887766, NONE, 255, 255, 255, 255) == to[i][j];
    expect_for(ok, names[i], "a NONE blit to each format; an X byte reads as 255 and is written as 0");
  }

  /* R 200, G 100, B 50, A 128. 200 * 128 / 255 = 100; 100 * 128 / 255 = 50; 50 * 10 / 255 = 1; 128 * 100 / 255 = 50. */
  const uint32_t v = 0x80c86432;
  expect(over(cpu, ARGB, v, ARGB, 0, NONE, 128, 255, 255, 255) == 0x80646432, "the red mod");
  expect(over(cpu, ARGB, v, ARGB, 0, NONE, 255, 128, 255, 255) == 0x80c83232, "the green mod");
  expect(over(cpu, ARGB, v, ARGB, 0, NONE, 255, 255, 10, 255) == 0x80c86401, "the blue mod");
  expect(over(cpu, ARGB, v, ARGB, 0, NONE, 255, 255, 255, 100) == 0x32c86432, "the alpha mod under NONE is stored");
  expect(over(cpu, XRGB, v, ARGB, 0, NONE, 255, 255, 255, 100) == 0x64c86432,
         "the alpha mod under NONE from an X format: 255 * 100 / 255");
  expect(over(cpu, ABGR, 0x803264c8, XBGR, 0, NONE, 128, 128, 10, 100) == 0x00013264, "all the mods, to XBGR8888");

  /* BLEND over R 10, G 20, B 30, A 80, with 128 and 127:
   * R (200 * 128 + 10 * 127 + 127) / 255 = 26997 / 255 = 105 = 0x69, G (12800 + 2540 + 127) / 255 = 60 = 0x3c,
   * B (6400 + 3810 + 127) / 255 = 40 = 0x28, A 128 + 80 * 127 / 255 = 128 + 39 = 0xa7. */
  expect(over(cpu, ARGB, v, ARGB, 0x500a141e, BLEND, 255, 255, 255, 255) == 0xa7693c28, "BLEND, ARGB8888 on ARGB8888");
  expect(over(cpu, ARGB, v, ABGR, 0x501e140a, BLEND, 255, 255, 255, 255) == 0xa7283c69, "BLEND, ARGB8888 on ABGR8888");
  expect(over(cpu, ABGR, 0x803264c8, XRGB, 0xff0a141e, BLEND, 255, 255, 255, 255) == 0x00693c28,
         "BLEND, ABGR8888 on XRGB8888");
  expect(over(cpu, ABGR, 0x803264c8, XBGR, 0x001e140a, BLEND, 255, 255, 255, 255) == 0x00283c69,
         "BLEND, ABGR8888 on XBGR8888");
  expect(over(cpu, XRGB, 0x00c86432, ARGB, 0x500a141e, BLEND, 255, 255, 255, 255) == 0xffc86432,
         "BLEND from an X format is opaque");
  expect(over(cpu, XRGB, 0x00c86432, ARGB, 0x500a141e, BLEND, 255, 255, 255, 128) == 0xa7693c28,
         "BLEND from an X format with an alpha mod of 128");
  /* alpha 128 * 100 / 255 = 50 and 205: R (100 * 50 + 10 * 205 + 127) / 255 = 28,
   * G (100 * 50 + 20 * 205 + 127) / 255 = 36, B (1 * 50 + 30 * 205 + 127) / 255 = 24, A 50 + 80 * 205 / 255 = 114. */
  expect(over(cpu, ARGB, v, ARGB, 0x500a141e, BLEND, 128, 255, 10, 100) == 0x721c2418, "BLEND with every mod");
  expect(over(cpu, ARGB, 0x00c86432, ARGB, 0x500a141e, BLEND, 255, 255, 255, 255) == 0x500a141e &&
             over(cpu, ARGB, 0x00c86432, XRGB, 0xff0a141e, BLEND, 255, 255, 255, 255) == 0x000a141e,
         "BLEND of alpha 0 keeps the colour; an X byte still becomes 0");

  int ok = 1;
  for (int i = 0; i < 4; i++) { /* new surfaces, only the alpha mod set for the X formats: BLEND would give 0xa7... */
    const uint64_t s = make(cpu, 1, 1, formats[i]), d = make(cpu, 1, 1, ARGB);
    set(s, 0, 0, i & 1 ? 0x803264c8 : v);
    set(d, 0, 0, 0x500a141e);
    if (i >= 2)
      call(cpu, rt_sdl_SDL_SetSurfaceAlphaMod, s, byte(128), 0, 0, 0);
    blit(cpu, s, 0, d, 0);
    ok = ok && get(d, 0, 0) == (i < 2 ? 0xa7693c28 : v);
    drop(cpu, s);
    drop(cpu, d);
  }
  expect(ok, "a new surface: BLEND with alpha, NONE for the X formats, mods 255, no key");
}

static void keys(guest_cpu *cpu)
{
  /* The same green twice, with 0xff and 0 in the top byte, then another green. The destination has 0x11223344. */
  static const uint32_t row[3] = {0xff00ff00, 0x0000ff00, 0xff00fe00};
  const uint32_t under = 0x11223344;
  for (int i = 0; i < 4; i++) {
    int ok = 1;
    for (int k = 0; k < 2; k++)
      for (int m = NONE; m <= BLEND; m++) {
        const uint64_t s = make(cpu, 3, 1, formats[i]), d = make(cpu, 3, 1, ARGB);
        for (int x = 0; x < 3; x++)
          set(s, x, 0, row[x]);
        fill_all(cpu, d, under);
        mode(cpu, s, m);
        key(cpu, s, 2, row[k]); /* any flag but 0, here SDL_RLEACCEL */
        ok = ok && cpu->x[0] == 0;
        blit(cpu, s, 0, d, 0);
        /* With alpha both match. An X format's pixel matches only with the key's own X byte; the other is opaque. */
        const int drawn = i < 2 ? 2 : 1 - k;
        for (int x = 0; x < 3; x++)
          ok = ok && get(d, x, 0) == (x == 2 ? 0xff00fe00 : x == drawn ? 0xff00ff00 : under);
        drop(cpu, s);
        drop(cpu, d);
      }
    expect_for(ok, names[i], i < 2 ? "a key matches by R, G and B, whatever the alphas"
                                   : "a key matches by all 32 bits, the X byte included");
  }

  const uint64_t s = make(cpu, 2, 1, ARGB), d = make(cpu, 2, 1, XRGB);
  mode(cpu, s, NONE);
  set(s, 0, 0, 0x40010203);
  set(s, 1, 0, 0x40010204);
  fill_all(cpu, d, under);
  key(cpu, s, 1, 0x010203);
  mods(cpu, s, 0, 0, 0, 0); /* the key is compared before the mods */
  blit(cpu, s, 0, d, 0);
  expect(get(d, 0, 0) == under && get(d, 1, 0) == 0, "a skipped pixel keeps its X byte; mods do not change the match");
  mods(cpu, s, 255, 255, 255, 255);
  key(cpu, s, 0, 0x010203);
  blit(cpu, s, 0, d, 0);
  expect(get(d, 0, 0) == 0x010203 && get(d, 1, 0) == 0x010204, "SDL_SetColorKey with flag 0 turns the key off");
  g_st8(pixel_at(s, 0, 0) + 1, 0x77, 0);
  blit(cpu, s, 0, d, 0);
  expect(get(d, 0, 0) == 0x017703, "a direct write to the pixels is seen by the next blit");
  drop(cpu, s);
  drop(cpu, d);
}

static uint64_t surf, dead; /* for the calls that stop */

static void blit_from(guest_cpu *cpu) { blit(cpu, surf, 0, make(cpu, 1, 1, ARGB), 0); }
static void blit_to(guest_cpu *cpu) { blit(cpu, make(cpu, 1, 1, ARGB), 0, surf, 0); }

static void locks_and_counts(guest_cpu *cpu)
{
  surf = make(cpu, 2, 2, ARGB);
  const uint64_t f = g_ld64(surf + 8, 0);
  int ok = call(cpu, rt_sdl_SDL_LockSurface, surf, 0, 0, 0, 0) == 0 && field(surf, 48) == 1;
  ok = ok && call(cpu, rt_sdl_SDL_LockSurface, surf, 0, 0, 0, 0) == 0 && field(surf, 48) == 2;
  call(cpu, rt_sdl_SDL_UnlockSurface, surf, 0, 0, 0, 0);
  ok = ok && field(surf, 48) == 1;
  expect(ok && stops(cpu, blit_from, "SDL_UpperBlit: a blit from or to a locked surface") &&
             stops(cpu, blit_to, "SDL_UpperBlit: a blit from or to a locked surface"),
         "locks are counted; a blit from or to a surface still locked once stops");
  call(cpu, rt_sdl_SDL_UnlockSurface, surf, 0, 0, 0, 0);
  ok = field(surf, 48) == 0;
  call(cpu, rt_sdl_SDL_UnlockSurface, surf, 0, 0, 0, 0);
  expect(ok && field(surf, 48) == 0 && runs(cpu, blit_from) && runs(cpu, blit_to),
         "unlocked as often, it blits again; one unlock more changes nothing");

  g_st32(surf + 88, 2, 0);
  drop(cpu, surf);
  ok = field(surf, 88) == 1 && fill_all(cpu, surf, 5) == 0 && get(surf, 1, 1) == 5 && field(f, 44) == 1;
  call(cpu, rt_sdl_SDL_LockSurface, surf, 0, 0, 0, 0);
  drop(cpu, surf);
  expect(ok && sdl_find(surf)->dead && field(f, 44) == 0,
         "refcount 2: the first SDL_FreeSurface counts down, the second frees, locked or not");
  surf = make(cpu, 1, 1, ARGB);
  g_st32(surf + 88, 0, 0);
  drop(cpu, surf);
  ok = sdl_find(surf)->dead;
  surf = make(cpu, 1, 1, ARGB);
  g_st32(surf + 88, 0x80000000u, 0);
  drop(cpu, surf);
  expect(ok && field(surf, 88) == 0x7fffffff && !sdl_find(surf)->dead,
         "refcount 0 frees; INT32_MIN wraps to INT32_MAX and does not");
  g_st32(surf + 88, 1, 0);
  drop(cpu, surf);
  drop(cpu, 0);
  expect(1, "SDL_FreeSurface(NULL) does nothing");
}

/* ---- Textures */

/* Draws the texture's first w pixels at the screen's top left, over the colour 10, 20, 30, 80. */
static void show(guest_cpu *cpu, uint64_t t, int w)
{
  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, 10, 20, 30, 80);
  call(cpu, rt_sdl_SDL_RenderClear, ren, 0, 0, 0, 0);
  rect(RECT_D, 0, 0, w, 1);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, t, RECT_D, RECT_D, 0);
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0);
}

/* The screen's pixel x as 0xRRGGBBAA. */
static uint32_t px(int x)
{
  const uint8_t *p = fb + x * 4;
  return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static int query(guest_cpu *cpu, uint64_t t, uint32_t format, int access, int w, int h)
{
  call(cpu, rt_sdl_SDL_QueryTexture, t, OUT, OUT + 4, OUT + 8, OUT + 12);
  return rect_is(OUT, (int32_t)format, access, w, h);
}

static uint64_t from_surface(guest_cpu *cpu, uint64_t s)
{
  return call(cpu, rt_sdl_SDL_CreateTextureFromSurface, ren, s, 0, 0, 0);
}

static void texture_mode(guest_cpu *cpu, uint64_t t, int m)
{
  call(cpu, rt_sdl_SDL_SetTextureBlendMode, t, (uint64_t)m, 0, 0, 0);
}

static void textures(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_Init, 0x20, 0, 0, 0, 0);
  win = call(cpu, rt_sdl_SDL_CreateWindow, 0, 0, 0, 1280, 720);
  ren = call(cpu, rt_sdl_SDL_CreateRenderer, win, 0, 8, 0, 0);

  /* R 200, G 100, B 50: as the key, with the top bytes 0 and 0xff; then with R 201 and top byte 0x80. */
  static const uint32_t rows[2][3] = {{0x00c86432, 0xffc86432, 0x80c96432}, {0x003264c8, 0xff3264c8, 0x803264c9}};
  static const uint32_t keyed_format[4] = {ARGB, ABGR, ARGB, ABGR};
  for (int i = 0; i < 4; i++) {
    const uint32_t *row = rows[i & 1];
    const int alpha = i < 2;
    const uint64_t s = make(cpu, 3, 1, formats[i]);
    for (int x = 0; x < 3; x++)
      set(s, x, 0, row[x]);
    unsigned char before[96], after[12];
    memcpy(before, rt_ptr(s, 96), 96);
    memcpy(after, rt_ptr(pixels(s), 12), 12);

    uint64_t t = from_surface(cpu, s);
    int ok = query(cpu, t, formats[i], 0, 3, 1);
    show(cpu, t, 3); /* the surface's own mode: BLEND, which for alpha 0 keeps the screen; or NONE */
    /* 201 under alpha 128 over 10: (201 * 128 + 1270 + 127) / 255 = 106 = 0x6a; the rest as in blending(). */
    ok = ok && (alpha ? px(0) == 0x0a141e50 && px(1) == 0xc86432ff && px(2) == 0x6a3c28a7
                      : px(0) == 0xc86432ff && px(1) == 0xc86432ff && px(2) == 0xc96432ff);
    expect_for(ok, names[i], "a texture from a surface: its format, size, blend mode and pixels");
    memcpy(rt_ptr(PIX, 4), "\x01\x02\x03\x04", 4);
    rect(RECT_S, 0, 0, 1, 1);
    call(cpu, rt_sdl_SDL_UpdateTexture, t, RECT_S, PIX, 4, 0);
    texture_mode(cpu, t, NONE);
    show(cpu, t, 1);
    expect_for(px(0) == ((i & 1 ? 0x01020300u : 0x03020100u) | (alpha ? 4 : 255)), names[i],
               "SDL_UpdateTexture of it reads its format");
    call(cpu, rt_sdl_SDL_DestroyTexture, t, 0, 0, 0, 0);

    /* Keyed, with either top byte: R, G and B are compared in all four formats. */
    ok = 1;
    for (int k = 0; k < 2; k++) {
      mode(cpu, s, NONE);
      key(cpu, s, 1, row[k]);
      t = from_surface(cpu, s);
      ok = ok && query(cpu, t, keyed_format[i], 0, 3, 1);
      show(cpu, t, 3);
      ok = ok && px(0) == 0x0a141e50 && px(1) == 0x0a141e50 && px(2) == (alpha ? 0x6a3c28a7 : 0xc96432ff);
      texture_mode(cpu, t, NONE);
      show(cpu, t, 3);
      ok = ok && px(0) == 0xc8643200 && px(1) == 0xc8643200 && px(2) == (0xc9643200u | (alpha ? 0x80 : 0xff));
      call(cpu, rt_sdl_SDL_UpdateTexture, t, RECT_S, PIX, 4, 0);
      show(cpu, t, 1);
      ok = ok && px(0) == (i & 1 ? 0x01020304u : 0x03020104u);
      call(cpu, rt_sdl_SDL_DestroyTexture, t, 0, 0, 0, 0);
    }
    expect_for(ok, names[i], "keyed: a format with alpha, BLEND, alpha 0 and the colour kept, and an update after it");
    key(cpu, s, 0, 0);
    expect_for(memcmp(before, rt_ptr(s, 96), 96) == 0 && memcmp(after, rt_ptr(pixels(s), 12), 12) == 0, names[i],
               "the surface is not changed");

    /* The mods are the texture's, not in its pixels: 201 * 128 / 255 = 100, 100, 50 * 10 / 255 = 1; the alpha
     * 128 * 100 / 255 = 50, or 100. Under BLEND, from the X formats too. */
    mode(cpu, s, BLEND);
    mods(cpu, s, 128, 255, 10, 100);
    call(cpu, rt_sdl_SDL_LockSurface, s, 0, 0, 0, 0); /* a locked surface is accepted */
    t = from_surface(cpu, s);
    const sdl_texture *host = sdl_find(t)->obj;
    ok = host->blend == BLEND;
    texture_mode(cpu, t, NONE);
    show(cpu, t, 3);
    ok = ok && px(2) == (0x64640100u | (alpha ? 50 : 100));
    call(cpu, rt_sdl_SDL_SetTextureColorMod, t, 255, 255, 255, 0);
    call(cpu, rt_sdl_SDL_SetTextureAlphaMod, t, 255, 0, 0, 0);
    show(cpu, t, 3);
    ok = ok && px(2) == (0xc9643200u | (alpha ? 0x80 : 0xff));
    expect_for(ok, names[i], "the mods and BLEND are copied, the pixels are not modulated, locked or not");
    call(cpu, rt_sdl_SDL_DestroyTexture, t, 0, 0, 0, 0);
    drop(cpu, s);
  }
  const uint64_t s = make(cpu, 1, 1, ARGB);
  mode(cpu, s, NONE);
  set(s, 0, 0, 0x80c86432);
  const uint64_t t = from_surface(cpu, s);
  show(cpu, t, 1);
  expect(px(0) == 0xc8643280, "a NONE surface gives a NONE texture");
  call(cpu, rt_sdl_SDL_DestroyTexture, t, 0, 0, 0, 0);
  drop(cpu, s);
}

/* The X formats in SDL_CreateTexture: alpha is 255 however the pixels came, so BLEND copies are opaque. */
static void opaque_textures(guest_cpu *cpu)
{
  for (int i = 2; i < 4; i++) {
    uint64_t t = call(cpu, rt_sdl_SDL_CreateTexture, ren, formats[i], 1, 2, 1);
    texture_mode(cpu, t, BLEND);
    show(cpu, t, 1);
    int ok = query(cpu, t, formats[i], 1, 2, 1) && px(0) == 0x000000ff;
    memcpy(rt_ptr(PIX, 8), "\x01\x02\x03\x00\x01\x02\x03\x80", 8);
    call(cpu, rt_sdl_SDL_UpdateTexture, t, 0, PIX, 8, 0);
    show(cpu, t, 2);
    const uint32_t want = i == 2 ? 0x030201ff : 0x010203ff;
    ok = ok && px(0) == want && px(1) == want;
    expect_for(ok, names[i], "a new texture is opaque black, an updated one opaque");
    call(cpu, rt_sdl_SDL_LockTexture, t, 0, OUT, OUT + 8, 0);
    memcpy(rt_ptr(g_ld64(OUT, 0), 4), "\x07\x08\x09\x00", 4);
    call(cpu, rt_sdl_SDL_UnlockTexture, t, 0, 0, 0, 0);
    show(cpu, t, 1);
    expect_for(px(0) == (i == 2 ? 0x090807ffu : 0x070809ffu), names[i], "a locked and written texture is opaque");
    call(cpu, rt_sdl_SDL_DestroyTexture, t, 0, 0, 0, 0);

    t = call(cpu, rt_sdl_SDL_CreateTexture, ren, formats[i], 2, 2, 1);
    texture_mode(cpu, t, BLEND);
    call(cpu, rt_sdl_SDL_SetRenderTarget, ren, t, 0, 0, 0);
    call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, 9, 8, 7, 0);
    call(cpu, rt_sdl_SDL_RenderClear, ren, 0, 0, 0, 0);
    call(cpu, rt_sdl_SDL_SetRenderTarget, ren, 0, 0, 0, 0);
    show(cpu, t, 1);
    expect_for(px(0) == 0x090807ff, names[i], "a target cleared with alpha 0 is opaque");
    call(cpu, rt_sdl_SDL_DestroyTexture, t, 0, 0, 0, 0);
  }
}

/* ---- Stops */

static uint64_t stream, stream_buf;
static uint64_t block; /* what the guest's free and realloc get */
static unsigned at_field;

static void c_free_block(guest_cpu *cpu) { call(cpu, rt_c_free, block, 0, 0, 0, 0); }
static void c_realloc_block(guest_cpu *cpu) { call(cpu, rt_c_realloc, block, 64, 0, 0, 0); }
static void c_realloc_zero(guest_cpu *cpu) { call(cpu, rt_c_realloc, block, 0, 0, 0, 0); }

static void changed_field(guest_cpu *cpu)
{
  g_st8(surf + at_field, g_ld8(surf + at_field, 0) ^ 1, 0);
  fill_all(cpu, surf, 0);
}

static void depth_24(guest_cpu *cpu) { make_masks(cpu, 1, 1, 24, 0xff, 0xff00, 0xff0000, 0); }
static void masks_other(guest_cpu *cpu) { make_masks(cpu, 1, 1, 32, 0xff000000, 0xff0000, 0xff00, 0xff); }
static void masks_part(guest_cpu *cpu) { make_masks(cpu, 1, 1, 32, 0xff0000, 0xff00, 0xff, 0xff); }
static void format_other(guest_cpu *cpu) { make(cpu, 1, 1, 0x17101803); }
static void side_negative(guest_cpu *cpu) { make(cpu, 1, -1, ARGB); }
static void side_large(guest_cpu *cpu) { make(cpu, 16385, 1, ARGB); }
static void heap_large(guest_cpu *cpu) { make(cpu, 16384, 16384, ARGB); }
static void side_largest(guest_cpu *cpu)
{
  make(cpu, 16384, 1, ARGB);
  make(cpu, 0, 16384, ARGB);
}
static void surfaces_of(guest_cpu *cpu, int n, int w, int h)
{
  for (int i = 0; i < n; i++)
    make(cpu, w, h, XRGB);
}
static void hd_27(guest_cpu *cpu) { surfaces_of(cpu, 27, 1280, 720); }
static void hd_28(guest_cpu *cpu) { surfaces_of(cpu, 28, 1280, 720); }
static void full_hd_12(guest_cpu *cpu) { surfaces_of(cpu, 12, 1920, 1080); }
static void full_hd_13(guest_cpu *cpu) { surfaces_of(cpu, 13, 1920, 1080); }
static void more_than_16_mib(guest_cpu *cpu) { surfaces_of(cpu, 1, 2049, 2048); }
static void largest(guest_cpu *cpu) { surfaces_of(cpu, 1, 4096, 6128); }
static void too_large(guest_cpu *cpu) { surfaces_of(cpu, 1, 4096, 6144); }

static void null_fill(guest_cpu *cpu) { fill_all(cpu, 0, 0); }
static void null_lock(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_LockSurface, 0, 0, 0, 0, 0); }
static void null_unlock(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_UnlockSurface, 0, 0, 0, 0, 0); }
static void null_key(guest_cpu *cpu) { key(cpu, 0, 0, 0); }
static void null_mode(guest_cpu *cpu) { mode(cpu, 0, NONE); }
static void null_alpha(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_SetSurfaceAlphaMod, 0, 0, 0, 0, 0); }
static void null_color(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_SetSurfaceColorMod, 0, 0, 0, 0, 0); }
static void null_src(guest_cpu *cpu) { blit(cpu, 0, 0, surf, 0); }
static void null_dst(guest_cpu *cpu) { blit(cpu, surf, 0, 0, 0); }
static void null_texture(guest_cpu *cpu) { from_surface(cpu, 0); }
static void null_map(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_MapRGB, 0, 0, 0, 0, 0); }
static void other_map(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_MapRGBA, surf, 0, 0, 0, 0); }
static void bad_mode(guest_cpu *cpu) { mode(cpu, surf, 2); }
static void dead_fill(guest_cpu *cpu) { fill_all(cpu, dead, 0); }
static void dead_free(guest_cpu *cpu) { drop(cpu, dead); }
static void texture_as_surface(guest_cpu *cpu) { fill_all(cpu, stream, 0); }
static void surface_as_texture(guest_cpu *cpu) { texture_mode(cpu, surf, 0); }
static void texture_no_renderer(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_CreateTextureFromSurface, win, surf, 0, 0, 0); }
static void texture_empty(guest_cpu *cpu) { from_surface(cpu, make(cpu, 0, 1, ARGB)); }
static void texture_wide(guest_cpu *cpu) { from_surface(cpu, make(cpu, 4097, 1, ARGB)); }
static void texture_widest(guest_cpu *cpu) { from_surface(cpu, make(cpu, 4096, 1, ARGB)); }

static void stop_cases(guest_cpu *cpu)
{
  dead = make(cpu, 1, 1, ARGB);
  drop(cpu, dead);
  surf = make(cpu, 4, 4, ARGB);
  stream = call(cpu, rt_sdl_SDL_CreateTexture, ren, ARGB, 1, 4, 4);
  call(cpu, rt_sdl_SDL_LockTexture, stream, 0, OUT, OUT + 8, 0);
  stream_buf = g_ld64(OUT, 0);
  call(cpu, rt_sdl_SDL_UnlockTexture, stream, 0, 0, 0, 0);

  const struct {
    uint64_t addr;
    const char *what;
  } blocks[] = {{surf, "a surface"}, {pixels(surf), "a surface's pixels"}, {g_ld64(surf + 8, 0), "a format"},
                {stream_buf, "a texture's lock buffer"}, {stream, "a texture"}, {dead, "a destroyed surface"},
                {call(cpu, rt_sdl_SDL_GetError, 0, 0, 0, 0, 0), "SDL_GetError's string"}};
  for (size_t i = 0; i < sizeof blocks / sizeof blocks[0]; i++) {
    block = blocks[i].addr;
    expect_for(stops(cpu, c_free_block, "bad free") && stops(cpu, c_realloc_block, "bad realloc") &&
                   stops(cpu, c_realloc_zero, "bad realloc"),
               blocks[i].what, "the guest's free and realloc of it stop");
  }
  const uint64_t s = make(cpu, 8, 8, ARGB), p = pixels(s);
  drop(cpu, s);
  block = call(cpu, rt_c_malloc, 256, 0, 0, 0, 0);
  expect(block == p && runs(cpu, c_realloc_block) && runs(cpu, c_free_block),
         "a freed surface's pixels go back to the heap, and the guest may free that block");
  call(cpu, rt_c_free, block, 0, 0, 0, 0);

  static const struct {
    unsigned offset;
    const char *what;
  } fields[] = {{8, "format"},         {16, "w"},           {20, "h"},           {24, "pitch"},      {32, "pixels"},
                {64, "clip_rect.x"}, {68, "clip_rect.y"}, {72, "clip_rect.w"}, {76, "clip_rect.h"}};
  for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
    at_field = fields[i].offset;
    expect_for(stops(cpu, changed_field, "SDL_FillRect: a surface whose format, w, h"), fields[i].what,
               "changed by the program: stops");
  }
  at_field = 40;
  expect(runs(cpu, changed_field), "userdata is the program's");

  static const struct {
    void (*fn)(guest_cpu *);
    const char *text, *what;
  } cases[] = {
      {depth_24, "SDL_CreateRGBSurface: a surface depth of 24", "a depth of 24"},
      {masks_other, "SDL_CreateRGBSurface: the masks 0xff000000, 0x00ff0000", "other masks"},
      {masks_part, "SDL_CreateRGBSurface: the masks", "ARGB8888's masks with another A"},
      {format_other, "SDL_CreateRGBSurfaceWithFormat: pixel format 0x17101803", "another format"},
      {side_negative, "a surface of 1x-1", "a negative side"},
      {side_large, "a surface of 16385x1", "a side of 16385"},
      {heap_large, "SDL_CreateRGBSurfaceWithFormat: out of guest heap for 1073741824 bytes", "a surface of 1 GiB"},
      {hd_28, "out of guest heap for 3686400 bytes", "28 surfaces of 1280x720"},
      {full_hd_13, "out of guest heap for 8294400 bytes", "13 surfaces of 1920x1080"},
      {too_large, "out of guest heap for 100663296 bytes", "a surface of 4096x6144, as large as the heap"},
      {null_fill, "SDL_FillRect: 0x0 is not a surface", "SDL_FillRect(NULL)"},
      {null_lock, "SDL_LockSurface: 0x0 is not a surface", "SDL_LockSurface(NULL)"},
      {null_unlock, "SDL_UnlockSurface: 0x0 is not a surface", "SDL_UnlockSurface(NULL)"},
      {null_key, "SDL_SetColorKey: 0x0 is not a surface", "SDL_SetColorKey(NULL)"},
      {null_mode, "SDL_SetSurfaceBlendMode: 0x0 is not a surface", "SDL_SetSurfaceBlendMode(NULL)"},
      {null_alpha, "SDL_SetSurfaceAlphaMod: 0x0 is not a surface", "SDL_SetSurfaceAlphaMod(NULL)"},
      {null_color, "SDL_SetSurfaceColorMod: 0x0 is not a surface", "SDL_SetSurfaceColorMod(NULL)"},
      {null_src, "SDL_UpperBlit: 0x0 is not a surface", "SDL_UpperBlit from NULL"},
      {null_dst, "SDL_UpperBlit: 0x0 is not a surface", "SDL_UpperBlit to NULL"},
      {null_texture, "SDL_CreateTextureFromSurface: 0x0 is not a surface", "SDL_CreateTextureFromSurface(NULL)"},
      {null_map, "SDL_MapRGB: a pixel format that is not a surface's", "SDL_MapRGB(NULL)"},
      {other_map, "SDL_MapRGBA: a pixel format that is not a surface's", "SDL_MapRGBA of another pointer"},
      {bad_mode, "SDL_SetSurfaceBlendMode: blend mode 0x2", "SDL_BLENDMODE_ADD"},
      {dead_fill, "SDL_FillRect: the surface", "a fill of a freed surface"},
      {dead_free, "was destroyed", "freeing a surface twice"},
      {texture_as_surface, "is not a surface", "a texture passed as a surface"},
      {surface_as_texture, "is not a texture", "a surface passed as a texture"},
      {texture_no_renderer, "SDL_CreateTextureFromSurface: ", "a window passed as a renderer"},
      {texture_empty, "SDL_CreateTextureFromSurface: a texture of 0x1", "a texture from an empty surface"},
      {texture_wide, "SDL_CreateTextureFromSurface: a texture of 4097x1", "a texture of 4097 pixels"}};
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++)
    expect_for(stops(cpu, cases[i].fn, cases[i].text), cases[i].what, "stops");
  expect(runs(cpu, side_largest) && runs(cpu, texture_widest), "sides of 16384, and a texture of 4096, are accepted");
  expect(runs(cpu, hd_27) && runs(cpu, full_hd_12) && runs(cpu, more_than_16_mib) && runs(cpu, largest),
         "27 surfaces of 1280x720, 12 of 1920x1080, one over 16 MiB and one of 4096x6128 fit in the heap");
  drop(cpu, surf);
  call(cpu, rt_sdl_SDL_DestroyTexture, stream, 0, 0, 0, 0);
}

/* ---- Reuse */

static uint64_t make_one(guest_cpu *cpu, int kind)
{
  return kind == SDL_K_SURFACE ? make(cpu, 1, 1, ARGB) : call(cpu, rt_sdl_SDL_CreateTexture, ren, ARGB, 0, 1, 1);
}

static void destroy_one(guest_cpu *cpu, int kind, uint64_t h)
{
  call(cpu, kind == SDL_K_SURFACE ? rt_sdl_SDL_FreeSurface : rt_sdl_SDL_DestroyTexture, h, 0, 0, 0, 0);
}

static void dead_texture(guest_cpu *cpu) { texture_mode(cpu, dead, 0); }

/* Destroys a handle and counts how many more of its kind go before a new object gets its address. */
static void comes_back(guest_cpu *cpu, int kind, const char *what)
{
  const int size = kind == SDL_K_SURFACE ? 96 : 16;
  int stopped = 0, early = 0;
  dead = make_one(cpu, kind);
  destroy_one(cpu, kind, dead);
  memset(rt_ptr(dead, (uint64_t)size), 0xcc, (size_t)size); /* a guest that still writes there */
  for (int i = 0; i < 1024; i++) {
    if (i == 1000)
      stopped = stops(cpu, kind == SDL_K_SURFACE ? dead_fill : dead_texture, "was destroyed");
    const uint64_t h = make_one(cpu, kind);
    early += h == dead;
    destroy_one(cpu, kind, h);
  }
  expect_for(stopped && !early, what, "a destroyed handle stops after 1,000 more, and is not reused before 1,024");
  const uint64_t h = make_one(cpu, kind);
  int zeroed = 1;
  for (int i = 0; i < 16; i++)
    zeroed = zeroed && rt_ptr(h, 16)[i] == 0;
  expect_for(h == dead && (kind == SDL_K_SURFACE ? is_new(h, 1, 1) : zeroed), what,
             "after exactly 1,024 more, its address serves a new object, its block zeroed");
  destroy_one(cpu, kind, h);
}

static void reuse(guest_cpu *cpu)
{
  comes_back(cpu, SDL_K_SURFACE, "surfaces");
  comes_back(cpu, SDL_K_TEXTURE, "textures");
  uint64_t top = 0;
  size_t entries = 0;
  for (int i = 0; i < 100000; i++) {
    if (i == 2000) {
      top = c_heap_top;
      entries = sdl_nhandles;
    }
    const uint64_t s = make(cpu, 4, 4, ARGB), t = from_surface(cpu, s);
    drop(cpu, s);
    call(cpu, rt_sdl_SDL_DestroyTexture, t, 0, 0, 0, 0);
  }
  expect(c_heap_top == top && sdl_nhandles == entries,
         "after 2,000 surface and texture pairs, 98,000 more grow neither the heap nor the handle table");
  comes_back(cpu, SDL_K_SURFACE, "surfaces, after that");
  comes_back(cpu, SDL_K_TEXTURE, "textures, after that");
}

static void quit(guest_cpu *cpu)
{
  const uint64_t s = make(cpu, 2, 1, ARGB), d = make(cpu, 2, 1, ARGB), t = from_surface(cpu, s);
  const uint64_t old = win;
  draw(s, "ab");
  call(cpu, rt_sdl_SDL_Quit, 0, 0, 0, 0, 0);
  expect(sdl_find(win)->dead && sdl_find(ren)->dead && sdl_find(t)->dead,
         "SDL_Quit destroys the window, the renderer and the texture");
  blit(cpu, s, 0, d, 0);
  expect(looks(d, "ab"), "surfaces outlive SDL_Quit");
  call(cpu, rt_sdl_SDL_Init, 0x20, 0, 0, 0, 0);
  int early = 0;
  for (int i = 0; i < 1023; i++) {
    win = call(cpu, rt_sdl_SDL_CreateWindow, 0, 0, 0, 1280, 720);
    early += win == old;
    call(cpu, rt_sdl_SDL_DestroyWindow, win, 0, 0, 0, 0);
  }
  win = call(cpu, rt_sdl_SDL_CreateWindow, 0, 0, 0, 1280, 720);
  early += win == old;
  call(cpu, rt_sdl_SDL_DestroyWindow, win, 0, 0, 0, 0);
  win = call(cpu, rt_sdl_SDL_CreateWindow, 0, 0, 0, 1280, 720);
  expect(!early && win == old, "windows come back after 1,024 more too");
  ren = call(cpu, rt_sdl_SDL_CreateRenderer, win, 0, 0, 0, 0);
  const uint64_t again = from_surface(cpu, s);
  show(cpu, again, 2);
  expect(px(0) == ((uint32_t)'a' << 8 | 0xff) && px(1) == ((uint32_t)'b' << 8 | 0xff),
         "a surface made before SDL_Quit gives a texture after a new SDL_Init");
  drop(cpu, s);
  drop(cpu, d);
  call(cpu, rt_sdl_SDL_Quit, 0, 0, 0, 0, 0);
}

/* The guest program's main. */
static void guest_main(guest_cpu *cpu)
{
  structs(cpu);
  colours(cpu);
  fills(cpu);
  clipping(cpu);
  blending(cpu);
  keys(cpu);
  locks_and_counts(cpu);
  textures(cpu);
  opaque_textures(cpu);
  stop_cases(cpu);
  reuse(cpu);
  quit(cpu);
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
