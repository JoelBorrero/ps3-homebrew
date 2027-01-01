/* The game's own files (ticket 062): sprites.bin, track0.bin to track3.bin and the tunes. make-files.c makes them on the machine that
 * builds, with upstream's code, because a PS3 would need minutes. Their numbers are little-endian, as the translated program is; on a
 * big-endian machine (the rules test) they are turned round once, when a file is loaded.
 * A file that is missing or has not the right size ends the program with a line on the TTY. */
#ifndef FJORDRALLY_FILES_H
#define FJORDRALLY_FILES_H

/* sprites.bin, for each of upstream's pictures: n, ppu (float), for each row 4 bytes (the first pixel that is there, the one after the
 * last, whether there is no hole between them, 0), and n * n pixels. */
#define NSPR (NCH * NANG + O_N + I_N - 1 + NANG + 1 + 6)
#define SPAN 4

static Spr *sprite_at(int i)
{
  if (i < NCH * NANG)
    return &kart[i / NANG][i % NANG];
  i -= NCH * NANG;
  if (i < O_N)
    return &objspr[i];
  i -= O_N;
  if (i < I_N - 1)
    return &isp[i + 1];
  i -= I_N - 1;
  if (i < NANG)
    return &gullspr[i];
  i -= NANG;
  return i ? &cratespr[i - 1] : &berryspr;
}

/* track<n>.bin: this, all of it numbers of 4 bytes but for the map. */
typedef struct {
  int n, nobjs, ncrates, nberries;
  u32 rs;
  float cx[MAXN], cy[MAXN], ca[MAXN], curv[MAXN];
  Obj objs[200];
  Crate crates[24], berries[80];
  u32 pal[256], mini[64 * 64], bg[BGH][BGW];
  u8 map[MS * MS];
} TrackFile;
#define TRACK_NUMBERS (offsetof(TrackFile, map) / 4)

#ifndef FJ_MAKE

static void stop(const char *why, const char *name)
{
  printf("fjordrally: %s romfs:/%s\n", why, name);
  fflush(stdout);
  exit(1);
}

static u8 *file(const char *name, size_t *size)
{
  char path[64];
  snprintf(path, sizeof path, "romfs:/%s", name);
  void *data = SDL_LoadFile(path, size);
  if (!data)
    stop("cannot read", name);
  return data;
}

/* Little-endian numbers in a file's memory become this machine's. */
static void numbers(void *data, size_t count, int size)
{
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
  for (u8 *p = data; count--; p += size)
    for (int i = 0; i < size / 2; i++) {
      const u8 t = p[i];
      p[i] = p[size - 1 - i];
      p[size - 1 - i] = t;
    }
#else
  (void)data, (void)count, (void)size;
#endif
}

static void sprites_load(void)
{
  size_t size;
  u8 *p = file("sprites.bin", &size);
  const u8 *end = p + size;
  for (int i = 0; i < NSPR; i++) {
    Spr *s = sprite_at(i);
    if (end - p < 8)
      stop("not the sprites:", "sprites.bin");
    numbers(p, 2, 4);
    memcpy(&s->n, p, 4);
    memcpy(&s->ppu, p + 4, 4);
    p += 8;
    if (s->n < 1 || s->n > 255 || end - p < (SPAN + 4 * s->n) * s->n)
      stop("not the sprites:", "sprites.bin");
    s->span = p;
    p += SPAN * s->n;
    numbers(p, s->n * s->n, 4);
    s->px = (u32 *)(void *)p;
    p += 4 * s->n * s->n;
  }
  if (p != end)
    stop("not the sprites:", "sprites.bin");
}

static TrackFile *track_files[4];
static u32 fogpal[226][M_N * 8]; /* the map's colours in each strength of the fog */

/* The sky, once for each width of a view, with the columns that this view shows: its rows are only copied. */
#define SKIES 3
static const struct { float f; int w; } sky_view[SKIES] = {{240, 400}, {138, 400}, {126, 199}};
static int sky_w[SKIES];
static u32 *sky[SKIES];

static void tracks_load(void (*progress)(int, int))
{
  for (int i = 0; i < 4; i++) {
    char name[24];
    size_t size;
    snprintf(name, sizeof name, "track%d.bin", i);
    TrackFile *t = (void *)file(name, &size);
    if (size != sizeof *t)
      stop("not a track:", name);
    numbers(t, TRACK_NUMBERS, 4);
    if (t->n < 100 || t->n > MAXN || t->nobjs < 0 || t->nobjs > 200 || t->ncrates < 0 || t->ncrates > 24 || t->nberries < 0 || t->nberries > 80)
      stop("not a track:", name);
    track_files[i] = t;
    progress(i + 1, 5);
  }
  for (int k = 0; k < SKIES; k++) {
    sky_w[k] = sky_view[k].w * 2 * PI / (2 * atanf(sky_view[k].w / 2 / sky_view[k].f));
    sky[k] = malloc((sky_w[k] + sky_view[k].w) * BGH * sizeof(u32));
    if (!sky[k])
      stop("no memory for", "track0.bin");
  }
}

/* In place of upstream's function of this name, which works the track out. */
static void track_load(int id)
{
  if (id == curtrk) {
    for (int i = 0; i < ncrates; i++)
      crates[i].t = 0;
    for (int i = 0; i < nberries; i++)
      berries[i].t = 0;
    return;
  }
  TrackFile *f = track_files[id];
  curtrk = id;
  T = &tracks[id];
  N = f->n;
  nobjs = f->nobjs;
  ncrates = f->ncrates;
  nberries = f->nberries;
  rs = f->rs;
  memcpy(cx, f->cx, sizeof cx);
  memcpy(cy, f->cy, sizeof cy);
  memcpy(ca, f->ca, sizeof ca);
  memcpy(curv, f->curv, sizeof curv);
  memcpy(objs, f->objs, sizeof objs);
  memcpy(crates, f->crates, sizeof crates);
  memcpy(berries, f->berries, sizeof berries);
  memcpy(pal, f->pal, sizeof pal);
  memcpy(mini, f->mini, sizeof mini);
  map = f->map;
  for (int g = 0; g < 226; g++)
    for (int i = 0; i < M_N * 8; i++)
      fogpal[g][i] = g ? mix(pal[i], T->fog, g) : pal[i];
  for (int k = 0; k < SKIES; k++) {
    const int w = sky_w[k], step = (BGW << 16) / w;
    u32 *d = sky[k];
    for (int y = 0; y < BGH; y++, d += w + sky_view[k].w) {
      const u32 *row = f->bg[y];
      for (int x = 0, at = step / 2; x < w; x++, at += step)
        d[x] = row[at >> 16];
      memcpy(d + w, d, sky_view[k].w * sizeof(u32));
    }
  }
}

static void songs_load(void)
{
  for (int fast = 0; fast < 2; fast++)
    for (int i = fast; i < SONGS; i++) { /* the title's has no last lap */
      char name[24];
      size_t size;
      snprintf(name, sizeof name, "song%d%s.adp", i, fast ? "f" : "");
      u8 *p = file(name, &size);
      Tune *t = &tunes[fast][i];
      if (size < 4)
        stop("not a tune:", name);
      numbers(p, 1, 4);
      memcpy(&t->count, p, 4);
      const size_t marks = t->count / MARK + (t->count % MARK != 0);
      if (!t->count || size != 4 + marks * 8 + t->count)
        stop("not a tune:", name);
      numbers(p + 4, marks * 4, 2);
      t->marks = (const int16_t *)(const void *)(p + 4);
      t->code = p + 4 + marks * 8;
      for (size_t m = 0; m < marks; m++)
        if ((unsigned)t->marks[m * 4 + 1] > 88 || (unsigned)t->marks[m * 4 + 3] > 88)
          stop("not a tune:", name);
      tune_seek(t, 0);
    }
}

#endif
#endif
