/* Split-screen layout; see engine/include/engine/viewport.h. Portable C11.
 * Byte order: plain integers in the machine's own order. */
#include "engine/viewport.h"

#include <stddef.h>

static viewport_rect rect(int32_t x, int32_t y, int32_t w, int32_t h) {
  viewport_rect r = {x, y, w, h};
  return r;
}

int viewport_layout(int count, int32_t screen_w, int32_t screen_h, int32_t gap, viewport_rect out[VIEWPORT_MAX]) {
  if (out == NULL || count < 1 || count > VIEWPORT_MAX || gap < 0 || screen_w < 1 || screen_h < 1) return -1;
  if (count == 1) {
    out[0] = rect(0, 0, screen_w, screen_h);
    return 1;
  }
  /* Two rows: the top one gets the smaller half, the bottom one the extra pixel. */
  if (screen_h - gap < 2) return -1;
  const int32_t top_h = (screen_h - gap) / 2, bottom_h = screen_h - gap - top_h, bottom_y = top_h + gap;
  if (count == 2) {
    out[0] = rect(0, 0, screen_w, top_h);
    out[1] = rect(0, bottom_y, screen_w, bottom_h);
    return 2;
  }
  /* Two columns as well: the left one gets the smaller half, the right one the extra pixel. */
  if (screen_w - gap < 2) return -1;
  const int32_t left_w = (screen_w - gap) / 2, right_w = screen_w - gap - left_w, right_x = left_w + gap;
  out[0] = rect(0, 0, left_w, top_h);
  out[1] = rect(right_x, 0, right_w, top_h);
  out[2] = rect(0, bottom_y, left_w, bottom_h);
  if (count == 4) out[3] = rect(right_x, bottom_y, right_w, bottom_h);
  return count;
}

float viewport_aspect(const viewport_rect *r) {
  if (r == NULL || r->h <= 0) return 1.0f;
  return (float)r->w / (float)r->h;
}
