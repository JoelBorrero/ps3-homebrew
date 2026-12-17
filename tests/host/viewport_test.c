/* Host test for engine/src/viewport.c: every count from 1 to 4 at 1280x720, 960x1080, 720x480, 720x576 and the odd
 * size 721x577, with the 4-pixel divider of Split-Screen and with no gap. Checks the layout rules of
 * engine/include/engine/viewport.h pixel by pixel (no overlap; every pixel is in a rectangle, a divider or, with 3
 * players, the empty bottom-right quadrant), where each player's rectangle sits, which rectangle gets the extra
 * pixel, viewport_aspect, and the -1 cases. Prints one line per failure and a summary; exits 0 only when every check
 * passes. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../engine/src/viewport.c"

static int failures, checks;

static void expect(int ok, const char *what, int count, int32_t w, int32_t h, int32_t gap) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL %s (%d viewports, %dx%d, gap %d)\n", what, count, (int)w, (int)h, (int)gap);
  }
}

static int inside(const viewport_rect *r, int32_t x, int32_t y) {
  return x >= r->x && x < r->x + r->w && y >= r->y && y < r->y + r->h;
}

static void check_layout(int count, int32_t w, int32_t h, int32_t gap) {
  viewport_rect r[VIEWPORT_MAX];
  memset(r, 0, sizeof r);
  const int n = viewport_layout(count, w, h, gap, r);
  expect(n == count, "returns the count", count, w, h, gap);
  if (n != count) return;

  for (int i = 0; i < n; i++)
    expect(r[i].w >= 1 && r[i].h >= 1 && r[i].x >= 0 && r[i].y >= 0 && r[i].x + r[i].w <= w && r[i].y + r[i].h <= h,
           "every rectangle is on the screen and not empty", count, w, h, gap);

  /* Where each player sits. */
  expect(r[0].x == 0 && r[0].y == 0, "player 1 starts at the top-left corner", count, w, h, gap);
  if (count == 1) expect(r[0].w == w && r[0].h == h, "one player has the whole screen", count, w, h, gap);
  if (count == 2) {
    expect(r[0].w == w && r[1].w == w && r[1].x == 0, "two players have the full width", count, w, h, gap);
    expect(r[1].y == r[0].h + gap && r[1].y + r[1].h == h, "player 2 is below player 1, past the divider", count, w,
           h, gap);
    expect(r[1].h == r[0].h || r[1].h == r[0].h + 1, "the bottom half gets the extra pixel", count, w, h, gap);
  }
  if (count >= 3) {
    expect(r[1].x == r[0].w + gap && r[1].y == 0 && r[1].x + r[1].w == w && r[1].h == r[0].h,
           "player 2 is top-right, past the divider", count, w, h, gap);
    expect(r[2].x == 0 && r[2].y == r[0].h + gap && r[2].w == r[0].w && r[2].y + r[2].h == h,
           "player 3 is bottom-left, past the divider", count, w, h, gap);
    expect(r[1].w == r[0].w || r[1].w == r[0].w + 1, "the right column gets the extra pixel", count, w, h, gap);
    expect(r[2].h == r[0].h || r[2].h == r[0].h + 1, "the bottom row gets the extra pixel", count, w, h, gap);
  }
  if (count == 4)
    expect(r[3].x == r[1].x && r[3].y == r[2].y && r[3].w == r[1].w && r[3].h == r[2].h,
           "player 4 is bottom-right", count, w, h, gap);

  /* Pixel by pixel: no overlap, and every uncovered pixel is a divider (between two rows or two columns) or the
   * empty quadrant of 3 players. */
  long covered = 0, overlap = 0, stray = 0, area = 0;
  for (int i = 0; i < n; i++) area += (long)r[i].w * r[i].h;
  for (int32_t y = 0; y < h; y++) {
    for (int32_t x = 0; x < w; x++) {
      int in = 0;
      for (int i = 0; i < n; i++) in += inside(&r[i], x, y);
      if (in > 1) overlap++;
      if (in >= 1) {
        covered++;
        continue;
      }
      const int row_divider = count >= 2 && y >= r[0].h && y < r[0].h + gap;
      const int col_divider = count >= 3 && x >= r[0].w && x < r[0].w + gap;
      const int empty_quadrant = count == 3 && x >= r[1].x && y >= r[2].y;
      if (!row_divider && !col_divider && !empty_quadrant) stray++;
    }
  }
  expect(overlap == 0, "no two rectangles overlap", count, w, h, gap);
  expect(covered == area, "the rectangles cover their own area once", count, w, h, gap);
  expect(stray == 0, "every pixel outside the rectangles is a divider or the empty quadrant", count, w, h, gap);
  long divider = 0;
  if (count == 2) divider = (long)w * gap;
  if (count >= 3) divider = (long)w * gap + (long)h * gap - (long)gap * gap;
  long empty = count == 3 ? (long)(w - r[1].x) * (h - r[2].y) : 0;
  expect(covered + divider + empty == (long)w * h, "rectangles, dividers and the empty quadrant tile the screen",
         count, w, h, gap);

  for (int i = 0; i < n; i++) {
    const float a = viewport_aspect(&r[i]), want = (float)r[i].w / (float)r[i].h;
    expect(a == want, "viewport_aspect is w / h", count, w, h, gap);
  }
}

static void check_errors(void) {
  viewport_rect r[VIEWPORT_MAX];
  const viewport_rect marker = {-7, -7, -7, -7};
  for (int i = 0; i < VIEWPORT_MAX; i++) r[i] = marker;
  expect(viewport_layout(0, 1280, 720, 4, r) == -1, "count 0 is refused", 0, 1280, 720, 4);
  expect(viewport_layout(5, 1280, 720, 4, r) == -1, "count 5 is refused", 5, 1280, 720, 4);
  expect(viewport_layout(-1, 1280, 720, 4, r) == -1, "count -1 is refused", -1, 1280, 720, 4);
  expect(viewport_layout(2, 1280, 720, -1, r) == -1, "a negative gap is refused", 2, 1280, 720, -1);
  expect(viewport_layout(4, 1280, 720, 4, NULL) == -1, "a NULL output is refused", 4, 1280, 720, 4);
  expect(viewport_layout(1, 0, 720, 4, r) == -1, "a screen 0 wide is refused", 1, 0, 720, 4);
  expect(viewport_layout(1, 1280, 0, 4, r) == -1, "a screen 0 high is refused", 1, 1280, 0, 4);
  expect(viewport_layout(2, 1280, 5, 4, r) == -1, "2 rows that do not fit are refused", 2, 1280, 5, 4);
  expect(viewport_layout(4, 5, 720, 4, r) == -1, "2 columns that do not fit are refused", 4, 5, 720, 4);
  expect(viewport_layout(3, 5, 720, 4, r) == -1, "2 columns that do not fit are refused", 3, 5, 720, 4);
  int untouched = 1;
  for (int i = 0; i < VIEWPORT_MAX; i++)
    untouched &= r[i].x == -7 && r[i].y == -7 && r[i].w == -7 && r[i].h == -7;
  expect(untouched, "a refused layout writes nothing", 0, 0, 0, 0);
  /* The smallest screens that fit. */
  expect(viewport_layout(1, 1, 1, 4, r) == 1, "a 1x1 screen holds 1 viewport", 1, 1, 1, 4);
  expect(viewport_layout(2, 1, 6, 4, r) == 2 && r[0].h == 1 && r[1].y == 5 && r[1].h == 1,
         "a screen 6 high holds 2 rows of 1 pixel", 2, 1, 6, 4);
  expect(viewport_layout(4, 6, 6, 4, r) == 4 && r[3].x == 5 && r[3].w == 1, "a 6x6 screen holds 4 viewports", 4, 6,
         6, 4);
  const viewport_rect flat = {0, 0, 10, 0};
  expect(viewport_aspect(&flat) == 1.0f && viewport_aspect(NULL) == 1.0f, "viewport_aspect of no height is 1", 0, 0,
         0, 0);
}

int main(void) {
  static const int32_t sizes[][2] = {{1280, 720}, {960, 1080}, {720, 480}, {720, 576}, {721, 577}};
  static const int32_t gaps[] = {4, 0, 3};
  for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++)
    for (size_t g = 0; g < sizeof gaps / sizeof gaps[0]; g++)
      for (int count = 1; count <= VIEWPORT_MAX; count++) check_layout(count, sizes[s][0], sizes[s][1], gaps[g]);
  /* Split-Screen's own layout at 1280x720, written out by hand. */
  viewport_rect r[VIEWPORT_MAX];
  expect(viewport_layout(4, 1280, 720, 4, r) == 4 && r[0].w == 638 && r[0].h == 358 && r[1].x == 642 &&
             r[1].w == 638 && r[2].y == 362 && r[2].h == 358,
         "4 viewports at 1280x720 are 638x358 at x 0 and 642, y 0 and 362", 4, 1280, 720, 4);
  expect(viewport_layout(4, 721, 577, 4, r) == 4 && r[0].w == 358 && r[1].x == 362 && r[1].w == 359 &&
             r[0].h == 286 && r[2].y == 290 && r[2].h == 287,
         "4 viewports at 721x577: the right and bottom get the extra pixel", 4, 721, 577, 4);
  check_errors();
  printf("viewport_test: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
