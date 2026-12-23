/* SDL2 files test program (ticket 039), written for this project. It loads its own pictures, sounds, text and numbers from
 * romfs:/, prints what it got, and shows and plays them for 120 frames. ../assets.py makes the files. The translator
 * replaces every SDL call with a wrapper in the runtime (translator/runtime/sdl.c), whose files come from a folder on
 * the host's disk. The lanes hash the sound and frames 1, 2, 30, 60 and 120.
 *
 * It calls each of the 33 functions of docs/translator.md, "SDL2 files and images (039)": romfsMountSelf and romfsUnmount
 * through libnx's romfsInit and romfsExit, and SDL_LoadBMP_RW and SDL_LoadWAV_RW also through SDL's macros. It ends after
 * 120 frames, or at SDL_QUIT. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <SDL.h>
#include <switch/types.h>
#include <switch/runtime/devices/romfs_dev.h>

#define W 1280
#define H 720
#define FRAMES 120

/* The layout the runtime writes, and what it reads. */
#define AT(type, field, offset) _Static_assert(offsetof(type, field) == (offset), #type "." #field)
_Static_assert(sizeof(SDL_RWops) == 72, "SDL_RWops");
AT(SDL_RWops, type, 40);
_Static_assert(sizeof(SDL_Palette) == 24, "SDL_Palette");
AT(SDL_Palette, ncolors, 0);
AT(SDL_Palette, colors, 8);
AT(SDL_Palette, version, 16);
AT(SDL_Palette, refcount, 20);
_Static_assert(sizeof(SDL_Color) == 4, "SDL_Color");
AT(SDL_PixelFormat, palette, 8);
_Static_assert(sizeof(SDL_AudioSpec) == 32, "SDL_AudioSpec");
AT(SDL_AudioSpec, freq, 0);
AT(SDL_AudioSpec, format, 4);
AT(SDL_AudioSpec, channels, 6);
AT(SDL_AudioSpec, silence, 7);
AT(SDL_AudioSpec, samples, 8);
AT(SDL_AudioSpec, size, 12);

/* The next state of an FNV-1a 64 hash. */
static uint64_t hash(uint64_t h, const Uint8 *p, size_t n)
{
  while (n--)
    h = (h ^ *p++) * UINT64_C(1099511628211);
  return h;
}
#define HASH_START UINT64_C(14695981039346656037)

static const char *made(const void *p)
{
  return p ? "made" : "NULL";
}

/* ---- Pictures */

static SDL_Surface *stamp, *tiles, *ball, *hills, *glow, *hills_copy, *canvas;

static void print_picture(const char *name, const SDL_Surface *s)
{
  if (!s) {
    printf("%s: NULL\n", name);
    return;
  }
  uint64_t h = HASH_START;
  for (int y = 0; y < s->h; y++)
    h = hash(h, (const Uint8 *)s->pixels + y * s->pitch, (size_t)s->w * s->format->BytesPerPixel);
  printf("%s: %dx%d, pitch %d, format 0x%08x, %d bits, %d colours, hash %016llx\n", name, s->w, s->h, s->pitch,
         (unsigned)s->format->format, s->format->BitsPerPixel, s->format->palette ? s->format->palette->ncolors : 0,
         (unsigned long long)h);
}

static int load_pictures(void)
{
  Uint8 r, g, b, a;
  stamp = SDL_LoadBMP("romfs:/img/stamp1.bmp");
  tiles = SDL_LoadBMP("romfs:/img/tiles4.bmp");
  ball = SDL_LoadBMP("romfs:/snd/../img/Ball8.bmp");
  hills = SDL_LoadBMP("romfs:img/hills24.bmp");
  glow = SDL_LoadBMP_RW(SDL_RWFromFile("romfs:/img/glow32.bmp", "r"), 1);
  print_picture("stamp", stamp);
  print_picture("tiles", tiles);
  print_picture("ball", ball);
  print_picture("hills", hills);
  print_picture("glow", glow);
  if (!stamp || !tiles || !ball || !hills || !glow)
    return 0;
  hills_copy = SDL_ConvertSurface(hills, glow->format, 0);
  SDL_SetSurfaceAlphaMod(hills_copy, 180);
  print_picture("hills as the glow's format", hills_copy);

  const Uint32 pink = SDL_MapRGB(ball->format, 250, 5, 250);
  SDL_GetRGB(pink, ball->format, &r, &g, &b);
  printf("the ball's key: %u, which is %d %d %d; ", (unsigned)pink, r, g, b);
  printf("a key of 40 gives %d\n", SDL_SetColorKey(ball, SDL_TRUE, 40));
  SDL_SetColorKey(ball, SDL_TRUE, pink);
  SDL_Surface *round = SDL_ConvertSurfaceFormat(ball, SDL_PIXELFORMAT_ARGB8888, 0);
  print_picture("the ball with its key as alpha", round);
  SDL_GetRGBA(*(const Uint32 *)((const Uint8 *)round->pixels + 31 * round->pitch + 31 * 4), round->format, &r, &g, &b, &a);
  printf("its middle: %d %d %d %d\n", r, g, b, a);
  SDL_FreeSurface(round);

  /* A picture of the program's own: the hills with balls blitted on. */
  canvas = SDL_CreateRGBSurfaceWithFormat(0, 201, 111, 32, SDL_PIXELFORMAT_XRGB8888);
  SDL_BlitSurface(hills, NULL, canvas, NULL);
  for (int i = 0; i < 4; i++) {
    SDL_Rect to = {-20 + i * 58, 10 + i * 17, 0, 0};
    SDL_BlitSurface(ball, NULL, canvas, &to);
  }
  print_picture("canvas", canvas);
  return 1;
}

/* ---- Sounds */

static SDL_AudioSpec tune_spec;
static Uint8 *tune;
static Uint32 tune_length;

static void print_sound(const char *name, const SDL_AudioSpec *ok, const SDL_AudioSpec *s, const Uint8 *buf, Uint32 len)
{
  if (!ok) {
    printf("%s: NULL, %s, %u bytes\n", name, made(buf), (unsigned)len);
    return;
  }
  printf("%s: %d Hz, format 0x%x, %d channels, silence %d, %d samples, size %u, %u bytes, hash %016llx\n", name, s->freq,
         (unsigned)s->format, s->channels, s->silence, s->samples, (unsigned)s->size, (unsigned)len,
         (unsigned long long)hash(HASH_START, buf, len));
}

static void load_sounds(void)
{
  SDL_AudioSpec s;
  Uint8 *buf;
  Uint32 len;
  print_sound("tune", SDL_LoadWAV("romfs:/snd/tune16.wav", &tune_spec, &tune, &tune_length), &tune_spec, tune, tune_length);
  print_sound("blip", SDL_LoadWAV("romfs:/snd/blip24.wav", &s, &buf, &len), &s, buf, len);
  SDL_FreeWAV(buf);
  SDL_RWops *rw = SDL_RWFromFile("romfs:/snd/click8.wav", "rb");
  print_sound("click", SDL_LoadWAV_RW(rw, 0, &s, &buf, &len), &s, buf, len);
  printf("the stream is left at %lld of %lld\n", (long long)SDL_RWtell(rw), (long long)SDL_RWsize(rw));
  SDL_RWclose(rw);
  SDL_FreeWAV(buf);
}

/* ---- Text, numbers and memory */

static void read_files(void)
{
  size_t n = 0;
  char *text = SDL_LoadFile("romfs:/text/hello.txt", &n);
  if (text) {
    printf("%u bytes:\n%s", (unsigned)n, text);
    SDL_free(text);
  }
  SDL_RWops *rw = SDL_RWFromFile("romfs:/text/hello.txt", "rt");
  printf("from byte %d on: ", (int)SDL_RWseek(rw, -30, RW_SEEK_END));
  text = SDL_LoadFile_RW(rw, NULL, 1);
  printf("%s", text);
  SDL_free(text);

  rw = SDL_RWFromFile("romfs:/data/numbers.bin", "rb");
  printf("numbers: type %u, %x", (unsigned)rw->type, SDL_ReadU8(rw));
  printf(" %x", SDL_ReadLE16(rw));
  printf(" %x", (unsigned)SDL_ReadLE32(rw));
  printf(" %llx", (unsigned long long)SDL_ReadLE64(rw));
  printf(" %x", SDL_ReadBE16(rw));
  printf(" %x", (unsigned)SDL_ReadBE32(rw));
  printf(" %llx", (unsigned long long)SDL_ReadBE64(rw)); /* 3 bytes are left */
  printf(" %llx\n", (unsigned long long)SDL_ReadBE64(rw));
  printf("a write gives %u", (unsigned)SDL_RWwrite(rw, "x", 1, 1));
  printf("; closed %d\n", SDL_RWclose(rw));

  Uint8 *mem = SDL_calloc(4, 4);
  rw = SDL_RWFromMem(mem, 16);
  printf("memory: wrote %u", (unsigned)SDL_RWwrite(rw, "0123456789", 5, 2));
  printf(" and %u items", (unsigned)SDL_RWwrite(rw, "abcdefghij", 5, 2));
  char back[8] = "-------";
  SDL_RWseek(rw, 8, RW_SEEK_SET);
  printf(", read %u", (unsigned)SDL_RWread(rw, back, 1, 5));
  printf(": %s, at %d\n", back, (int)SDL_RWtell(rw));
  SDL_RWclose(rw);
  mem = SDL_realloc(mem, 64);
  rw = SDL_RWFromConstMem(mem, 64);
  printf("const memory: type %u, %d bytes, a write gives %u\n", (unsigned)rw->type, (int)SDL_RWsize(rw),
         (unsigned)SDL_RWwrite(rw, "x", 1, 1));
  SDL_RWclose(rw);
  SDL_free(mem);
  void *none = SDL_malloc(0);
  printf("SDL_malloc(0): %s\n", made(none));
  SDL_free(none);
  printf("SDL_GetBasePath: %s, SDL_GetPrefPath: %s\n", made(SDL_GetBasePath()), made(SDL_GetPrefPath("ps3", "sdlfiles")));
}

/* ---- Missing and damaged files */

static void try_paths(void)
{
  static const char *const paths[][2] = {{"romfs:/img/hills24.bmp", "rb"},  {"romfs:/img/none.bmp", "rb"},
                                         {"romfs:/none/hills24.bmp", "rb"}, {"romfs:/img", "rb"},
                                         {"romfs:/img/hills24.bmp/a", "rb"}, {"romfs:/img/ball8.bmp", "rb"},
                                         {"romfs:/IMG/Ball8.bmp", "rb"},    {"romfs:/img//hills24.bmp", "rb"},
                                         {"romfs:/img/hills24.bmp", "r+b"}, {"romfs:/img/hills24.bmp", "rw"},
                                         {"romfs:/new.txt", "wb"},          {"img/hills24.bmp", "rb"},
                                         {"sdmc:/img/hills24.bmp", "rb"}};
  for (size_t i = 0; i < sizeof paths / sizeof paths[0]; i++) {
    SDL_RWops *rw = SDL_RWFromFile(paths[i][0], paths[i][1]);
    printf("%s, %s: %s\n", paths[i][0], paths[i][1], made(rw));
    if (rw)
      SDL_RWclose(rw);
  }
}

static void try_damaged(void)
{
  SDL_AudioSpec s;
  Uint8 *buf;
  Uint32 len;
  print_picture("bad/cut.bmp", SDL_LoadBMP("romfs:/bad/cut.bmp"));
  print_picture("bad/text.bmp", SDL_LoadBMP("romfs:/bad/text.bmp"));
  print_picture("bad/empty.bmp", SDL_LoadBMP("romfs:/bad/empty.bmp"));
  print_picture("a sound as a picture", SDL_LoadBMP("romfs:/snd/tune16.wav"));
  print_picture("no file", SDL_LoadBMP("romfs:/bad/none.bmp"));
  print_sound("bad/header.wav", SDL_LoadWAV("romfs:/bad/header.wav", &s, &buf, &len), &s, buf, len);
  buf = NULL;
  len = 0;
  print_sound("a picture as a sound", SDL_LoadWAV("romfs:/img/stamp1.bmp", &s, &buf, &len), &s, buf, len);
  printf("SDL_LoadFile of no file: %s, sdl error: [%s]\n", made(SDL_LoadFile("romfs:/none", NULL)), SDL_GetError());
}

/* ---- The frames */

static SDL_Texture *texture_of(SDL_Renderer *ren, SDL_Surface *s)
{
  return SDL_CreateTextureFromSurface(ren, s);
}

/* Copies a texture of w x h, scaled, with its corner at x, y. */
static void copy(SDL_Renderer *ren, SDL_Texture *t, int x, int y, int w, int h)
{
  const SDL_Rect to = {x, y, w, h};
  SDL_RenderCopy(ren, t, NULL, &to);
}

static void draw(SDL_Renderer *ren, SDL_Texture *const *t, int f)
{
  /* The tiles' colours move on: written straight into the palette, as programs do. */
  const SDL_Color c = {(Uint8)(f * 40), (Uint8)(255 - f), (Uint8)(80 + f * 25), 255};
  tiles->format->palette->colors[f % 16] = c;
  SDL_Texture *now = texture_of(ren, tiles);
  SDL_SetRenderDrawColor(ren, 18, 22, 34, 255);
  SDL_RenderClear(ren);
  copy(ren, t[0], 40, 40, 603, 333);            /* the canvas */
  copy(ren, t[1], 680, 40, 201 * 2, 111 * 2);   /* the hills, converted, with an alpha mod */
  copy(ren, t[2], 40, 420, 270, 180);           /* the stamp */
  copy(ren, now, 340, 420, 244, 192);           /* the tiles */
  copy(ren, t[3], 700 + f * 3, 300 + f, 126, 126); /* the ball, with its key */
  copy(ren, t[4], 1100 - f * 4, 420, 192, 192); /* the glow */
  SDL_RenderPresent(ren);
  SDL_DestroyTexture(now);
}

static int quit_asked(void)
{
  SDL_Event e;
  int quit = 0;
  while (SDL_PollEvent(&e))
    quit |= e.type == SDL_QUIT;
  return quit;
}

static void show(SDL_Renderer *ren)
{
  SDL_Surface *const from[5] = {canvas, hills_copy, stamp, ball, glow};
  SDL_Texture *t[5];
  for (int i = 0; i < 5; i++)
    t[i] = texture_of(ren, from[i]);
  const SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL, 0, &tune_spec, NULL, 0);
  if (dev) {
    if (SDL_QueueAudio(dev, tune, tune_length) != 0)
      printf("SDL_QueueAudio failed\n");
    SDL_PauseAudioDevice(dev, 0);
  }
  for (int f = 0; f < FRAMES && !quit_asked(); f++)
    draw(ren, t, f);
  if (dev)
    SDL_CloseAudioDevice(dev);
  for (int i = 0; i < 5; i++)
    SDL_DestroyTexture(t[i]);
}

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  printf("before romfsInit: %s\n", made(SDL_RWFromFile("romfs:/text/hello.txt", "rb")));
  printf("romfsInit: 0x%x\n", (unsigned)romfsInit());
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS) != 0)
    return 1;
  SDL_Window *win = SDL_CreateWindow("sdlfiles", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, 0);
  SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
  if (!ren)
    return 1;
  read_files();
  try_paths();
  try_damaged();
  load_sounds();
  if (!load_pictures())
    return 1;
  printf("romfsExit: 0x%x", (unsigned)romfsExit());
  printf(", again: 0x%x\n", (unsigned)romfsExit());
  show(ren);
  SDL_FreeWAV(tune);
  SDL_FreeSurface(stamp);
  SDL_FreeSurface(tiles);
  SDL_FreeSurface(ball);
  SDL_FreeSurface(hills);
  SDL_FreeSurface(glow);
  SDL_FreeSurface(hills_copy);
  SDL_FreeSurface(canvas);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
