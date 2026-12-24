/* SDL2 colour test program (ticket 042), written for this project. It only clears the screen and copies one small texture to
 * it, scaled: the kind of frame the PS3 lets the RSX scale (docs/translator.md, "The picture hook (042)"). For 3 seconds of
 * every 6 it also fills one small white square in the bottom left corner, and then the software renderer draws the whole
 * frame. So the two ways of drawing follow each other, and a colour or a pixel that they do not agree on shows as a jump.
 *
 * The texture, 47x50 texels, is a grey panel with five squares, each with its name beside it in white: RED, GREEN, BLUE, WHITE
 * and BLACK, all pure. It is drawn 10 times wider and 12 times higher, 470x600, and moves. The background goes slowly from
 * amber to raspberry and back; its red is always far above its blue. Everything depends on the frame number only (no clock),
 * and the program runs until it is asked to quit. The lanes hash some of its frames (tests/switch-host/xlat_sdlcolours,
 * tests/switch-ps3-emulator/sdlcolours_frames). */
#include <stdio.h>

#include <SDL.h>

#define TW 47 /* the texture; its rows, 188 bytes, are no multiple of the 64 that the RSX wants */
#define TH 50
#define ACROSS 10 /* the factors */
#define DOWN 12
#define TURN 180 /* the frames of each way of drawing */

static Uint32 pixels[TW * TH]; /* ABGR8888: A << 24 | B << 16 | G << 8 | R */

static Uint32 colour(unsigned r, unsigned g, unsigned b)
{
  return 0xff000000u | b << 16 | g << 8 | r;
}

/* The letters of the names, 5x7, a byte a row, bit 4 the leftmost. */
static const struct {
  char c;
  Uint8 rows[7];
} letters[] = {
    {'A', {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}}, {'B', {0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e}},
    {'C', {0x0e, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0e}}, {'D', {0x1e, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1e}},
    {'E', {0x1f, 0x10, 0x10, 0x1e, 0x10, 0x10, 0x1f}}, {'G', {0x0e, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0e}},
    {'H', {0x11, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11}}, {'I', {0x0e, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0e}},
    {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}}, {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f}},
    {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}}, {'R', {0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11}},
    {'T', {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}}, {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0e}},
    {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x1b, 0x11}},
};

static void draw_letter(char c, int x, int y)
{
  for (unsigned i = 0; i < sizeof letters / sizeof letters[0]; i++)
    if (letters[i].c == c)
      for (int row = 0; row < 7; row++)
        for (int col = 0; col < 5; col++)
          if (letters[i].rows[row] >> (4 - col) & 1)
            pixels[(y + row) * TW + x + col] = colour(255, 255, 255);
}

/* The panel: five rows of 10 texels, each a 12x8 square and its name. */
static void draw_panel(void)
{
  static const struct {
    const char *name;
    Uint8 r, g, b;
  } rows[5] = {{"RED", 255, 0, 0}, {"GREEN", 0, 255, 0}, {"BLUE", 0, 0, 255}, {"WHITE", 255, 255, 255}, {"BLACK", 0, 0, 0}};
  for (int i = 0; i < TW * TH; i++)
    pixels[i] = colour(96, 96, 96);
  for (int i = 0; i < 5; i++) {
    for (int y = 0; y < 8; y++)
      for (int x = 0; x < 12; x++)
        pixels[(i * 10 + 1 + y) * TW + 1 + x] = colour(rows[i].r, rows[i].g, rows[i].b);
    for (int k = 0; rows[i].name[k]; k++)
      draw_letter(rows[i].name[k], 16 + k * 6, i * 10 + 2);
  }
}

/* From 0 to n and back, a step a frame. */
static int swing(int f, int n)
{
  const int k = f % (2 * n);
  return k < n ? k : 2 * n - k;
}

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  if (SDL_Init(SDL_INIT_VIDEO) != 0) {
    printf("SDL_Init failed: %s\n", SDL_GetError());
    return 1;
  }
  SDL_Window *win = SDL_CreateWindow("sdlcolours", 0, 0, 1280, 720, 0);
  SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  SDL_Texture *panel = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STATIC, TW, TH);
  if (!win || !ren || !panel) {
    printf("SDL setup failed: %s\n", SDL_GetError());
    return 1;
  }
  draw_panel();
  SDL_UpdateTexture(panel, NULL, pixels, TW * 4);

  for (int f = 0;; f++) {
    SDL_Event e;
    int quit = 0;
    while (SDL_PollEvent(&e))
      quit |= e.type == SDL_QUIT;
    if (quit)
      break;
    const int hue = swing(f, 100);
    const SDL_Rect box = {64 + 3 * swing(f, 240), 8 + swing(f, 96), TW * ACROSS, TH * DOWN};
    SDL_SetRenderDrawColor(ren, 200, 140 - hue, hue * 4 / 5, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, panel, NULL, &box);
    if (f / TURN % 2) { /* the panel never comes here */
      const SDL_Rect mark = {16, 672, 32, 32};
      SDL_SetRenderDrawColor(ren, 255, 255, 255, 255);
      SDL_RenderFillRect(ren, &mark);
    }
    SDL_RenderPresent(ren);
  }

  SDL_DestroyTexture(panel);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
