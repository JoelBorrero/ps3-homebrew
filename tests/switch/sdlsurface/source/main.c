/* SDL2 surface test program (ticket 036), written for this project. It prints the fields of two SDL_Surfaces and their
 * formats, as SDL's own headers read them, then draws SDLSURFACE_TEST_FRAMES frames, animated only by the frame number
 * (no clock), and shuts SDL down. The translator replaces every SDL call with a wrapper in the runtime
 * (translator/runtime/sdl.c); the lanes hash frames 1, 2, 30, 60 and 120 (tests/switch-host/xlat_sdlsurface,
 * tests/switch-ps3-emulator/sdlsurface_frames).
 *
 * What it covers: surfaces of the four 32-bit formats, made from a format and from masks; pixels written directly, with
 * the pitch and SDL_MapRGBA; fills; blits with a colour key, mods, blending, clipping on each side and onto the same
 * surface; locks; and textures made from surfaces every frame and destroyed, with and without a colour key. Some ints
 * and Uint8s reach SDL in registers whose upper bits are not clean (the *_dirty functions). */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <SDL.h>

#ifndef SDLSURFACE_TEST_FRAMES
#define SDLSURFACE_TEST_FRAMES 120
#endif

#define W 1280
#define H 720
#define CW 320 /* the canvas's size */
#define CH 180
#define PS 48  /* the picture's size */
#define BS 24  /* the balls' size */

/* The layout the runtime writes (docs/translator.md, "SDL2 surfaces (036)"). */
#define AT(type, field, offset) _Static_assert(offsetof(type, field) == (offset), #type "." #field)
AT(SDL_Surface, flags, 0);
AT(SDL_Surface, format, 8);
AT(SDL_Surface, w, 16);
AT(SDL_Surface, h, 20);
AT(SDL_Surface, pitch, 24);
AT(SDL_Surface, pixels, 32);
AT(SDL_Surface, userdata, 40);
AT(SDL_Surface, locked, 48);
AT(SDL_Surface, list_blitmap, 56);
AT(SDL_Surface, clip_rect, 64);
AT(SDL_Surface, map, 80);
AT(SDL_Surface, refcount, 88);
_Static_assert(sizeof(SDL_Surface) == 96, "SDL_Surface");
AT(SDL_PixelFormat, format, 0);
AT(SDL_PixelFormat, palette, 8);
AT(SDL_PixelFormat, BitsPerPixel, 16);
AT(SDL_PixelFormat, BytesPerPixel, 17);
AT(SDL_PixelFormat, Rmask, 20);
AT(SDL_PixelFormat, Gmask, 24);
AT(SDL_PixelFormat, Bmask, 28);
AT(SDL_PixelFormat, Amask, 32);
AT(SDL_PixelFormat, Rloss, 36);
AT(SDL_PixelFormat, Gloss, 37);
AT(SDL_PixelFormat, Bloss, 38);
AT(SDL_PixelFormat, Aloss, 39);
AT(SDL_PixelFormat, Rshift, 40);
AT(SDL_PixelFormat, Gshift, 41);
AT(SDL_PixelFormat, Bshift, 42);
AT(SDL_PixelFormat, Ashift, 43);
AT(SDL_PixelFormat, refcount, 44);
AT(SDL_PixelFormat, next, 48);
_Static_assert(sizeof(SDL_PixelFormat) == 56, "SDL_PixelFormat");

/* Its low 32 bits are 0; the compiler cannot know. */
static volatile uint64_t dirty = UINT64_C(0x5a5a5a5a00000000);

/* The 32-bit value v with an upper half that is not clean. */
static uint64_t mix(uint32_t v)
{
  return dirty + v;
}

/* SDL calls whose int and Uint8 arguments arrive here as 64-bit values and go on in the same registers: AAPCS64 lets
 * the caller leave the upper bits as they are, and GCC does. noipa keeps GCC from narrowing the parameters. */
#define KEPT(type) static __attribute__((noipa)) type
KEPT(SDL_Surface *) create_dirty(uint64_t flags, uint64_t w, uint64_t h, uint64_t depth, uint64_t format)
{
  return SDL_CreateRGBSurfaceWithFormat((Uint32)flags, (int)w, (int)h, (int)depth, (Uint32)format);
}
KEPT(void) fill_dirty(SDL_Surface *s, const SDL_Rect *r, uint64_t color)
{
  SDL_FillRect(s, r, (Uint32)color);
}
KEPT(void) key_dirty(SDL_Surface *s, uint64_t flag, uint64_t key)
{
  SDL_SetColorKey(s, (int)flag, (Uint32)key);
}
KEPT(void) color_mod_dirty(SDL_Surface *s, uint64_t r, uint64_t g, uint64_t b)
{
  SDL_SetSurfaceColorMod(s, (Uint8)r, (Uint8)g, (Uint8)b);
}

static void print_surface(const char *name, const SDL_Surface *s)
{
  const SDL_PixelFormat *f = s->format;
  printf("%s: flags %u size %dx%d pitch %d pixels %s userdata %s locked %d clip %d,%d %dx%d refcount %d mustlock %d\n",
         name, (unsigned)s->flags, s->w, s->h, s->pitch, s->pixels ? "set" : "null", s->userdata ? "set" : "null",
         s->locked, s->clip_rect.x, s->clip_rect.y, s->clip_rect.w, s->clip_rect.h, s->refcount,
         SDL_MUSTLOCK(s) ? 1 : 0);
  printf("%s format: 0x%08x palette %s bits %d bytes %d masks %08x %08x %08x %08x\n", name, (unsigned)f->format,
         f->palette ? "set" : "null", f->BitsPerPixel, f->BytesPerPixel, (unsigned)f->Rmask, (unsigned)f->Gmask,
         (unsigned)f->Bmask, (unsigned)f->Amask);
  printf("%s format: losses %d %d %d %d shifts %d %d %d %d refcount %d\n", name, f->Rloss, f->Gloss, f->Bloss,
         f->Aloss, f->Rshift, f->Gshift, f->Bshift, f->Ashift, f->refcount);
}

/* A gradient with see-through corners, written through the pixels, the pitch and SDL_MapRGBA. */
static void draw_picture(SDL_Surface *s)
{
  SDL_LockSurface(s);
  for (int y = 0; y < s->h; y++) {
    Uint32 *row = (Uint32 *)((Uint8 *)s->pixels + y * s->pitch);
    for (int x = 0; x < s->w; x++) {
      const int dx = 2 * x - s->w + 1, dy = 2 * y - s->h + 1, d = dx * dx + dy * dy;
      const int a = d > PS * PS ? 0 : 255 - d * 160 / (PS * PS);
      row[x] = SDL_MapRGBA(s->format, x * 5, y * 5, 255 - x * 5, a);
    }
  }
  SDL_UnlockSurface(s);
}

/* A ball on a background of the key's colour. The key pixels are written through the pointer with every other one's
 * top byte 0xff: with an alpha format they all match, with an X format a blit skips only the key's own value. */
static void draw_ball(SDL_Surface *s, int r, int g, int b)
{
  const Uint32 key = SDL_MapRGB(s->format, 255, 0, 255);
  for (int y = 0; y < s->h; y++) {
    Uint32 *row = (Uint32 *)((Uint8 *)s->pixels + y * s->pitch);
    for (int x = 0; x < s->w; x++) {
      const int dx = 2 * x - s->w + 1, dy = 2 * y - s->h + 1;
      if (dx * dx + dy * dy < BS * BS)
        row[x] = SDL_MapRGB(s->format, r - x * 3, g - y * 3, b);
      else
        row[x] = (x + y) & 8 ? key | 0xff000000u : key;
    }
  }
  key_dirty(s, mix(SDL_TRUE), mix(key));
}

/* Scrolls the ticker one pixel left, onto itself, and writes its new last column. */
static void draw_ticker(SDL_Surface *s, int f)
{
  const SDL_Rect from = {1, 0, s->w - 1, s->h};
  SDL_Rect to = {0, 0, 0, 0};
  SDL_BlitSurface(s, &from, s, &to);
  const SDL_Rect column = {s->w - 1, 0, 1, s->h};
  SDL_FillRect(s, &column, SDL_MapRGB(s->format, 30, 30, 60));
  const SDL_Rect mark = {s->w - 1, (f * f) % (s->h - 4), 9, 4}; /* partly off the right */
  SDL_FillRect(s, &mark, SDL_MapRGB(s->format, 255, 200, f * 2));
}

static void draw_canvas(SDL_Surface *canvas, SDL_Surface *picture, SDL_Surface *const ball[2], SDL_Surface *ticker,
                        int f)
{
  fill_dirty(canvas, NULL, mix(SDL_MapRGB(canvas->format, 20, 60 + f, 100)));
  for (int i = 0; i < 8; i++) {
    const SDL_Rect r = {i * 48 - f % 48, 120, 24, 200}; /* off the bottom, the first off the left */
    SDL_FillRect(canvas, &r, SDL_MapRGB(canvas->format, 40 + i * 20, 90, 40));
  }

  /* The picture: blended, tinted, more and more see-through, and off each side of the canvas in turn. */
  SDL_Rect at = {f * 3 - PS, 10, 0, 0};
  SDL_BlitSurface(picture, NULL, canvas, &at);
  color_mod_dirty(picture, mix(255), mix(300 + f), mix(80));
  SDL_SetSurfaceAlphaMod(picture, 255 - f);
  SDL_Rect low = {250, 190 - f * 2, 0, 0};
  SDL_BlitSurface(picture, NULL, canvas, &low);
  const SDL_Rect part = {-6, 12, 30, 60}; /* off the picture's left and bottom */
  SDL_Rect both = {CW - 20, 100, 0, 0};
  SDL_BlitSurface(picture, &part, canvas, &both);
  SDL_SetSurfaceColorMod(picture, 255, 255, 255);
  SDL_SetSurfaceAlphaMod(picture, 255);
  SDL_SetSurfaceBlendMode(picture, SDL_BLENDMODE_NONE);
  SDL_Rect square = {130, 60, 0, 0};
  SDL_BlitSurface(picture, NULL, canvas, &square);
  SDL_SetSurfaceBlendMode(picture, SDL_BLENDMODE_BLEND);

  for (int i = 0; i < 6; i++) {
    SDL_Rect b = {(i * 61 + f * (i + 1)) % (CW + BS) - BS, 20 + (i * 37 + f) % CH, 0, 0};
    SDL_BlitSurface(ball[i % 2], NULL, canvas, &b);
  }
  SDL_Rect strip = {10, CH - 30, 0, 0};
  SDL_BlitSurface(ticker, NULL, canvas, &strip);
}

/* A texture made from a surface for this copy only. */
static void show(SDL_Renderer *ren, SDL_Surface *s, int x, int y, int scale)
{
  SDL_Texture *t = SDL_CreateTextureFromSurface(ren, s);
  const SDL_Rect d = {x, y, s->w * scale, s->h * scale};
  SDL_RenderCopy(ren, t, NULL, &d);
  SDL_DestroyTexture(t);
}

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  if (SDL_Init(SDL_INIT_VIDEO) != 0)
    return 1;
  SDL_Window *win = SDL_CreateWindow("sdlsurface", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, 0);
  if (!win)
    return 1;
  SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
  if (!ren)
    return 1;

  SDL_Surface *picture = create_dirty(mix(0), mix(PS), mix(PS), mix(32), mix(SDL_PIXELFORMAT_ARGB8888));
  SDL_Surface *canvas = SDL_CreateRGBSurface(0, CW, CH, 32, 0, 0, 0, 0); /* XRGB8888 */
  SDL_Surface *ball[2] = {SDL_CreateRGBSurface(0, BS, BS, 32, 0xff, 0xff00, 0xff0000, 0xff000000), /* ABGR8888 */
                          SDL_CreateRGBSurfaceWithFormat(0, BS, BS, 32, SDL_PIXELFORMAT_XBGR8888)};
  SDL_Surface *ticker = SDL_CreateRGBSurfaceWithFormat(0, 200, 20, 32, SDL_PIXELFORMAT_XBGR8888);
  if (!picture || !canvas || !ball[0] || !ball[1] || !ticker)
    return 1;
  print_surface("alpha", picture);
  print_surface("x", canvas);
  draw_picture(picture);
  draw_ball(ball[0], 250, 180, 40);
  draw_ball(ball[1], 80, 250, 220);

  SDL_Rect written = {CW - 10, -5, 1, 1};
  SDL_BlitSurface(picture, NULL, canvas, &written);
  printf("a clipped blit's rect: %d,%d %dx%d\n", written.x, written.y, written.w, written.h);
  SDL_LockSurface(canvas);
  SDL_LockSurface(canvas);
  SDL_UnlockSurface(canvas);
  printf("locked %d after two locks and an unlock\n", canvas->locked);
  SDL_UnlockSurface(canvas);

  for (int f = 0; f < SDLSURFACE_TEST_FRAMES; f++) {
    draw_ticker(ticker, f);
    draw_canvas(canvas, picture, ball, ticker, f);

    SDL_SetRenderDrawColor(ren, 10, 10, 30, 255);
    SDL_RenderClear(ren);
    show(ren, canvas, 20, 20, 3);
    show(ren, picture, 1010, 20 + f, 4);
    show(ren, ball[0], 1010, 300, 4);
    show(ren, ball[1], 1130, 300 + f, 4); /* keyed, so its texture has alpha */

    /* A label made for this frame only, as text images are. */
    SDL_Surface *label = SDL_CreateRGBSurfaceWithFormat(0, 60 + f, 16, 32, SDL_PIXELFORMAT_ABGR8888);
    SDL_FillRect(label, NULL, SDL_MapRGBA(label->format, 255, 255, 255, 60));
    for (int i = 0; i < 7; i++) {
      const SDL_Rect r = {4 + i * 8, 3, 5, 10};
      if (f >> i & 1)
        SDL_FillRect(label, &r, SDL_MapRGBA(label->format, 255, 80, 80, 230));
    }
    show(ren, label, 30, 600, 4);
    SDL_FreeSurface(label);
    SDL_RenderPresent(ren);
  }

  SDL_FreeSurface(ticker);
  SDL_FreeSurface(ball[0]);
  SDL_FreeSurface(ball[1]);
  SDL_FreeSurface(canvas);
  SDL_FreeSurface(NULL);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  printf("a surface after SDL_Quit: %dx%d refcount %d\n", picture->w, picture->h, picture->refcount);
  SDL_FreeSurface(picture);
  return 0;
}
