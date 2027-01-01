/* Makes the game's files on the machine that builds (ticket 062), with upstream's own code: its ray tracer for the pictures, its tracks
 * and its tunes. make-files.sh runs it once for each file. files.h and tune.h say what is in them; every number is written byte by
 * byte, little-endian.
 *   make-files <folder> sprites | track <0 to 3> | song <0 to 4> | fast <1 to 4> */
#define FJ_MAKE
#include "sprites.h"
#include "audio.h"
#include "tune.h"
#include "files.h"

static FILE *out;

static void put16(int v)
{
  putc(v & 255, out);
  putc(v >> 8 & 255, out);
}

static void put32(u32 v)
{
  put16(v & 0xffff);
  put16(v >> 16);
}

static void put_numbers(const void *from, size_t n) /* of 4 bytes, whole or float */
{
  for (size_t i = 0; i < n; i++) {
    u32 v;
    memcpy(&v, (const u8 *)from + 4 * i, 4);
    put32(v);
  }
}

static void progress(int done, int all)
{
  (void)done, (void)all;
}

static void make_sprites(void)
{
  sprites_init(progress);
  for (int i = 0; i < NSPR; i++) {
    const Spr *s = sprite_at(i);
    put32(s->n);
    put_numbers(&s->ppu, 1);
    for (int y = 0; y < s->n; y++) {
      const u32 *row = s->px + y * s->n;
      int a = 0, b = s->n, holes = 0;
      while (a < b && !row[a])
        a++;
      while (b > a && !row[b - 1])
        b--;
      for (int x = a; x < b; x++)
        holes += !row[x];
      putc(a, out);
      putc(b, out);
      putc(!holes, out);
      putc(0, out);
    }
    for (int k = 0; k < s->n * s->n; k++)
      put32(s->px[k] == 0xff000001u ? 0xff010000u : s->px[k]); /* the outline, which source.sh leaves as it is: red and blue change places */
  }
}

static void make_track(int id)
{
  static TrackFile f;
  track_load(id);
  f.n = N;
  f.nobjs = nobjs;
  f.ncrates = ncrates;
  f.nberries = nberries;
  f.rs = rs;
#define COPY(WHAT) memcpy(f.WHAT, WHAT, sizeof f.WHAT)
  COPY(cx);
  COPY(cy);
  COPY(ca);
  COPY(curv);
  COPY(objs);
  COPY(crates);
  COPY(berries);
  COPY(pal);
  COPY(mini);
  COPY(bg);
  COPY(map);
  put_numbers(&f, TRACK_NUMBERS);
  fwrite(f.map, 1, sizeof f.map, out);
}

/* Close to tanhf, which upstream's mixer bends its sums with. */
static float soft(float x)
{
  return x > 3 ? 1 : x < -3 ? -1 : x * (27 + x * x) / (27 + 9 * x * x);
}

/* Upstream's synthesis at 44,100 Hz, two samples for each one of the file. Its last eighth is played first and not kept: then the
 * tune's beginning has the echo of its end, and it goes round without a gap. */
static void make_tune(int which, float speed)
{
  song = which;
  music_rate = speed;
  const u32 count = (u32)(256 * 30 / (songs[song].bpm * music_rate) * (RATE / 2)) & ~1u, marks = (count + MARK - 1) / MARK;
  u8 *code = malloc(count);
  int16_t *mark = malloc(marks * 4 * sizeof *mark);
  Tune t = {0};
  mpos = 256 - 32;
  if (!code || !mark)
    exit(1);
  for (int pass = 0; pass < 2; pass++)
    for (u32 i = 0; i < (pass ? count : count / 8); i++) {
      float x[2] = {0, 0};
      music(&x[0], &x[1]);
      music(&x[0], &x[1]);
      if (pass == 0)
        continue;
      if (i % MARK == 0)
        for (int side = 0; side < 2; side++) {
          mark[i / MARK * 4 + side * 2] = t.value[side];
          mark[i / MARK * 4 + side * 2 + 1] = t.step[side];
        }
      int both = 0;
      for (int side = 0; side < 2; side++) {
        const int want = soft(x[side] * .5f * .95f) * 31000, off = want - t.value[side];
        int c = abs(off) * 4 / ima_steps[t.step[side]];
        c = (c > 7 ? 7 : c) | (off < 0 ? 8 : 0);
        both |= c << (4 * side);
        tune_side(&t, side, c);
      }
      code[i] = both;
    }
  put32(count);
  for (u32 i = 0; i < marks * 4; i++)
    put16(mark[i]);
  fwrite(code, 1, count, out);
}

int main(int argc, char **argv)
{
  char path[600];
  const char *const what = argc > 2 ? argv[2] : "";
  const int n = argc > 3 ? atoi(argv[3]) : 0;
  if (!strcmp(what, "sprites"))
    snprintf(path, sizeof path, "%s/sprites.bin", argv[1]);
  else if (!strcmp(what, "track") && n >= 0 && n < 4)
    snprintf(path, sizeof path, "%s/track%d.bin", argv[1], n);
  else if ((!strcmp(what, "song") && n >= 0 && n < 5) || (!strcmp(what, "fast") && n > 0 && n < 5))
    snprintf(path, sizeof path, "%s/song%d%s.adp", argv[1], n, *what == 'f' ? "f" : "");
  else {
    fprintf(stderr, "usage: make-files <folder> sprites | track <0 to 3> | song <0 to 4> | fast <1 to 4>\n");
    return 2;
  }
  out = fopen(path, "wb");
  if (!out) {
    fprintf(stderr, "make-files: cannot write %s\n", path);
    return 1;
  }
  if (*what == 't')
    make_track(n);
  else if (!strcmp(what, "sprites"))
    make_sprites();
  else
    make_tune(n, *what == 'f' ? 1.1f : 1);
  const int bad = ferror(out);
  return fclose(out) != 0 || bad;
}
