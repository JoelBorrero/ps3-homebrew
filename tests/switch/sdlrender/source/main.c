/* SDL2 render test program (ticket 034), written for this project. It draws SDLRENDER_TEST_FRAMES frames with
 * SDL2's 2D renderer, animated only by the frame number (no clock), then shuts SDL down. The translator replaces
 * every SDL call with a wrapper in the runtime (translator/runtime/sdl.c); the lanes hash frames 1, 2, 30, 60 and
 * 120 (tests/switch-host/xlat_sdlrender, tests/switch-ps3-emulator/sdlrender_frames).
 *
 * What it covers: a streaming ABGR8888 texture (SDL_UpdateTexture of the whole texture, then a partial
 * SDL_LockTexture each frame, so the rest of the texture must keep the update's pixels) and a static ARGB8888 texture
 * (a whole update, then a partial one from a wider buffer, so the pitch matters), texture blend modes NONE and BLEND,
 * the texture alpha mod, draw colours and blend modes, SDL_RenderClear, SDL_RenderFillRect (NULL, partly off-screen),
 * SDL_RenderFillRects (with an empty rect), and SDL_RenderCopy (NULL and partial source rects, a source rect that
 * leaves the texture, scaled destinations, clipped at the screen's edges). Several colours are int expressions that
 * exceed 8 bits, passed to Uint8 parameters: the callee must use only the low 8 bits. */
#include <stdint.h>
#include <stdio.h>

#include <SDL.h>

#ifndef SDLRENDER_TEST_FRAMES
#define SDLRENDER_TEST_FRAMES 120
#endif

#define W 1280
#define H 720
#define TS 64 /* the streaming texture's size */
#define TA 32 /* the static texture's size */

static Uint32 stream_init[TS * TS]; /* ABGR8888: A << 24 | B << 16 | G << 8 | R */
static Uint32 static_init[TA * TA]; /* ARGB8888: A << 24 | R << 16 | G << 8 | B */
static Uint32 patch[8 * 16];        /* a wider buffer: 16 pixels a row, of which 8 are uploaded */

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  if (SDL_Init(SDL_INIT_VIDEO) != 0)
    return 1;
  SDL_Window *win = SDL_CreateWindow("sdlrender", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, 0);
  if (!win)
    return 1;
  SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!ren)
    return 1;
  SDL_Texture *ts = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, TS, TS);
  SDL_Texture *ta = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, TA, TA);
  if (!ts || !ta)
    return 1;

  for (int y = 0; y < TS; y++)
    for (int x = 0; x < TS; x++)
      stream_init[y * TS + x] = 0xffu << 24 | (Uint32)((x ^ y) * 4) << 16 | (Uint32)(y * 4) << 8 | (Uint32)(x * 4);
  for (int y = 0; y < TA; y++)
    for (int x = 0; x < TA; x++) {
      const Uint32 a = (Uint32)(x * 8 + 7), r = (Uint32)(255 - y * 8), g = (Uint32)((x + y) * 4), b = 0x40;
      static_init[y * TA + x] = a << 24 | r << 16 | g << 8 | b;
    }
  for (int i = 0; i < 8 * 16; i++)
    patch[i] = (i % 16) < 8 ? 0xff20e0f0u : 0x00000000u; /* only the first 8 of each row may be read */
  if (SDL_UpdateTexture(ts, NULL, stream_init, TS * 4) != 0 || SDL_UpdateTexture(ta, NULL, static_init, TA * 4) != 0)
    return 1;
  const SDL_Rect patch_rect = {20, 4, 8, 8};
  if (SDL_UpdateTexture(ta, &patch_rect, patch, 16 * 4) != 0)
    return 1;
  if (SDL_SetTextureBlendMode(ts, SDL_BLENDMODE_NONE) != 0 || SDL_SetTextureBlendMode(ta, SDL_BLENDMODE_BLEND) != 0)
    return 1;

  printf("sdl error: [%s]\n", SDL_GetError());

  for (int f = 0; f < SDLRENDER_TEST_FRAMES; f++) {
    /* The background: a clear in a colour whose blue reaches 357 (101 in 8 bits), under BLEND (ignored by clear). */
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, f, 2 * f, 3 * f, 0);
    SDL_RenderClear(ren);

    /* A partial lock of the streaming texture: a 16x16 square that moves with the frame. */
    const SDL_Rect lr = {8 + f % 32, 8 + (f / 4) % 32, 16, 16};
    void *pixels;
    int pitch;
    if (SDL_LockTexture(ts, &lr, &pixels, &pitch) != 0)
      return 1;
    for (int y = 0; y < lr.h; y++) {
      Uint32 *row = (Uint32 *)((Uint8 *)pixels + y * pitch);
      for (int x = 0; x < lr.w; x++)
        row[x] = 0xffu << 24 | (Uint32)((f * 7) & 0xff) << 16 | (Uint32)(x * 16) << 8 | (Uint32)(255 - y * 16);
    }
    SDL_UnlockTexture(ts);

    /* Copies of the streaming texture (NONE): whole and scaled, partial and clipped at the left, a source rect that
     * leaves the texture, clipped at the right and bottom. */
    const SDL_Rect d1 = {100, 100, 256, 256};
    SDL_RenderCopy(ren, ts, NULL, &d1);
    const SDL_Rect s2 = {16, 16, 32, 32}, d2 = {-50 + f * 3, 400, 96, 64};
    SDL_RenderCopy(ren, ts, &s2, &d2);
    const SDL_Rect s3 = {48, 40, 32, 32}, d3 = {1200, 650, 128, 100};
    SDL_RenderCopy(ren, ts, &s3, &d3);

    /* Fills under BLEND: one rect, a rect partly above and right of the screen, three rects (one empty, one off to
     * the left). The red is 255 + f in an int (low 8 bits: f - 1). */
    SDL_SetRenderDrawColor(ren, 255 + f, 0, f * 5, 128);
    const SDL_Rect fr = {600 + f, 50, 300, 200};
    SDL_RenderFillRect(ren, &fr);
    const SDL_Rect off = {1180, -20, 200, 100};
    SDL_RenderFillRect(ren, &off);
    const SDL_Rect rs[3] = {{-30, 600, 90, 40}, {500, 500, 0, 50}, {400 + 2 * f, 300, 40, 300}};
    SDL_SetRenderDrawColor(ren, 30, 200, 90, 200);
    SDL_RenderFillRects(ren, rs, 3);

    /* The static texture, blended with an alpha mod that wraps at 256 (f * 3 + 40: 296 is 40 in 8 bits). */
    SDL_SetTextureAlphaMod(ta, f * 3 + 40);
    const SDL_Rect d4 = {700, 300 + f, 160, 96};
    SDL_RenderCopy(ren, ta, NULL, &d4);
    const SDL_Rect s5 = {8, 8, 16, 8}, d5 = {900, 360, 64, 40};
    SDL_RenderCopy(ren, ta, &s5, &d5);

    /* A NONE fill over a strip, then a whole-target tint under BLEND (FillRect(NULL) uses the blend mode). */
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(ren, 250, 250, 0, 77);
    const SDL_Rect strip = {0, 700, W, 20};
    SDL_RenderFillRect(ren, &strip);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, 0, 0, 64, 32 + f);
    SDL_RenderFillRect(ren, NULL);

    SDL_RenderPresent(ren);
  }

  SDL_DestroyTexture(ta);
  SDL_DestroyTexture(ts);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
