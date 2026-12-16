/* Seven-segment digits made of rectangles: portable C11, no platform headers.
 * Byte order: no data crosses machines here; the values are plain integers in memory. */
#ifndef ENGINE_SEGMENTS_H
#define ENGINE_SEGMENTS_H

#include <stdint.h>

typedef struct {
  int32_t x, y, w, h;
} seg_rect;

/* The rectangles that draw `value` in decimal (no leading zeros; 0 is one digit), centred on (cx, cy), each digit
 * `digit_h` tall. With h = digit_h: width w = h / 2, thickness t = h / 10 (at least 1), gap g = h / 4,
 * middle m = (h - t) / 2. Segments of a digit, relative to its top-left corner, in this order:
 *   a (0, 0, w, t)      b (w - t, 0, t, m + t)  c (w - t, m, t, h - m)  d (0, h - t, w, t)
 *   e (0, m, t, h - m)  f (0, 0, t, m + t)      g (0, m, w, t)
 * Segments may overlap at corners. Rectangles come out digit by digit, most significant first, each digit's
 * segments in the order a to g. Returns the number of rectangles written, or -1 (writing nothing) when digit_h is
 * below 10 or above 10000, `out` is NULL, or `max` is smaller than the count.
 * cx and cy must lie within +/- 1,000,000 (screen coordinates); larger values may overflow int32_t. */
int seg_layout(uint32_t value, int32_t cx, int32_t cy, int32_t digit_h, seg_rect *out, int max);

#endif
