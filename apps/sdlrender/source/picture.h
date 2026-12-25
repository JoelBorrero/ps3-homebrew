/* What the RSX is told about a translated program's pixels (tickets 042 and 048; docs/sdlrender.md, "How a frame reaches the
 * screen"): the arithmetic of apps/breakout/source/frame.c, which draws whole frames for Switch Breakout and the SDL
 * programs, and the runtime's pictures (guest.h, rt_sdl_picture) for the SDL programs. Portable C11, no PS3 header: tested
 * on the host and on a big-endian CPU (tests/host/picture_test.c, tests/host/nx_framebuffer_test.c and their big-endian
 * twins). They cannot show what the RSX makes of it: only a screen does.
 * Byte order: pixels are bytes in memory, R, G, B, A, never converted. The background is a value, 0xAARRGGBB; the
 * vertices are the machine's own floats, which on the PS3 are the RSX's. */
#ifndef SDLRENDER_PICTURE_H
#define SDLRENDER_PICTURE_H

#include <stdint.h>

#include "../../../translator/runtime/guest.h" /* rt_sdl_picture; by its place, for the tests */
#include "engine/sprite.h"

/* The remap word of an A8R8G8B8 texture whose bytes in memory are R, G, B, A. The RSX takes them for A, R, G, B, so the
 * shader's A must come from B, R from A, G from R and B from G. By PSL1GHT's gcm_sys.h (the comment of gcmTexture's remap,
 * with an example that swaps red and blue): bits 8 to 15 hold a type for each of the shader's A, R, G and B, 2 bits each from
 * bit 8 up, where 2 is "remap"; bits 0 to 7 hold, in the same order, the component each one comes from, 0 to 3 for A, R, G
 * and B. The identity is 0xaae4. */
#define PICTURE_REMAP_RGBA 0xaa93u

/* The screen's colour for the bytes R, G, B, A: 0xAARRGGBB, as video_clear_screen takes it. */
uint32_t picture_background(const uint8_t rgba[4]);

/* The bytes from row to row of a texture width pixels wide: width * 4 rounded up to a multiple of 64. */
uint32_t picture_pitch(uint32_t width);

/* The whole texture over a box of the 1280x720 screen, as two triangles. */
void picture_quad(sprite_vertex out[SPRITE_QUAD_VERTICES], int32_t x, int32_t y, int32_t w, int32_t h);

/* Copies height rows of row bytes: from rgba, stride bytes apart, to out, pitch bytes apart. With equal strides it is one
 * copy, so the bytes between two rows go too; otherwise out's are not written. The PS3's memcpy is quick only when both
 * addresses, and the strides if they differ, are multiples of 8. The stride of a window of an odd width is not (048): its
 * frame is right, but every second row is copied byte by byte. */
void picture_copy(uint8_t *out, uint32_t pitch, const uint8_t *rgba, uint32_t stride, uint32_t row, uint32_t height);

/* The largest window the runtime makes is 1920x1080 (048): the bytes of a texture that holds any window's frame. */
#define PICTURE_WINDOW_BYTES (1920u * 4 * 1080)

/* How a window that is not 16:9 fills the screen (048): stretched to all of it, or in its own shape with black bars. This is
 * the one place where the default is chosen. Stretching is what libnx's source says a Switch does (its window's scaling mode
 * is "fit to layer"); nobody has seen it on a Switch. */
#ifdef SDLRENDER_KEEP_SHAPE
#define PICTURE_KEEP_SHAPE 1
#else
#define PICTURE_KEEP_SHAPE 0
#endif

/* All that frame.c needs to show a window's frame: the texture's size and pitch, whether it is sampled linearly or takes the
 * nearest texel, and the box it covers on the 1280x720 virtual screen. */
typedef struct {
  uint32_t width, height, pitch;
  int linear;
  int32_t x, y, w, h;
} picture_view;

/* The view of a window of width x height (1 to 1920 by 1 to 1080) on a video mode of screen_w x screen_h pixels. Kept shapes
 * are rounded down, to at least 1, and centred. The nearest texel is taken when each texel covers a whole number of the
 * screen's pixels both ways; otherwise some would be wider than others, so the sampling is linear. */
picture_view picture_window(uint32_t width, uint32_t height, uint32_t screen_w, uint32_t screen_h, int keep_shape);

/* The 1280x720 picture that p stands for, R, G, B, A bytes, rows of 5120: what the software renderer would have drawn. For
 * the test builds' hashes. */
void picture_compose(uint8_t *out, const rt_sdl_picture *p);

#endif
