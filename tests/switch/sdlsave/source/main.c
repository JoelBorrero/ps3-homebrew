/* SDL2 save test program (ticket 041), written for this project. It saves files with the C library's fopen family and with
 * SDL's streams, and reads them back, now and when it is run again. The first run finds no files: it checks the rules of
 * docs/translator.md, "Files (041)", with newlib's own headers (feof, ferror and clearerr are inline: they read the
 * FILE's flags), and prints "saved <name>: <n> bytes, hash <FNV-1a 64>" for each file from the bytes it meant to write.
 * Two files are left open, so that the program's end saves them. A run that finds the files only prints "found ..." with
 * what it reads. Both then draw SDLSAVE_TEST_FRAMES frames from the saved picture. The lanes hash frames 1, 2, 30, 60 and
 * 120 of a first run (tests/switch-host/xlat_sdlsave, tests/switch-ps3-emulator/sdlsave_frames), and compare a second run's
 * "found" lines with the first one's "saved" lines. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#ifndef SDLSAVE_TEST_FRAMES
#define SDLSAVE_TEST_FRAMES 120
#endif

#define W 1280
#define H 720
#define SIDE 32 /* the picture's size */

/* What the runtime writes for the inline functions (docs/translator.md, "Files (041)"). */
_Static_assert(sizeof(FILE) == 184, "FILE");
_Static_assert(offsetof(FILE, _flags) == 16, "FILE._flags");
_Static_assert(__SEOF == 0x20 && __SERR == 0x40, "the flags' bits");

/* The files, in the order they are printed in. The other names lead to the same ones. */
enum { SCORES, PICTURE, NOTES, LEFT, STREAM, FILES };
static const char *const names[FILES] = {"scores.txt", "/art/deep/picture.bin", "sdmc:/notes.txt", "left/open.txt",
                                         "sdmc:/left/stream.bin"};

static uint64_t hash(const Uint8 *p, size_t n)
{
  uint64_t h = UINT64_C(14695981039346656037);
  while (n--)
    h = (h ^ *p++) * UINT64_C(1099511628211);
  return h;
}

static void print_file(const char *what, int file, const void *bytes, size_t n)
{
  printf("%s %s: %u bytes, hash %016llx\n", what, names[file], (unsigned)n, (unsigned long long)hash(bytes, n));
}

/* The picture's bytes: every value, so also 0, 10, 13, 26 and 255. */
static Uint8 picture[SIDE * SIDE];

static void make_picture(void)
{
  for (int y = 0; y < SIDE; y++)
    for (int x = 0; x < SIDE; x++)
      picture[y * SIDE + x] = (Uint8)(x * 8 + y * 41 + (x ^ y) * 5);
}

/* Reads a whole file with fgetc or SDL. */
static size_t read_all(const char *name, int sdl, Uint8 *to, size_t room)
{
  size_t n = 0;
  if (sdl) {
    SDL_RWops *rw = SDL_RWFromFile(name, "rb");
    if (rw) {
      n = SDL_RWread(rw, to, 1, room);
      SDL_RWclose(rw);
    }
    return n;
  }
  FILE *f = fopen(name, "rb");
  int c;
  if (!f)
    return 0;
  while (n < room && (c = getc(f)) != EOF)
    to[n++] = (Uint8)c;
  fclose(f);
  return n;
}

/* ---- The first run */

static const char scores[] = "ANA 12450\nBEN 9000\nCOM -7\n";

static int write_scores(void)
{
  FILE *f = fopen(names[SCORES], "w");
  if (!f)
    return 0;
  printf("fprintf: %d", fprintf(f, "%s %d\n", "ANA", 12450));
  printf(", fputs: %d", fputs("BEN 9000\n", f));
  printf(", fputc: %d", fputc('C', f));
  printf(", fwrite: %u", (unsigned)fwrite("OM", 1, 2, f));
  printf(", fprintf: %d", fprintf(f, " %d\n", -7));
  printf(", at %ld", ftell(f));
  printf(", fclose: %d\n", fclose(f));
  return 1;
}

static void read_scores(void)
{
  char line[12];
  FILE *f = fopen("sdmc:/scores.txt", "r");
  if (!f)
    return;
  while (fgets(line, sizeof line, f)) {
    char *end = strchr(line, '\n');
    if (end)
      *end = 0;
    printf("line [%s] at %ld, feof %d\n", line, ftell(f), feof(f) != 0);
  }
  printf("the end: feof %d, ferror %d", feof(f) != 0, ferror(f) != 0);
  printf("; a write: %d", fputc('x', f));
  printf(", ferror %d", ferror(f) != 0);
  clearerr(f);
  printf("; clearerr: feof %d, ferror %d", feof(f) != 0, ferror(f) != 0);
  printf("; fseek: %d", fseek(f, -7, SEEK_END));
  printf(", long line: %s", fgets(line, 4, f) ? line : "NULL");
  rewind(f);
  printf("; rewind: %ld", ftell(f));
  char all[64];
  printf(", fread: %u of 9 bytes", (unsigned)fread(all, 9, 7, f));
  printf(", feof %d", feof(f) != 0);
  printf(", fclose: %d\n", fclose(f));
}

/* Written in rows, the second half first, and one byte put right at the end. */
static int write_picture(void)
{
  SDL_RWops *rw = SDL_RWFromFile(names[PICTURE], "wb");
  if (!rw)
    return 0;
  printf("stream: type %u, seek %d", (unsigned)rw->type, (int)SDL_RWseek(rw, SIDE * SIDE / 2, RW_SEEK_SET));
  printf(", write %u rows", (unsigned)SDL_RWwrite(rw, picture + SIDE * SIDE / 2, SIDE, SIDE / 2));
  printf(", size %d", (int)SDL_RWsize(rw));
  SDL_RWseek(rw, 0, RW_SEEK_SET);
  printf(", write %u rows", (unsigned)SDL_RWwrite(rw, picture, SIDE, SIDE / 2 - 1));
  printf(", %u bytes", (unsigned)SDL_RWwrite(rw, picture + SIDE * (SIDE / 2 - 1), 1, SIDE - 1));
  printf(", at %d", (int)SDL_RWtell(rw));
  printf(", close %d\n", SDL_RWclose(rw));
  FILE *f = fopen("art//deep/../deep/picture.bin", "r+b");
  if (!f)
    return 0;
  printf("the byte left out: seek %d", fseek(f, SIDE * SIDE / 2 - 1, SEEK_SET));
  printf(", %d", fgetc(f));
  printf(", back %d", fseek(f, -1, SEEK_CUR));
  printf(", fputc %d", fputc(picture[SIDE * SIDE / 2 - 1], f));
  printf(", fclose %d\n", fclose(f));
  return 1;
}

static const char notes[] = "one\ntwo\nthree\n";

static int write_notes(void)
{
  FILE *f = fopen("notes.txt", "wx");
  if (!f)
    return 0;
  fputs("one\n", f);
  fclose(f);
  f = fopen("notes.txt", "a");
  if (!f)
    return 0;
  printf("append: at %ld", ftell(f));
  rewind(f);
  fputs("two", f);
  putc('\n', f);
  printf(", then %ld", ftell(f));
  printf(", fflush: %d", fflush(f));
  fclose(f);
  f = fopen("notes.txt", "a+");
  if (!f)
    return 0;
  printf(", a+ reads %d", fgetc(f));
  rewind(f);
  printf(" and %d", fgetc(f));
  fputs("three\n", f);
  printf(", at %ld", ftell(f));
  printf(", fclose: %d\n", fclose(f));
  printf("wx again: %s\n", fopen("notes.txt", "wx") ? "opened" : "NULL");
  return 1;
}

static void remove_one(void)
{
  FILE *f = fopen("gone.txt", "w");
  if (f)
    fclose(f);
  f = fopen("gone.txt", "r");
  printf("gone.txt: %s, reads %d", f ? "there" : "NULL", f ? fgetc(f) : 0);
  printf(", feof %d", f && feof(f));
  if (f)
    fclose(f);
  printf(", remove: %d", remove("gone.txt"));
  printf(", again: %d", remove("sdmc:/gone.txt"));
  printf(", then %s\n", fopen("gone.txt", "r") ? "there" : "NULL");
  printf("no such device: %s; romfs:/, not mounted: %s; fclose(NULL): %d\n", fopen("sd:/a", "w") ? "opened" : "NULL",
         fopen("romfs:/a", "r") ? "opened" : "NULL", fclose(NULL));
  fflush(stdout);
  fprintf(stderr, "stderr and ");
  fprintf(stdout, "stdout print, fflush(NULL): %d\n", fflush(NULL));
}

static const char left[] = "never closed 41\n";

static int first_run(void)
{
  if (!write_scores())
    return 0;
  read_scores();
  if (!write_picture() || !write_notes())
    return 0;
  remove_one();
  FILE *f = fopen(names[LEFT], "w");
  SDL_RWops *rw = SDL_RWFromFile(names[STREAM], "w");
  if (!f || !rw)
    return 0;
  fprintf(f, "never closed %d\n", 41);
  SDL_RWwrite(rw, picture, 1, 100);
  print_file("saved", SCORES, scores, sizeof scores - 1);
  print_file("saved", PICTURE, picture, sizeof picture);
  print_file("saved", NOTES, notes, sizeof notes - 1);
  print_file("saved", LEFT, left, sizeof left - 1);
  print_file("saved", STREAM, picture, 100);
  return 1;
}

/* ---- The frames */

static int quit_asked(void)
{
  SDL_Event e;
  int quit = 0;
  while (SDL_PollEvent(&e))
    quit |= e.type == SDL_QUIT;
  return quit;
}

/* The picture's bytes as squares, a row further down in each frame. */
static void draw(SDL_Renderer *ren, const Uint8 *p, int f)
{
  SDL_SetRenderDrawColor(ren, 12, 20, 40, 255);
  SDL_RenderClear(ren);
  for (int y = 0; y < SIDE; y++)
    for (int x = 0; x < SIDE; x++) {
      const Uint8 v = p[(y + f) % SIDE * SIDE + x];
      SDL_Rect r;
      r.x = 296 + x * 22;
      r.y = 8 + y * 22;
      r.w = 20;
      r.h = 20;
      SDL_SetRenderDrawColor(ren, v, (Uint8)(255 - v), (Uint8)(v * 3), 255);
      SDL_RenderFillRect(ren, &r);
    }
  SDL_RenderPresent(ren);
}

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0)
    return 1;
  SDL_Window *win = SDL_CreateWindow("sdlsave", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, 0);
  SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
  if (!ren)
    return 1;
  static Uint8 bytes[2048];
  make_picture();
  int found = 0;
  for (int i = 0; i < FILES; i++) {
    const size_t n = read_all(names[i], i % 2, bytes, sizeof bytes);
    if (n) {
      print_file("found", i, bytes, n);
      found++;
    }
  }
  if (!found && !first_run()) {
    printf("sdlsave: a file did not open\n");
    return 1;
  }
  memset(picture, 0, sizeof picture);
  read_all("sdmc:art/deep/picture.bin", 0, picture, sizeof picture);
  for (int f = 0; f < SDLSAVE_TEST_FRAMES && !quit_asked(); f++)
    draw(ren, picture, f);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  return 0;
}
