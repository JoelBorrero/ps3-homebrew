/* SDL2 view test program (ticket 035), written for this project. It draws SDLVIEW_TEST_FRAMES frames with SDL2's 2D
 * renderer, animated only by the frame number (no clock), then shuts SDL down. The translator replaces every SDL call
 * with a wrapper in the runtime (translator/runtime/sdl.c); the lanes hash frames 1, 2, 30, 60 and 120
 * (tests/switch-host/xlat_sdlview, tests/switch-ps3-emulator/sdlview_frames).
 *
 * What it covers, on top of tests/switch/sdlrender: SDL_RenderCopyEx (0, 90 and in-between angles, both flips, a centre
 * off the middle, an uneven scale), the texture colour mod, points, lines, blended polylines (open and closed) and
 * outlines, a scale, a logical size that letterboxes, a viewport with a clip rect, a target texture redrawn each frame
 * with a scale and a clip rect set on it, SDL_QueryTexture and SDL_GetRendererOutputSize with NULL pointers.
 * Some ints reach SDL in registers whose upper halves are not clean (the *_dirty functions), and some Uint8s come from
 * ints beyond 8 bits: the callee must use only the low bits. */
#include <stdint.h>
#include <stdio.h>

#include <SDL.h>

#ifndef SDLVIEW_TEST_FRAMES
#define SDLVIEW_TEST_FRAMES 120
#endif

#define W 1280
#define H 720
#define TS 32  /* the sprite's size */
#define GW 96  /* the target texture's size */
#define GH 64

static Uint32 sprite[TS * TS]; /* ABGR8888: A << 24 | B << 16 | G << 8 | R */

/* Its low 32 bits are 0; the compiler cannot know. */
static volatile uint64_t dirty = UINT64_C(0x5a5a5a5a00000000);

/* The int v with an upper half that is not clean. */
static uint64_t mix(int v)
{
  return dirty + (uint32_t)v;
}

/* SDL calls whose int arguments arrive here as 64-bit values and go on in the same registers: AAPCS64 lets the caller
 * leave an int's upper half as it is, and GCC does. noipa keeps GCC from narrowing the parameters. */
#define KEPT static __attribute__((noipa)) void
KEPT point_dirty(SDL_Renderer *ren, uint64_t x, uint64_t y)
{
  SDL_RenderDrawPoint(ren, (int)x, (int)y);
}
KEPT line_dirty(SDL_Renderer *ren, uint64_t x1, uint64_t y1, uint64_t x2, uint64_t y2)
{
  SDL_RenderDrawLine(ren, (int)x1, (int)y1, (int)x2, (int)y2);
}
KEPT logical_dirty(SDL_Renderer *ren, uint64_t w, uint64_t h)
{
  SDL_RenderSetLogicalSize(ren, (int)w, (int)h);
}
KEPT copy_dirty(SDL_Renderer *ren, SDL_Texture *t, const SDL_Rect *s, const SDL_Rect *d, double angle,
                const SDL_Point *center, uint64_t flip)
{
  SDL_RenderCopyEx(ren, t, s, d, angle, center, (SDL_RendererFlip)flip);
}

/* The target texture: a background over all of it, then a panel under a clip rect at scale 2. The next frame's
 * background must cover everything again, because a target always starts with no clip and scale 1. */
static void draw_target(SDL_Renderer *ren, SDL_Texture *target, SDL_Texture *ts, int f)
{
  SDL_SetRenderTarget(ren, target);
  SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
  SDL_SetRenderDrawColor(ren, 20, 40 + f, 90, 200);
  SDL_RenderFillRect(ren, NULL);
  SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
  SDL_RenderDrawRect(ren, NULL);
  SDL_RenderSetScale(ren, 2.0f, 2.0f);
  const SDL_Rect clip = {4 + f % 16, 4, 20, 20};
  SDL_RenderSetClipRect(ren, &clip);
  SDL_SetRenderDrawColor(ren, 250, 180, 0, 255);
  SDL_RenderFillRect(ren, NULL);
  const SDL_Rect d = {8, 2, 28, 28};
  SDL_RenderCopyEx(ren, ts, NULL, &d, f * 7.5, NULL, SDL_FLIP_NONE);
  SDL_SetRenderTarget(ren, NULL);
}

/* Turned and flipped copies at scale 1. */
static void draw_turned(SDL_Renderer *ren, SDL_Texture *ts, int f)
{
  const SDL_Rect a = {40, 40, 96, 64};
  SDL_RenderCopyEx(ren, ts, NULL, &a, 0.0, NULL, SDL_FLIP_NONE);
  const SDL_Rect b = {180, 40, 96, 64};
  SDL_RenderCopyEx(ren, ts, NULL, &b, 90.0 * (f % 4), NULL, SDL_FLIP_HORIZONTAL);
  const SDL_Rect c = {320, 40, 96, 64};
  SDL_RenderCopyEx(ren, ts, NULL, &c, f * 3.0 + 0.25, NULL, SDL_FLIP_VERTICAL);
  const SDL_Rect s = {4, 8, 20, 12}, e = {520, 60, 80, 48};
  const SDL_Point corner = {0, 0};
  copy_dirty(ren, ts, &s, &e, -f * 1.7, &corner, mix(SDL_FLIP_HORIZONTAL | SDL_FLIP_VERTICAL));
  const SDL_Rect g = {-20, 200, 100, 70}; /* partly off the screen */
  SDL_RenderCopyEx(ren, ts, NULL, &g, 30.0 + f, NULL, SDL_FLIP_NONE);

  /* A colour mod whose red and blue pass 255 (257 is 1), under BLEND with an alpha mod. */
  SDL_SetTextureBlendMode(ts, SDL_BLENDMODE_BLEND);
  SDL_SetTextureColorMod(ts, 200 + f, 255 - f, 384 + f);
  SDL_SetTextureAlphaMod(ts, 180);
  const SDL_Rect m = {640, 40, 120, 120};
  const SDL_Point off = {100, 20};
  SDL_RenderCopyEx(ren, ts, NULL, &m, f * 2.0, &off, SDL_FLIP_NONE);
  SDL_SetTextureColorMod(ts, 255, 255, 255);
  SDL_SetTextureAlphaMod(ts, 255);
  SDL_SetTextureBlendMode(ts, SDL_BLENDMODE_NONE);

  /* An uneven scale: turned first, then stretched. */
  SDL_RenderSetScale(ren, 2.0f, 0.75f);
  const SDL_Rect u = {450, 60, 48, 64};
  SDL_RenderCopyEx(ren, ts, NULL, &u, f * 4.0, NULL, SDL_FLIP_NONE);
  SDL_RenderSetScale(ren, 1.0f, 1.0f);
}

static void draw_lines(SDL_Renderer *ren, int f)
{
  SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(ren, 255, 220, 40, 120);
  const SDL_Point open[4] = {{100, 400}, {200 + f, 340}, {260, 460}, {120, 480 - f}};
  SDL_RenderDrawLines(ren, open, 4);
  const SDL_Point closed[4] = {{320, 340}, {420, 360 + f}, {340, 470}, {320, 340}};
  SDL_RenderDrawLines(ren, closed, 4);
  SDL_SetRenderDrawColor(ren, 40, 255, 220, 100);
  const SDL_Rect r = {460, 340, 90 + f, 60};
  SDL_RenderDrawRect(ren, &r);
  const SDL_Rect rs[4] = {{470, 350, 20, 30}, {500, 350, 1, 30}, {510, 350, 30, 1}, {510, 360, 0, 9}};
  SDL_RenderDrawRects(ren, rs, 4);
  SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);

  /* A fan of lines from a moving start, one leaving the screen, and one of a single point. */
  for (int i = 0; i < 12; i++) {
    SDL_SetRenderDrawColor(ren, i * 20, 255 - i * 20, 200, 255);
    line_dirty(ren, mix(700 + f), mix(420), mix(640 + i * 20), mix(i % 2 ? 340 : 500));
  }
  line_dirty(ren, mix(1200), mix(300), mix(1400), mix(-50 + f));
  SDL_RenderDrawLine(ren, 900, 420, 900, 420);

  SDL_Point dots[32];
  for (int i = 0; i < 32; i++) {
    dots[i].x = 920 + (i * 37 + f) % 200;
    dots[i].y = 340 + (i * i * 5 + 2 * f) % 160;
  }
  SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
  SDL_RenderDrawPoints(ren, dots, 32);
  SDL_RenderSetScale(ren, 3.0f, 1.5f);
  for (int i = 0; i < 8; i++)
    point_dirty(ren, mix(380 + i * 2), mix(230 + (i + f) % 8));
  SDL_RenderSetScale(ren, 1.0f, 1.0f);
}

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  if (SDL_Init(SDL_INIT_VIDEO) != 0)
    return 1;
  SDL_Window *win = SDL_CreateWindow("sdlview", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, 0);
  if (!win)
    return 1;
  SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_TARGETTEXTURE);
  if (!ren)
    return 1;
  SDL_Texture *ts = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, TS, TS);
  SDL_Texture *target = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, GW, GH);
  if (!ts || !target)
    return 1;
  for (int y = 0; y < TS; y++)
    for (int x = 0; x < TS; x++) {
      const Uint32 check = ((x ^ y) & 8) ? 220 : 40;
      sprite[y * TS + x] = 0xffu << 24 | check << 16 | (Uint32)(y * 8) << 8 | (Uint32)(x * 8);
    }
  if (SDL_UpdateTexture(ts, NULL, sprite, TS * 4) != 0)
    return 1;
  SDL_SetTextureBlendMode(target, SDL_BLENDMODE_BLEND);

  Uint32 format = 0;
  int access = -1, w = -1, h = -1, only_h = -1;
  SDL_QueryTexture(target, &format, &access, NULL, NULL);
  SDL_QueryTexture(target, NULL, NULL, &w, &h);
  printf("target: format 0x%08x access %d size %dx%d\n", (unsigned)format, access, w, h);
  SDL_GetRendererOutputSize(ren, &w, &h);
  SDL_GetRendererOutputSize(ren, NULL, &only_h);
  printf("output: %dx%d, height %d\n", w, h, only_h);

  for (int f = 0; f < SDLVIEW_TEST_FRAMES; f++) {
    draw_target(ren, target, ts, f);

    SDL_SetRenderDrawColor(ren, 16, 16, 32 + f, 255);
    SDL_RenderClear(ren);
    draw_turned(ren, ts, f);
    draw_lines(ren, f);

    /* A viewport with a clip rect that slides through it; the clear above it is not repeated. */
    const SDL_Rect port = {40, 520, 300, 160}, clip = {f * 2, 20, 120, 100}, big = {-10, -10, 400, 60};
    SDL_RenderSetViewport(ren, &port);
    SDL_SetRenderDrawColor(ren, 90, 90, 90, 255);
    SDL_RenderDrawRect(ren, NULL);
    SDL_RenderSetClipRect(ren, &clip);
    SDL_SetRenderDrawColor(ren, 0, 120, 60, 255);
    SDL_RenderFillRect(ren, NULL);
    SDL_SetRenderDrawColor(ren, 200, 40, 40, 255);
    SDL_RenderFillRect(ren, &big);
    const SDL_Rect turned = {100, 40, 100, 80};
    SDL_RenderCopyEx(ren, ts, NULL, &turned, -45.0 - f, NULL, SDL_FLIP_NONE);
    SDL_RenderSetClipRect(ren, NULL);
    SDL_RenderSetViewport(ren, NULL);

    /* The target texture, scaled and blended, straight and turned. */
    const SDL_Rect t1 = {380, 530, 192, 128}, t2 = {620, 530, 192, 128};
    SDL_RenderCopy(ren, target, NULL, &t1);
    SDL_RenderCopyEx(ren, target, NULL, &t2, f * 0.5, NULL, SDL_FLIP_NONE);

    /* A 4:3 logical size over the 16:9 screen: tinted, so the two untouched bars at the sides show. */
    logical_dirty(ren, mix(640), mix(480));
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 80, 0, 120, 50);
    SDL_RenderFillRect(ren, NULL);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
    SDL_RenderDrawRect(ren, NULL);
    const SDL_Rect l1 = {500, 200 + f, 33, 33};
    SDL_RenderCopy(ren, ts, NULL, &l1);
    const SDL_Rect l2 = {560, 220, 33, 47};
    SDL_RenderCopyEx(ren, ts, NULL, &l2, 180.0 + f, NULL, SDL_FLIP_NONE);
    SDL_RenderSetLogicalSize(ren, 0, 0);

    SDL_RenderPresent(ren);
  }

  SDL_SetRenderTarget(ren, target);
  SDL_DestroyTexture(target); /* the current target: back to the screen */
  SDL_GetRendererOutputSize(ren, &w, NULL);
  printf("output width at the end: %d\n", w);
  SDL_DestroyTexture(ts);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
