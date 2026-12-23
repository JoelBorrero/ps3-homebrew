/* Host test for apps/sdlrender's audio blocks (ticket 038, apps/sdlrender/source/audioblocks.h) with a simulated port
 * reader: which frames are wanted, where they go, and what happens after a gap. Every expected value was worked out by
 * hand from the rules in docs/sdlrender.md, "Sound". tests/big-endian/sdl_audioblocks_test.c runs the same file on a
 * big-endian CPU. Prints what it checks; exits 0 only when every check passes. */
#include <stdio.h>
#include <string.h>

#include "../../engine/src/mixer.c"
#include "../../apps/sdlrender/source/audioblocks.h"

#define MS UINT64_C(1000000)
#define FRAMES (16 * 256)

static int failures;
static float port[FRAMES][2];
static audioblocks b;
static int next_value; /* the next frame's left sample; its right one is minus that */

static void expect(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

/* Writes n frames of the running count, piece at a time. */
static void write_frames(uint32_t n, uint32_t piece) {
  int16_t lr[2 * 256];
  while (n) {
    const uint32_t k = n < piece ? n : piece;
    for (uint32_t i = 0; i < k; i++, next_value++) {
      lr[2 * i] = (int16_t)next_value;
      lr[2 * i + 1] = (int16_t)-next_value;
    }
    audioblocks_write(&b, port[0], lr, k);
    n -= k;
  }
}

/* Whether block holds the count from first on. */
static int block_is(unsigned block, int first) {
  for (int i = 0; i < 256; i++) {
    const float *f = port[block * 256 + (unsigned)i];
    if (f[0] != (float)(first + i) / 32768.0f || f[1] != (float)-(first + i) / 32768.0f) return 0;
  }
  return 1;
}

static void start(void) {
  memset(port, 0, sizeof port);
  audioblocks_init(&b);
  next_value = 1;
}

int main(void) {
  start();
  int ok = audioblocks_wanted(&b, 0, 5 * MS) == 14 * 256;
  write_frames(14 * 256, 256);
  for (unsigned k = 0; k < 14; k++) ok &= block_is(k + 1, 1 + (int)k * 256);
  for (int i = 0; i < 256; i++) ok &= port[i][0] == 0 && port[15 * 256 + i][0] == 0;
  expect(ok, "the reader at block 0: blocks 1 to 14, in order; not the one it reads, nor the one behind it");
  expect(audioblocks_wanted(&b, 0, 6 * MS) == 0, "nothing more while it stays there");

  /* The reader at 5: up to 19, that is 15, 0, 1, 2, 3; the count goes on from 14 * 256 + 1 = 3585. */
  ok = audioblocks_wanted(&b, 5, 32 * MS) == 5 * 256;
  write_frames(5 * 256, 7);
  ok &= block_is(15, 3585) && block_is(0, 3841) && block_is(1, 4097) && block_is(2, 4353) && block_is(3, 4609);
  ok &= block_is(4, 1 + 3 * 256) && block_is(14, 1 + 13 * 256);
  expect(ok, "at block 5: 15, then 0 to 3, over the ring's end, in pieces of 7 frames; 4 to 14 stay");

  ok = audioblocks_wanted(&b, 6 + 16 * 1000, 37 * MS) == 256; /* 1000 rounds later, as far as the index tells */
  write_frames(1, 1);
  write_frames(200, 200);
  write_frames(55, 55);
  ok &= block_is(4, 4865);
  expect(ok, "the index counts modulo 16; a block in pieces of 1, 200 and 55");
  write_frames(100, 100);
  expect(block_is(4, 4865) && block_is(5, 1 + 4 * 256), "frames nobody asked for go nowhere");
  expect(b.restarts == 0, "no gap so far");

  /* Every split of a block, over many steps of a reader that goes on one block at a time. */
  start();
  audioblocks_wanted(&b, 0, 0);
  write_frames(14 * 256, 256);
  ok = 1;
  for (unsigned read = 1; read < 100; read++) { /* the count stays below 32768 */
    const int first = next_value;
    ok &= audioblocks_wanted(&b, read, read * 5 * MS) == 256;
    write_frames(256, read);
    ok &= block_is((read + 14) % 16, first);
  }
  expect(ok && b.restarts == 0, "99 blocks more, each in pieces of its own size");

  /* 74 ms is 13.9 blocks: from the end of block 0 the reader can come as far as 14, the last one written. */
  start();
  audioblocks_wanted(&b, 0, 0);
  write_frames(14 * 256, 256);
  expect(audioblocks_wanted(&b, 14, 74 * MS) == 14 * 256 && b.due[0] == 15 && b.restarts == 0,
         "74 ms later, the reader in the last block written: 14 more, no gap");

  /* It passed them: at 15 the next block to write is 15 itself. */
  start();
  audioblocks_wanted(&b, 0, 0);
  write_frames(14 * 256, 256);
  expect(audioblocks_wanted(&b, 15, 73 * MS) == 14 * 256 && b.due[0] == 0 && b.due[13] == 13 && b.restarts == 1,
         "a reader that overtook: writing starts again just after it, and that is a gap");

  /* Two seconds later the index is 3, which would be 3 blocks on, with only 15, 0 and 1 due. The clock tells. */
  start();
  audioblocks_wanted(&b, 0, 0);
  write_frames(14 * 256, 256);
  ok = audioblocks_wanted(&b, 3, 2000 * MS) == 14 * 256 && b.due[0] == 4 && b.due[13] == 1;
  const int first = next_value;
  write_frames(14 * 256, 256);
  ok &= block_is(4, first) && block_is(1, first + 13 * 256);
  expect(ok && b.restarts == 1, "a long gap: all 14 blocks again, just after the reader");
  expect(audioblocks_wanted(&b, 4, 2005 * MS) == 256 && b.restarts == 1, "then on as before");
  expect(audioblocks_wanted(&b, 5, 2079 * MS) == 256 && audioblocks_wanted(&b, 6, 2153 * MS + 1) == 14 * 256 &&
             b.restarts == 2,
         "74 ms is no gap, 1 ns more is");

  start();
  expect(audioblocks_wanted(&b, 9, 5000 * MS) == 14 * 256 && b.due[0] == 10 && b.restarts == 0,
         "the first look, however late, is no gap: it starts just after the reader");

  static const int16_t ends[] = {-32768, 32767, 0, 1, -1, 16384};
  audioblocks_write(&b, port[0], ends, 3);
  const float *f = port[10 * 256];
  expect(f[0] == -1.0f && f[1] == 0x1.fffcp-1f && f[2] == 0.0f && f[3] == 0x1p-15f && f[4] == -0x1p-15f && f[5] == 0.5f,
         "samples as floats, v / 32768: -1 to 32767/32768");
  return failures != 0;
}
