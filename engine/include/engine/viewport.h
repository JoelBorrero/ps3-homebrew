/* Split-screen layout: the rectangles of 1 to 4 players' views on one screen (engine/src/viewport.c). Portable C11.
 * Rectangles are in pixels, origin at the top-left of the screen, y down, as video_clear_rect and video_set_viewport
 * (engine/ps3/video.h) take them.
 * Byte order: plain integers in the machine's own order; nothing here leaves the machine. */
#ifndef ENGINE_VIEWPORT_H
#define ENGINE_VIEWPORT_H

#include <stdint.h>

#define VIEWPORT_MAX 4

typedef struct {
  int32_t x, y, w, h;
} viewport_rect;

/* Fills out[0] to out[count - 1] with the players' rectangles on a screen_w by screen_h screen:
 *   1: the whole screen;
 *   2: the top half (player 1) and the bottom half (player 2);
 *   3 and 4: quadrants, player 1 top-left, 2 top-right, 3 bottom-left, 4 bottom-right (with 3 players the
 *      bottom-right quadrant is left empty).
 * Neighbouring rectangles are gap pixels apart (the divider); the rectangles and the dividers between them tile the
 * screen exactly. When the screen minus the gap does not split evenly, the extra pixel goes to the right or bottom
 * rectangle. Returns count, or -1 writing nothing when out is NULL, count is outside 1 to 4, gap is below 0, or the
 * screen is too small to give every rectangle at least 1 pixel each way. */
int viewport_layout(int count, int32_t screen_w, int32_t screen_h, int32_t gap, viewport_rect out[VIEWPORT_MAX]);

/* r->w / r->h, the aspect for a projection drawn into the rectangle (1 for a rectangle with no height). */
float viewport_aspect(const viewport_rect *r);

#endif
