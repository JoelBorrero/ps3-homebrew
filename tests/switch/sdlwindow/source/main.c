/* SDL2 window test program (ticket 048), written for this project. It goes through six windows, for ever:
 *   1. a 640x480 window, the program's first;
 *   2. SDL_SetWindowSize to 800x600;
 *   3. the same to 1280x720, where a frame is one scaled copy, the kind of frame the PS3 lets the RSX scale (042);
 *   4. SDL_WINDOW_FULLSCREEN from 640x480: SDL takes the smallest display mode that holds the window, 1280x720;
 *   5. SDL_WINDOW_FULLSCREEN_DESKTOP: 1920x1080;
 *   6. a 320x240 window with a logical size of 160x120.
 * Each picture but the third has a white frame one pixel wide on the window's edge, a grid of squares, a circle, the window's
 * size in digits and a bar that moves one pixel a frame. So a wrong size, a wrong pitch, a cut edge or a stretch shows at a
 * glance: on a 16:9 screen the circle is round only in a 16:9 window, or when the player keeps the window's shape.
 *
 * It prints what SDL says of each window (size, output size, flags, display mode) and the window events SDL sends, but not
 * those a Switch's SDL sends when a window is made, which the PS3's does not (docs/translator.md, "SDL2 windows (048)").
 * The first round is quick, QUICK frames a window, and is what the lanes play; from the second on a window stays for PART
 * frames, 3 seconds. Everything depends on the frame number only, and the program runs until it is asked to quit. The lanes
 * hash some of its frames (tests/switch-host/xlat_sdlwindow, tests/switch-ps3-emulator/sdlwindow_frames). */
#include <stdio.h>

#include <SDL.h>

#define PARTS 6
#define QUICK 15 /* the frames of each window in the first round */
#define PART 180 /* and in the others */
#define PANEL 48 /* the third part's texture, a side */

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *panel;

/* The digits and the x, 3x5, three bits a row, the top row highest. */
static const Uint16 glyphs[11] = {075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717, 005250};

static void fill(int x, int y, int w, int h, int r, int g, int b)
{
  const SDL_Rect box = {x, y, w, h};
  SDL_SetRenderDrawColor(ren, (Uint8)r, (Uint8)g, (Uint8)b, 255);
  SDL_RenderFillRect(ren, &box);
}

/* "<w>x<h>" around cx, cy, each glyph's dot a square of dot pixels. */
static void draw_size(int w, int h, int cx, int cy, int dot)
{
  char text[24];
  const int length = snprintf(text, sizeof text, "%dx%d", w, h);
  int x = cx - (4 * length - 1) * dot / 2;
  const int y = cy - 5 * dot / 2;
  for (const char *c = text; *c; c++, x += 4 * dot) {
    const int glyph = *c == 'x' ? 10 : *c - '0';
    for (int i = 0; i < 15; i++)
      if (glyphs[glyph] >> (14 - i) & 1)
        fill(x + i % 3 * dot, y + i / 3 * dot, dot, dot, 255, 255, 255);
  }
}

/* A circle one pixel thick (the midpoint method, in integers). */
static void draw_circle(int cx, int cy, int radius)
{
  SDL_SetRenderDrawColor(ren, 255, 220, 0, 255);
  for (int x = radius, y = 0, e = 1 - radius; y <= x; y++) {
    const SDL_Point points[8] = {{cx + x, cy + y}, {cx - x, cy + y}, {cx + x, cy - y}, {cx - x, cy - y},
                                 {cx + y, cy + x}, {cx - y, cy + x}, {cx + y, cy - x}, {cx - y, cy - x}};
    SDL_RenderDrawPoints(ren, points, 8);
    if (e < 0) {
      e += 2 * y + 3;
    } else {
      x--;
      e += 2 * (y - x) + 3;
    }
  }
}

/* The part's picture k, w x h in the renderer's own coordinates; the size written is the window's. */
static void draw_window(int k, int w, int h, int ww, int wh)
{
  const int cell = h / 12;
  SDL_SetRenderDrawColor(ren, 16, 40, 72, 255);
  SDL_RenderClear(ren);
  SDL_SetRenderDrawColor(ren, 60, 96, 140, 255);
  for (int x = cell; x < w; x += cell)
    SDL_RenderDrawLine(ren, x, 0, x, h - 1);
  for (int y = cell; y < h; y += cell)
    SDL_RenderDrawLine(ren, 0, y, w - 1, y);
  fill(k % w, h - 2 * cell, cell, cell, 220, 60, 40);
  draw_circle(w / 2, h / 2, h / 3);
  draw_size(ww, wh, w / 2, h / 2, h / 60);
  const SDL_Rect edge = {0, 0, w, h};
  SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
  SDL_RenderDrawRect(ren, &edge);
}

static void make_panel(void)
{
  static Uint32 pixels[PANEL * PANEL]; /* ABGR8888: A << 24 | B << 16 | G << 8 | R */
  for (int y = 0; y < PANEL; y++)
    for (int x = 0; x < PANEL; x++) {
      const int dx = 2 * x - PANEL + 1, dy = 2 * y - PANEL + 1;
      pixels[y * PANEL + x] = dx * dx + dy * dy < PANEL * PANEL * 3 / 4 ? 0xff00dcffu
                              : (x / 8 + y / 8) % 2                  ? 0xff8c603cu
                                                                     : 0xff482810u;
    }
  panel = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, PANEL, PANEL);
  SDL_UpdateTexture(panel, NULL, pixels, PANEL * 4);
}

static void draw_panel(int k)
{
  const SDL_Rect box = {k * 3, 48, PANEL * 13, PANEL * 13};
  SDL_SetRenderDrawColor(ren, 16, 40, 72, 255);
  SDL_RenderClear(ren);
  SDL_RenderCopy(ren, panel, NULL, &box);
}

/* The events waiting; 0 when one asks the program to quit. */
static int read_events(int print)
{
  SDL_Event e;
  int go = 1;
  while (SDL_PollEvent(&e)) {
    if (e.type == SDL_QUIT)
      go = 0;
    if (print && e.type == SDL_WINDOWEVENT &&
        (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_RESIZED))
      printf("  window %d: %s %dx%d\n", (int)e.window.windowID,
             e.window.event == SDL_WINDOWEVENT_RESIZED ? "resized" : "size changed", (int)e.window.data1,
             (int)e.window.data2);
  }
  return go;
}

static void print_window(int part)
{
  int w, h, ow, oh;
  SDL_DisplayMode mode;
  SDL_GetWindowSize(win, &w, &h);
  SDL_GetRendererOutputSize(ren, &ow, &oh);
  SDL_GetCurrentDisplayMode(0, &mode);
  printf("part %d: window %dx%d, output %dx%d, flags %x, mode %dx%d\n", part + 1, w, h, ow, oh,
         (unsigned)SDL_GetWindowFlags(win), mode.w, mode.h);
}

static void print_modes(void)
{
  SDL_DisplayMode mode;
  const int n = SDL_GetNumDisplayModes(0);
  for (int i = 0; i < n; i++)
    if (SDL_GetDisplayMode(0, i, &mode) == 0)
      printf("display mode %d of %d: %dx%d, %d Hz, format %x\n", i, n, mode.w, mode.h, mode.refresh_rate, (unsigned)mode.format);
  SDL_GetDesktopDisplayMode(0, &mode);
  printf("desktop: %dx%d\n", mode.w, mode.h);
}

/* What changes at a part's first frame; again is whether it is not the first round. */
static void start_part(int part, int again)
{
  switch (part) {
  case 0:
    if (again) {
      SDL_RenderSetLogicalSize(ren, 0, 0);
      SDL_SetWindowSize(win, 640, 480);
    }
    break;
  case 1:
    SDL_SetWindowSize(win, 800, 600);
    break;
  case 2:
    SDL_SetWindowSize(win, 1280, 720);
    break;
  case 3:
    SDL_SetWindowSize(win, 640, 480);
    SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN);
    break;
  case 4:
    SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    break;
  default:
    SDL_SetWindowFullscreen(win, 0);
    SDL_SetWindowSize(win, 320, 240);
    SDL_RenderSetLogicalSize(ren, 160, 120);
    break;
  }
}

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    printf("SDL_Init failed: %s\n", SDL_GetError());
    return 1;
  }
  print_modes();
  win = SDL_CreateWindow("sdlwindow", 0, 0, 640, 480, SDL_WINDOW_RESIZABLE);
  ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!win || !ren) {
    printf("SDL setup failed: %s\n", SDL_GetError());
    return 1;
  }
  make_panel();
  read_events(0);

  for (int f = 0;; f++) {
    const int later = f - QUICK * PARTS; /* below 0 in the first round */
    const int part = later < 0 ? f / QUICK : later / PART % PARTS, k = later < 0 ? f % QUICK : later % PART;
    int w, h;
    if (k == 0) {
      start_part(part, later >= 0);
      print_window(part);
    }
    if (!read_events(1))
      break;
    SDL_GetWindowSize(win, &w, &h);
    if (part == 2)
      draw_panel(k);
    else if (part == 5)
      draw_window(k, 160, 120, w, h);
    else
      draw_window(k, w, h, w, h);
    SDL_RenderPresent(ren);
  }

  SDL_DestroyTexture(panel);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
