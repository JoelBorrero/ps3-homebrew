/* A tune (ticket 062): IMA ADPCM, 22,050 samples a second, two sides, a byte for both (left in its low half). The file is little-endian:
 * the count of samples (u32), then for each 4,096 samples a mark with both sides' state there (value and step, s16), then the bytes.
 * make-files.c writes it, mixer.h plays it. */
#ifndef FJORDRALLY_TUNE_H
#define FJORDRALLY_TUNE_H

#define MARK 4096u /* samples from one mark to the next */

typedef struct {
  const u8 *code;
  const int16_t *marks;
  u32 count, at;
  int value[2], step[2];
} Tune;

static const int16_t ima_steps[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157,
    173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707,
    1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635,
    13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};

static inline void tune_side(Tune *t, int side, int code)
{
  static const signed char change[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
  const int by = ((2 * (code & 7) + 1) * ima_steps[t->step[side]]) >> 3;
  const int v = code & 8 ? t->value[side] - by : t->value[side] + by, s = t->step[side] + change[code & 7];
  t->value[side] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
  t->step[side] = s < 0 ? 0 : s > 88 ? 88 : s;
}

/* Goes to the last mark before a sample. */
static void tune_seek(Tune *t, u32 at)
{
  u32 mark = at / MARK;
  if (mark * MARK >= t->count)
    mark = 0;
  t->at = mark * MARK;
  for (int side = 0; side < 2; side++) {
    t->value[side] = t->marks[mark * 4 + side * 2];
    t->step[side] = t->marks[mark * 4 + side * 2 + 1];
  }
}

/* The next sample: value[0] and value[1]. After the last one comes the first. */
static inline void tune_next(Tune *t)
{
  if (t->at == t->count)
    tune_seek(t, 0);
  const int code = t->code[t->at++];
  tune_side(t, 0, code & 15);
  tune_side(t, 1, code >> 4);
}

#endif
