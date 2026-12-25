/* Host test for ticket 048: windows of any size, fullscreen and the display modes in the SDL2 wrappers
 * (translator/runtime/sdl.c, RT_SDL_HOST_WINDOW; the rules are in docs/translator.md, "SDL2 windows (048)"), and where a
 * window's frame goes on the screen (picture_window in apps/sdlrender/source/picture.c). No SDL and no RSX are involved: the
 * sizes, flags, modes and events expected here are what SDL 2.28.5's own code gave for the same calls. As in sdl_view_test.c,
 * the wrappers run inside a hand-made guest program started through rt_start, and the calls that must stop (exit 3) run in a
 * child process. tests/big-endian/sdl_window_test.c runs the same file on a big-endian CPU, with the same expected output.
 * Prints what it checks; exits 0 only when every check passes. */
#define _POSIX_C_SOURCE 200809L
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PICTURE
#define RT_SDL_HOST_WINDOW
#include "../../translator/runtime/runtime.c"

#include <sys/wait.h>

#include "../../apps/sdlrender/source/picture.c"
#include "../../engine/src/font8x8.c"
#include "../../engine/src/sprite.c"

#define MAIN_ADDR UINT64_C(0x10000)
#define RECT (MAIN_ADDR + 0x100)  /* a guest SDL_Rect */
#define OUT (MAIN_ADDR + 0x200)   /* ints for the queries, or an SDL_DisplayMode */
#define EVENT (MAIN_ADDR + 0x300) /* an SDL_Event */
#define PIX (MAIN_ADDR + 0x400)   /* a texture's pixels */
#define GARBAGE UINT64_C(0xdeadbeef00000000) /* upper register bits the caller leaves undefined */

#define ABGR8888 UINT64_C(0x16762004)
#define STATIC_ 0
#define TARGET 2
#define FULLSCREEN 1
#define DESKTOP 0x1001

static int failures;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    failures++;
}

/* A text that a check got, against the one it wants. */
static void same(const char *got, const char *want, const char *what)
{
  expect(strcmp(got, want) == 0, what);
  if (strcmp(got, want) != 0)
    printf("     got  \"%s\"\n     want \"%s\"\n", got, want);
}

/* ---- The hooks: which one a present came through, and what it gave */

static char hook; /* 'f' for the framebuffer, 'p' for the picture, 'w' for the window, 0 for none */
static const uint8_t *fb;
static uint32_t fb_stride, fb_w, fb_h;

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  hook = 'f';
  fb = rgba;
  fb_stride = stride;
  fb_w = 1280;
  fb_h = 720;
}

void rt_sdl_host_picture(const rt_sdl_picture *p)
{
  (void)p;
  hook = 'p';
}

void rt_sdl_host_window(const uint8_t *rgba, uint32_t stride, uint32_t w, uint32_t h)
{
  hook = 'w';
  fb = rgba;
  fb_stride = stride;
  fb_w = w;
  fb_h = h;
}

/* ---- The calls */

static uint64_t win, ren, tex, tgt; /* tex: 2x2 texels; tgt: a 64x32 render target */

static uint64_t call(guest_cpu *cpu, void (*fn)(guest_cpu *, uint64_t), uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3,
                     uint64_t a4, uint64_t a5)
{
  cpu->x[0] = a0;
  cpu->x[1] = a1;
  cpu->x[2] = a2;
  cpu->x[3] = a3;
  cpu->x[4] = a4;
  cpu->x[5] = a5;
  fn(cpu, MAIN_ADDR);
  return cpu->x[0];
}

static uint64_t arg(int32_t v)
{
  return GARBAGE | (uint32_t)v;
}

static int32_t out(int i)
{
  return (int32_t)g_ld32(OUT + 4 * (uint64_t)i, 0);
}

static uint64_t rect(int32_t x, int32_t y, int32_t w, int32_t h)
{
  g_st32(RECT, (uint32_t)x, 0);
  g_st32(RECT + 4, (uint32_t)y, 0);
  g_st32(RECT + 8, (uint32_t)w, 0);
  g_st32(RECT + 12, (uint32_t)h, 0);
  return RECT;
}

static void size(guest_cpu *cpu, int32_t w, int32_t h) { call(cpu, rt_sdl_SDL_SetWindowSize, win, arg(w), arg(h), 0, 0, 0); }

static uint64_t fullscreen(guest_cpu *cpu, uint32_t flags)
{
  return call(cpu, rt_sdl_SDL_SetWindowFullscreen, win, GARBAGE | flags, 0, 0, 0, 0);
}

static void colour(guest_cpu *cpu, unsigned r, unsigned g, unsigned b)
{
  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, r, g, b, 255, 0);
}

static void clear(guest_cpu *cpu)
{
  colour(cpu, 1, 2, 3);
  call(cpu, rt_sdl_SDL_RenderClear, ren, 0, 0, 0, 0, 0);
}

static void fill(guest_cpu *cpu, int32_t x, int32_t y, int32_t w, int32_t h)
{
  call(cpu, rt_sdl_SDL_RenderFillRect, ren, rect(x, y, w, h), 0, 0, 0, 0);
}

static void target(guest_cpu *cpu, uint64_t texture) { call(cpu, rt_sdl_SDL_SetRenderTarget, ren, texture, 0, 0, 0, 0); }

static void scale(guest_cpu *cpu, float x, float y)
{
  uint32_t bits[2];
  memcpy(&bits[0], &x, 4);
  memcpy(&bits[1], &y, 4);
  cpu->v[0][0] = bits[0];
  cpu->v[1][0] = bits[1];
  call(cpu, rt_sdl_SDL_RenderSetScale, ren, 0, 0, 0, 0, 0);
}

static char present(guest_cpu *cpu)
{
  hook = 0;
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
  return hook;
}

/* "<window's size> out <output size> flags <flags> mode <current mode's size>" */
static const char *state(guest_cpu *cpu)
{
  static char text[128];
  int32_t v[6];
  call(cpu, rt_sdl_SDL_GetWindowSize, win, OUT, OUT + 4, 0, 0, 0);
  v[0] = out(0);
  v[1] = out(1);
  call(cpu, rt_sdl_SDL_GetRendererOutputSize, ren, OUT, OUT + 4, 0, 0, 0);
  v[2] = out(0);
  v[3] = out(1);
  call(cpu, rt_sdl_SDL_GetCurrentDisplayMode, arg(0), OUT, 0, 0, 0, 0);
  v[4] = out(1);
  v[5] = out(2);
  snprintf(text, sizeof text, "%dx%d out %dx%d flags %x mode %dx%d", (int)v[0], (int)v[1], (int)v[2], (int)v[3],
           (unsigned)call(cpu, rt_sdl_SDL_GetWindowFlags, win, 0, 0, 0, 0, 0), (int)v[4], (int)v[5]);
  return text;
}

/* The window events waiting: "<event>:<id>:<w>x<h>" each, 5 for RESIZED and 6 for SIZE_CHANGED. */
static const char *events(guest_cpu *cpu)
{
  static char text[256];
  size_t n = 0;
  text[0] = 0;
  while (call(cpu, rt_sdl_SDL_PollEvent, EVENT, 0, 0, 0, 0, 0))
    if (g_ld32(EVENT, 0) == 0x200 && n < sizeof text - 40)
      n += (size_t)snprintf(text + n, sizeof text - n, "%s%d:%u:%dx%d", n ? " " : "", (int)g_ld8(EVENT + 12, 0),
                            (unsigned)g_ld32(EVENT + 8, 0), (int)g_ld32(EVENT + 16, 0), (int)g_ld32(EVENT + 20, 0));
  return text;
}

static void open_window(guest_cpu *cpu, int32_t w, int32_t h, uint32_t flags)
{
  win = call(cpu, rt_sdl_SDL_CreateWindow, 0, 0, 0, arg(w), arg(h), GARBAGE | flags);
  ren = call(cpu, rt_sdl_SDL_CreateRenderer, win, arg(-1), 0, 0, 0, 0);
  tex = call(cpu, rt_sdl_SDL_CreateTexture, ren, ABGR8888, STATIC_, 2, 2, 0);
  tgt = call(cpu, rt_sdl_SDL_CreateTexture, ren, ABGR8888, TARGET, 64, 32, 0);
  for (int i = 0; i < 4; i++)
    g_st32(PIX + 4 * (uint64_t)i, 0xff102030u + (uint32_t)i, 0);
  call(cpu, rt_sdl_SDL_UpdateTexture, tex, 0, PIX, 8, 0, 0);
}

static void close_window(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_DestroyWindow, win, 0, 0, 0, 0, 0); }

/* ---- What was drawn */

static int is_colour(int32_t x, int32_t y, unsigned r, unsigned g, unsigned b)
{
  const uint8_t *p = fb + (size_t)y * fb_stride + (size_t)x * 4;
  return p[0] == r && p[1] == g && p[2] == b && p[3] == 255;
}

/* The box of the pixels that are not clear's colour: "x y w h", or "none". */
static const char *drawn(void)
{
  static char text[64];
  int32_t x0 = INT32_MAX, y0 = INT32_MAX, x1 = -1, y1 = -1;
  for (int32_t y = 0; y < (int32_t)fb_h; y++)
    for (int32_t x = 0; x < (int32_t)fb_w; x++)
      if (!is_colour(x, y, 1, 2, 3)) {
        x0 = x < x0 ? x : x0;
        x1 = x > x1 ? x : x1;
        y0 = y < y0 ? y : y0;
        y1 = y > y1 ? y : y1;
      }
  if (x1 < 0)
    return "none";
  snprintf(text, sizeof text, "%d %d %d %d", (int)x0, (int)y0, (int)(x1 - x0 + 1), (int)(y1 - y0 + 1));
  return text;
}

/* Clears, fills a rect that is larger than any window, presents, and gives the box that was drawn: the viewport cut by the
 * clip rect. */
static const char *whole_fill(guest_cpu *cpu)
{
  clear(cpu);
  colour(cpu, 9, 9, 9);
  fill(cpu, -4000, -4000, 9000, 9000);
  present(cpu);
  return drawn();
}

/* ---- The checks */

static void sizes_and_hooks(guest_cpu *cpu)
{
  static const int32_t sizes[][2] = {{640, 480}, {800, 600}, {641, 479}, {1920, 1080}, {1, 1}, {1280, 721}, {1279, 720}};
  printf("a window's size and its frame:\n");
  open_window(cpu, 640, 480, 0);
  same(state(cpu), "640x480 out 640x480 flags 606 mode 1920x1080", "a window has the size asked for");
  for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
    const int32_t w = sizes[i][0], h = sizes[i][1];
    char what[96];
    size(cpu, w, h);
    clear(cpu);
    colour(cpu, 250, 100, 50);
    fill(cpu, w - 1, h - 1, 5, 5); /* only the last pixel is in the window */
    snprintf(what, sizeof what, "%dx%d goes to the window hook, rows of w * 4 bytes, the last pixel in its place", (int)w, (int)h);
    expect(present(cpu) == 'w' && fb_w == (uint32_t)w && fb_h == (uint32_t)h && fb_stride == (uint32_t)w * 4 &&
               is_colour(w - 1, h - 1, 250, 100, 50) && ((w == 1 && h == 1) || is_colour(0, 0, 1, 2, 3)),
           what);
  }
  clear(cpu);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, 0, rect(0, 0, 32, 32), 0, 0);
  expect(present(cpu) == 'w', "a clear and a scaled copy in a 1279x720 window are not a picture");
  size(cpu, 1280, 400);
  clear(cpu);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, 0, rect(0, 0, 32, 32), 0, 0);
  expect(present(cpu) == 'w' && fb_h == 400, "nor in a 1280x400 one, whose screen has fewer rows than a picture's");
  size(cpu, 1280, 720);
  clear(cpu);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, 0, rect(0, 0, 32, 32), 0, 0);
  expect(present(cpu) == 'p', "in a 1280x720 window they are");
  size(cpu, 800, 600);
  expect(present(cpu) == 'w' && fb[0] == 0 && fb[3] == 0, "a resize drops the noted picture; the new frame starts all zero");
  size(cpu, 1280, 720);
  colour(cpu, 5, 5, 5);
  fill(cpu, 0, 0, 1, 1);
  expect(present(cpu) == 'f' && fb_stride == 5120, "any other 1280x720 frame goes to the framebuffer hook");
  events(cpu);
  size(cpu, 0, 480);
  size(cpu, 640, -1);
  same(state(cpu), "1280x720 out 1280x720 flags 606 mode 1920x1080", "SDL_SetWindowSize with a side below 1 changes nothing");
  same(events(cpu), "", "and sends nothing");
  g_st32(OUT, 7, 0);
  g_st32(OUT + 4, 7, 0);
  call(cpu, rt_sdl_SDL_GetWindowSize, win, 0, OUT + 4, 0, 0, 0);
  call(cpu, rt_sdl_SDL_GetWindowSize, win, 0, 0, 0, 0, 0);
  expect(out(0) == 7 && out(1) == 720, "SDL_GetWindowSize takes NULL for either side");
  close_window(cpu);
  open_window(cpu, 0, -5, 0);
  same(state(cpu), "1x1 out 1x1 flags 606 mode 1920x1080", "a window made with sides below 1 is 1x1");
  close_window(cpu);
}

static void size_events(guest_cpu *cpu)
{
  printf("events:\n");
  open_window(cpu, 640, 480, 0);
  same(events(cpu), "", "a new window sends none here");
  size(cpu, 800, 600);
  same(events(cpu), "6:3:800x600", "a resize sends one, with the window's id");
  size(cpu, 800, 600);
  same(events(cpu), "", "the same size sends none");
  size(cpu, 320, 240);
  size(cpu, 400, 300);
  same(events(cpu), "6:3:400x300", "of two resizes before a poll the last one's stays");
  g_st32(EVENT, 0x8000, 0); /* an SDL_USEREVENT */
  call(cpu, rt_sdl_SDL_PushEvent, EVENT, 0, 0, 0, 0, 0);
  size(cpu, 320, 240);
  size(cpu, 400, 300);
  expect(call(cpu, rt_sdl_SDL_PollEvent, EVENT, 0, 0, 0, 0, 0) == 1 && g_ld32(EVENT, 0) == 0x8000,
         "another event that waits stays where it is");
  same(events(cpu), "6:3:400x300", "before the resize's");
  fullscreen(cpu, FULLSCREEN);
  same(events(cpu), "6:3:1280x720 5:3:1280x720", "a fullscreen mode of another size sends both");
  fullscreen(cpu, DESKTOP);
  fullscreen(cpu, FULLSCREEN);
  same(events(cpu), "5:3:1280x720 6:3:1280x720 5:3:1280x720", "two such changes before a poll send three, all with the last size");
  fullscreen(cpu, 0);
  same(events(cpu), "6:3:1280x720", "leaving fullscreen sends one");
  fullscreen(cpu, 0);
  fullscreen(cpu, 0x1000);
  same(events(cpu), "", "the flags it has, or the desktop bit alone, send none");
  call(cpu, rt_sdl_SDL_EventState, 0x200, arg(0), 0, 0, 0, 0);
  size(cpu, 640, 480);
  fullscreen(cpu, FULLSCREEN);
  same(events(cpu), "", "nor does anything when window events are disabled");
  call(cpu, rt_sdl_SDL_EventState, 0x200, arg(1), 0, 0, 0, 0);
  close_window(cpu);
}

static void fullscreens(guest_cpu *cpu)
{
  printf("fullscreen:\n");
  open_window(cpu, 640, 480, 0x20);
  expect(fullscreen(cpu, FULLSCREEN) == 0, "SDL_SetWindowFullscreen gives 0");
  same(state(cpu), "1280x720 out 1280x720 flags 627 mode 1280x720", "from 640x480 it is 1280x720, the smallest mode that holds it");
  size(cpu, 1000, 800);
  same(state(cpu), "1920x1080 out 1920x1080 flags 627 mode 1920x1080", "a size asked for in fullscreen picks the mode again");
  size(cpu, 1280, 720);
  same(state(cpu), "1280x720 out 1280x720 flags 627 mode 1280x720", "also a smaller one");
  fullscreen(cpu, DESKTOP);
  same(state(cpu), "1920x1080 out 1920x1080 flags 1627 mode 1920x1080", "desktop fullscreen is 1920x1080");
  size(cpu, 320, 240);
  same(state(cpu), "1920x1080 out 1920x1080 flags 1627 mode 1920x1080", "whatever size is asked for");
  fullscreen(cpu, FULLSCREEN);
  same(state(cpu), "1280x720 out 1280x720 flags 627 mode 1280x720", "but that size picks the next mode, not the present one");
  fullscreen(cpu, DESKTOP);
  size(cpu, 1000, 800);
  fullscreen(cpu, FULLSCREEN);
  same(state(cpu), "1920x1080 out 1920x1080 flags 627 mode 1920x1080", "a larger one a larger mode");
  fullscreen(cpu, DESKTOP);
  fullscreen(cpu, 0);
  same(state(cpu), "1920x1080 out 1920x1080 flags 626 mode 1920x1080", "a window that leaves fullscreen keeps its size");
  size(cpu, 640, 480);
  fullscreen(cpu, 0x1000);
  same(state(cpu), "640x480 out 640x480 flags 1626 mode 1920x1080", "the desktop bit alone is only a flag");
  close_window(cpu);
  open_window(cpu, 640, 480, FULLSCREEN);
  same(state(cpu), "1280x720 out 1280x720 flags 607 mode 1280x720", "a window can be made in fullscreen");
  size(cpu, 1920, 1080);
  fullscreen(cpu, 0);
  size(cpu, 1000, 800);
  fullscreen(cpu, FULLSCREEN);
  same(state(cpu), "1280x720 out 1280x720 flags 607 mode 1280x720", "and then has the same mode every time");
  close_window(cpu);
  open_window(cpu, 640, 480, DESKTOP);
  same(state(cpu), "1920x1080 out 1920x1080 flags 1607 mode 1920x1080", "or in desktop fullscreen");
  size(cpu, 640, 480);
  fullscreen(cpu, FULLSCREEN);
  same(state(cpu), "1920x1080 out 1920x1080 flags 607 mode 1920x1080", "whose mode stays too");
  close_window(cpu);
  open_window(cpu, 640, 480, 0x8 | FULLSCREEN);
  same(state(cpu), "1280x720 out 1280x720 flags 60b mode 1920x1080", "a hidden one has the size but not the mode");
  close_window(cpu);
  open_window(cpu, 640, 480, 0x8);
  events(cpu);
  fullscreen(cpu, DESKTOP);
  same(state(cpu), "640x480 out 640x480 flags 160b mode 1920x1080", "a hidden window does not go to fullscreen");
  same(events(cpu), "", "and sends nothing");
  close_window(cpu);
  open_window(cpu, 640, 480, 0x13a130);
  same(state(cpu), "640x480 out 640x480 flags 13a736 mode 1920x1080", "the flags that SDL keeps from SDL_CreateWindow");
  close_window(cpu);
  open_window(cpu, 640, 480, 0x80);
  same(state(cpu), "640x480 out 640x480 flags 606 mode 1920x1080", "maximized is not one of them");
  close_window(cpu);
}

static void views(guest_cpu *cpu)
{
  printf("the view after a resize:\n");
  open_window(cpu, 640, 480, 0);
  call(cpu, rt_sdl_SDL_RenderSetViewport, ren, rect(10, 20, 30, 40), 0, 0, 0, 0);
  same(whole_fill(cpu), "10 20 30 40", "a viewport");
  size(cpu, 800, 600);
  same(whole_fill(cpu), "0 0 800 600", "becomes the whole window");
  call(cpu, rt_sdl_SDL_RenderSetClipRect, ren, rect(100, 50, 200, 150), 0, 0, 0, 0);
  size(cpu, 640, 480);
  same(whole_fill(cpu), "100 50 200 150", "the clip rect stays");
  call(cpu, rt_sdl_SDL_RenderSetClipRect, ren, 0, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_RenderSetLogicalSize, ren, 160, 90, 0, 0, 0);
  same(whole_fill(cpu), "0 60 640 360", "a logical size of 16:9 in 640x480");
  size(cpu, 1920, 1080);
  same(whole_fill(cpu), "0 0 1920 1080", "is fitted again in 1920x1080");
  size(cpu, 1280, 600);
  clear(cpu);
  colour(cpu, 9, 9, 9);
  fill(cpu, 0, 0, 80, 45);
  present(cpu);
  same(drawn(), "107 0 533 300", "and in 1280x600, with its scale");
  call(cpu, rt_sdl_SDL_RenderSetLogicalSize, ren, 0, 0, 0, 0, 0);
  size(cpu, 640, 480);
  same(whole_fill(cpu), "0 0 640 480", "until it is taken away");
  call(cpu, rt_sdl_SDL_RenderSetLogicalSize, ren, 160, 90, 0, 0, 0);
  target(cpu, tgt);
  size(cpu, 800, 600);
  target(cpu, 0);
  same(whole_fill(cpu), "0 75 800 450", "also when a texture is the target during the resize");
  call(cpu, rt_sdl_SDL_RenderSetLogicalSize, ren, 0, 0, 0, 0, 0);
  scale(cpu, 2.0f, 3.0f);
  size(cpu, 640, 480);
  clear(cpu);
  colour(cpu, 9, 9, 9);
  fill(cpu, 0, 0, 10, 10);
  present(cpu);
  same(drawn(), "0 0 20 30", "a scale stays");
  scale(cpu, 1.0f, 1.0f);
  target(cpu, tgt);
  call(cpu, rt_sdl_SDL_RenderSetViewport, ren, rect(1, 1, 2, 2), 0, 0, 0, 0);
  size(cpu, 800, 600);
  clear(cpu);
  colour(cpu, 9, 9, 9);
  fill(cpu, 0, 0, 100, 100);
  call(cpu, rt_sdl_SDL_GetRendererOutputSize, ren, OUT, OUT + 4, 0, 0, 0);
  expect(out(0) == 64 && out(1) == 32, "a target texture stays the target");
  target(cpu, 0);
  clear(cpu);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tgt, 0, rect(0, 0, 64, 32), 0, 0);
  present(cpu);
  same(drawn(), "0 0 64 32", "its viewport is whole again");
  same(whole_fill(cpu), "0 0 800 600", "and so is the window's");
  call(cpu, rt_sdl_SDL_EventState, 0x200, arg(0), 0, 0, 0, 0);
  size(cpu, 640, 480);
  size(cpu, 1000, 800);
  same(whole_fill(cpu), "0 0 800 600", "with window events disabled the viewport stays, as SDL's does");
  call(cpu, rt_sdl_SDL_EventState, 0x200, arg(1), 0, 0, 0, 0);
  close_window(cpu);
  win = call(cpu, rt_sdl_SDL_CreateWindow, 0, 0, 0, 640, 480, 0);
  size(cpu, 320, 240);
  ren = call(cpu, rt_sdl_SDL_CreateRenderer, win, arg(-1), 0, 0, 0, 0);
  same(state(cpu), "320x240 out 320x240 flags 606 mode 1920x1080", "a renderer made after a resize has the new size");
  close_window(cpu);
}

static void modes(guest_cpu *cpu)
{
  static const uint8_t first[24] = {0x04, 0x20, 0x46, 0x16, 0x80, 0x07, 0, 0, 0x38, 0x04, 0, 0, 60};
  static const uint8_t second[24] = {0x04, 0x20, 0x46, 0x16, 0x00, 0x05, 0, 0, 0xd0, 0x02, 0, 0, 60};
  uint8_t got[2][24];
  printf("the display:\n");
  expect(call(cpu, rt_sdl_SDL_GetNumDisplayModes, arg(0), 0, 0, 0, 0, 0) == 2, "two modes");
  for (uint64_t i = 0; i < 2; i++) {
    for (uint64_t k = 0; k < 24; k++)
      g_st8(OUT + k, 0xee, 0);
    expect(call(cpu, rt_sdl_SDL_GetDisplayMode, arg(0), arg((int32_t)i), OUT, 0, 0, 0) == 0, "SDL_GetDisplayMode gives 0");
    for (uint64_t k = 0; k < 24; k++)
      got[i][k] = (uint8_t)g_ld8(OUT + k, 0);
  }
  expect(memcmp(got[0], first, 24) == 0, "the first is 1920x1080 at 60 Hz, byte for byte");
  expect(memcmp(got[1], second, 24) == 0, "the second is 1280x720 at 60 Hz, byte for byte");
  expect(call(cpu, rt_sdl_SDL_GetDesktopDisplayMode, arg(0), OUT, 0, 0, 0, 0) == 0 && out(1) == 1920 && out(2) == 1080,
         "the desktop's is 1920x1080");
  expect(call(cpu, rt_sdl_SDL_GetDisplayMode, arg(0), arg(1), 0, 0, 0, 0) == 0, "a NULL mode gives 0");
  g_st32(OUT + 4, 7, 0);
  expect((uint32_t)call(cpu, rt_sdl_SDL_GetDisplayMode, arg(0), arg(2), OUT, 0, 0, 0) == UINT32_MAX &&
             (uint32_t)call(cpu, rt_sdl_SDL_GetDisplayMode, arg(0), arg(-1), OUT, 0, 0, 0) == UINT32_MAX &&
             (uint32_t)call(cpu, rt_sdl_SDL_GetNumDisplayModes, arg(1), 0, 0, 0, 0, 0) == UINT32_MAX &&
             (uint32_t)call(cpu, rt_sdl_SDL_GetCurrentDisplayMode, arg(-1), OUT, 0, 0, 0, 0) == UINT32_MAX &&
             (uint32_t)call(cpu, rt_sdl_SDL_GetDesktopDisplayMode, arg(1), OUT, 0, 0, 0, 0) == UINT32_MAX && out(1) == 7,
         "a mode or a display that does not exist gives -1 and writes nothing");
}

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

static void too_wide(guest_cpu *cpu) { open_window(cpu, 1921, 1080, 0); }
static void too_high(guest_cpu *cpu) { open_window(cpu, 1920, 1081, 0); }
static void second_window(guest_cpu *cpu) { open_window(cpu, 640, 480, 0); open_window(cpu, 640, 480, 0); }
static void resize_too_wide(guest_cpu *cpu) { open_window(cpu, 640, 480, 0); size(cpu, 1921, 1080); }
static void not_a_window(guest_cpu *cpu) { open_window(cpu, 640, 480, 0); win = ren; size(cpu, 800, 600); }
static void no_video(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_Quit, 0, 0, 0, 0, 0, 0); call(cpu, rt_sdl_SDL_GetNumDisplayModes, 0, 0, 0, 0, 0, 0); }

static void stop_cases(guest_cpu *cpu)
{
  printf("what stops:\n");
  expect(stops(cpu, too_wide), "a window of 1921x1080");
  expect(stops(cpu, too_high), "a window of 1920x1081");
  expect(stops(cpu, resize_too_wide), "a resize to 1921x1080");
  expect(stops(cpu, second_window), "a second window");
  expect(stops(cpu, not_a_window), "a renderer for a window");
  expect(stops(cpu, no_video), "a display call without SDL_INIT_VIDEO");
}

static void ids(guest_cpu *cpu)
{
  printf("window ids:\n");
  open_window(cpu, 640, 480, 0);
  events(cpu);
  size(cpu, 800, 600);
  close_window(cpu);
  open_window(cpu, 640, 480, 0);
  size(cpu, 320, 240);
  same(events(cpu), "6:13:800x600 6:14:320x240", "each window has its own; an old one's event stays");
  call(cpu, rt_sdl_SDL_Quit, 0, 0, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_Init, 0x20, 0, 0, 0, 0, 0);
  open_window(cpu, 640, 480, 0);
  size(cpu, 320, 240);
  same(events(cpu), "6:1:320x240", "they start again at 1 after SDL_Quit");
}

/* picture_window's view of a w x h window on a screen of sw x sh, as "w x h pitch filter: x y w h". */
static void box(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh, int keep, const char *want)
{
  char got[96], what[128];
  const picture_view v = picture_window(w, h, sw, sh, keep);
  snprintf(got, sizeof got, "%u %u pitch %u %s: %d %d %d %d", (unsigned)v.width, (unsigned)v.height, (unsigned)v.pitch,
           v.linear ? "linear" : "nearest", (int)v.x, (int)v.y, (int)v.w, (int)v.h);
  snprintf(what, sizeof what, "%ux%u on %ux%u, %s", (unsigned)w, (unsigned)h, (unsigned)sw, (unsigned)sh, keep ? "shape kept" : "stretched");
  same(got, want, what);
}

static void boxes(void)
{
  uint32_t most = 0;
  int inside = 1;
  printf("the box on the 1280x720 virtual screen:\n");
  expect(PICTURE_KEEP_SHAPE == 0, "the default is to stretch");
  box(640, 480, 1280, 720, 0, "640 480 pitch 2560 linear: 0 0 1280 720");
  box(640, 360, 1280, 720, 0, "640 360 pitch 2560 nearest: 0 0 1280 720");
  box(640, 360, 1920, 1080, 0, "640 360 pitch 2560 nearest: 0 0 1280 720");
  box(1920, 1080, 1280, 720, 0, "1920 1080 pitch 7680 linear: 0 0 1280 720");
  box(1920, 1080, 1920, 1080, 0, "1920 1080 pitch 7680 nearest: 0 0 1280 720");
  box(1280, 720, 1280, 720, 0, "1280 720 pitch 5120 nearest: 0 0 1280 720");
  box(1, 1, 1280, 720, 0, "1 1 pitch 64 nearest: 0 0 1280 720");
  box(1, 1080, 1280, 720, 0, "1 1080 pitch 64 linear: 0 0 1280 720");
  box(1920, 1, 1280, 720, 0, "1920 1 pitch 7680 linear: 0 0 1280 720");
  box(320, 240, 1280, 720, 0, "320 240 pitch 1280 nearest: 0 0 1280 720");
  box(641, 479, 1280, 720, 0, "641 479 pitch 2624 linear: 0 0 1280 720");
  box(640, 480, 1280, 720, 1, "640 480 pitch 2560 linear: 160 0 960 720");
  box(320, 240, 1280, 720, 1, "320 240 pitch 1280 nearest: 160 0 960 720");
  box(641, 479, 1280, 720, 1, "641 479 pitch 2624 linear: 158 0 963 720");
  box(1280, 400, 1280, 720, 1, "1280 400 pitch 5120 nearest: 0 160 1280 400");
  box(1280, 720, 1280, 720, 1, "1280 720 pitch 5120 nearest: 0 0 1280 720");
  box(1, 1, 1280, 720, 1, "1 1 pitch 64 nearest: 280 0 720 720");
  box(1920, 1080, 1920, 1080, 1, "1920 1080 pitch 7680 nearest: 0 0 1280 720");
  box(1, 1080, 1280, 720, 1, "1 1080 pitch 64 linear: 639 0 1 720");
  box(1920, 1, 1280, 720, 1, "1920 1 pitch 7680 linear: 0 359 1280 1");
  for (uint32_t w = 1; w <= 1920; w++)
    for (uint32_t h = 1; h <= 1080; h += h < 1080 ? 13 : 1) {
      const picture_view v = picture_window(w, h, 1280, 720, 1);
      if (v.pitch * h > most)
        most = v.pitch * h;
      inside &= v.x >= 0 && v.y >= 0 && v.w >= 1 && v.h >= 1 && v.x + v.w <= 1280 && v.y + v.h <= 720 && (v.w == 1280 || v.h == 720);
    }
  expect(inside, "every window's box lies on the screen and touches two of its edges");
  expect(most <= PICTURE_WINDOW_BYTES && picture_window(1920, 1080, 1280, 720, 0).pitch * 1080 == PICTURE_WINDOW_BYTES,
         "every window fits in the texture");
}

static void guest_main(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_Init, 0x20, 0, 0, 0, 0, 0);
  sizes_and_hooks(cpu);
  size_events(cpu);
  fullscreens(cpu);
  views(cpu);
  modes(cpu);
  stop_cases(cpu);
  ids(cpu);
  boxes();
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
