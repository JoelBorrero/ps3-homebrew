/* Host test for engine/src/segments.c. The expected rectangles are written out by hand from the rules in
 * engine/include/engine/segments.h: digit_h 72 gives w 36, t 7, g 18, m 32; centre (100, 100), so a digit's top
 * is y 64. A one-digit number starts at x 82, two digits at x 55, three digits at x 28 (digits 54 apart). */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../engine/src/segments.c"

static const seg_rect EXP_0[] = {
    /* digit 0 at x=82 */
    {82, 64, 36, 7},
    {111, 64, 7, 39},
    {111, 96, 7, 40},
    {82, 129, 36, 7},
    {82, 96, 7, 40},
    {82, 64, 7, 39},
};
static const seg_rect EXP_1[] = {
    /* digit 1 at x=82 */
    {111, 64, 7, 39},
    {111, 96, 7, 40},
};
static const seg_rect EXP_8[] = {
    /* digit 8 at x=82 */
    {82, 64, 36, 7},
    {111, 64, 7, 39},
    {111, 96, 7, 40},
    {82, 129, 36, 7},
    {82, 96, 7, 40},
    {82, 64, 7, 39},
    {82, 96, 36, 7},
};
static const seg_rect EXP_47[] = {
    /* digit 4 at x=55 */
    {84, 64, 7, 39},
    {84, 96, 7, 40},
    {55, 64, 7, 39},
    {55, 96, 36, 7},
    /* digit 7 at x=109 */
    {109, 64, 36, 7},
    {138, 64, 7, 39},
    {138, 96, 7, 40},
};
static const seg_rect EXP_300[] = {
    /* digit 3 at x=28 */
    {28, 64, 36, 7},
    {57, 64, 7, 39},
    {57, 96, 7, 40},
    {28, 129, 36, 7},
    {28, 96, 36, 7},
    /* digit 0 at x=82 */
    {82, 64, 36, 7},
    {111, 64, 7, 39},
    {111, 96, 7, 40},
    {82, 129, 36, 7},
    {82, 96, 7, 40},
    {82, 64, 7, 39},
    /* digit 0 at x=136 */
    {136, 64, 36, 7},
    {165, 64, 7, 39},
    {165, 96, 7, 40},
    {136, 129, 36, 7},
    {136, 96, 7, 40},
    {136, 64, 7, 39},
};

static int failures;

static void fail(const char *what, uint32_t value) {
  printf("segments_test: FAILED %s (value %u)\n", what, (unsigned)value);
  failures++;
}

#define CHECK_EXACT(v)                                                                      \
  do {                                                                                      \
    seg_rect got[80];                                                                       \
    int want = (int)(sizeof EXP_##v / sizeof EXP_##v[0]);                                   \
    int n = seg_layout(v, 100, 100, 72, got, 80);                                           \
    if (n != want || memcmp(got, EXP_##v, sizeof(seg_rect) * (size_t)want) != 0) fail("exact rectangles", v); \
  } while (0)

static void check_count(uint32_t value, int want) {
  seg_rect got[80];
  if (seg_layout(value, 0, 0, 72, got, 80) != want) fail("count", value);
  if (want > 0 && seg_layout(value, 0, 0, 72, got, want) != want) fail("count with max exactly the count", value);
}

int main(void) {
  CHECK_EXACT(0);
  CHECK_EXACT(1);
  CHECK_EXACT(8);
  CHECK_EXACT(47);
  CHECK_EXACT(300);

  /* Segments per digit: 6 2 5 5 4 5 6 3 7 6 */
  static const int per_digit[10] = {6, 2, 5, 5, 4, 5, 6, 3, 7, 6};
  for (uint32_t d = 0; d < 10; d++) check_count(d, per_digit[d]);
  /* 4294967295: 4 2 9 4 9 6 7 2 9 5 = 4+5+6+4+6+6+3+5+6+5 = 50 */
  check_count(4294967295u, 50);

  /* Errors return -1 and leave `out` untouched. */
  seg_rect s[4], z[4];
  memset(s, 0x5a, sizeof s);
  memcpy(z, s, sizeof s);
  if (seg_layout(8, 0, 0, 72, s, 6) != -1) fail("max one too small", 8); /* 8 needs 7 */
  if (seg_layout(8, 0, 0, 9, s, 4) != -1) fail("digit_h 9", 8);
  if (seg_layout(8, 0, 0, 10001, s, 4) != -1) fail("digit_h 10001", 8);
  {
    seg_rect big[80];
    if (seg_layout(8, 0, 0, 72, NULL, 80) != -1) fail("out NULL", 8);
    if (seg_layout(47, 0, 0, 72, big, 6) != -1) fail("max one too small", 47); /* 47 needs 7 */
  }
  if (memcmp(s, z, sizeof s) != 0) fail("out untouched", 8);

  if (failures != 0) return 1;
  printf("segments_test: ok\n");
  return 0;
}
