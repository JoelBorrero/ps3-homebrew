/* Sprite quads, the font atlas and text layout; see engine/include/engine/sprite.h. Portable C11.
 * Byte order: everything is written in the machine's own order (floats and 0xAARRGGBB texels); on the PS3 that is
 * the RSX's big-endian order. */
#include "engine/sprite.h"

#include <stddef.h>

#include "engine/font8x8.h"

#define TEXEL_SET 0xFFFFFFFFu   /* opaque white */
#define TEXEL_CLEAR 0x00FFFFFFu /* transparent white */

static void put_vertex(sprite_vertex *v, float x, float y, float u, float t, const float rgba[4]) {
  static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
  if (rgba == NULL) rgba = white;
  v->x = x;
  v->y = y;
  v->u = u;
  v->v = t;
  v->r = rgba[0];
  v->g = rgba[1];
  v->b = rgba[2];
  v->a = rgba[3];
}

int sprite_quad(sprite_vertex *out, int max, float x, float y, float w, float h, float u0, float v0, float u1,
                float v1, const float rgba[4]) {
  if (out == NULL || max < SPRITE_QUAD_VERTICES) return -1;
  const float x1 = x + w, y1 = y + h;
  put_vertex(&out[0], x, y, u0, v0, rgba);   /* top-left */
  put_vertex(&out[1], x, y1, u0, v1, rgba);  /* bottom-left */
  put_vertex(&out[2], x1, y, u1, v0, rgba);  /* top-right */
  put_vertex(&out[3], x1, y, u1, v0, rgba);  /* top-right */
  put_vertex(&out[4], x, y1, u0, v1, rgba);  /* bottom-left */
  put_vertex(&out[5], x1, y1, u1, v1, rgba); /* bottom-right */
  return SPRITE_QUAD_VERTICES;
}

void font_atlas_fill(uint32_t *texels) {
  if (texels == NULL) return;
  for (int ty = 0; ty < FONT_ATLAS_HEIGHT; ty++) {
    for (int tx = 0; tx < FONT_ATLAS_WIDTH; tx++) {
      const int i = (ty / 8) * FONT_ATLAS_COLUMNS + tx / 8;
      uint32_t texel = TEXEL_CLEAR;
      if (i < FONT8X8_COUNT && (font8x8[i][ty % 8] & (0x80u >> (tx % 8)))) texel = TEXEL_SET;
      texels[ty * FONT_ATLAS_WIDTH + tx] = texel;
    }
  }
}

/* The character drawn for byte c: itself when printable, '?' otherwise. */
static int shown_char(unsigned char c) {
  return (c >= FONT8X8_FIRST && c <= FONT8X8_LAST) ? c : '?';
}

int text_layout(sprite_vertex *out, int max, const char *s, float x, float y, int scale, const float rgba[4]) {
  if (out == NULL || s == NULL || scale < 1) return -1;

  /* Count first, so nothing is written when the text does not fit. */
  long needed = 0;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    if (*p == '\n' || *p == ' ') continue;
    needed += SPRITE_QUAD_VERTICES;
  }
  if (needed > max) return -1;

  const float size = 8.0f * (float)scale;
  float pen_x = x, pen_y = y;
  int n = 0;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    if (*p == '\n') {
      pen_x = x;
      pen_y += 10.0f * (float)scale;
      continue;
    }
    if (*p != ' ') {
      const int i = shown_char(*p) - FONT8X8_FIRST;
      const int col = i % FONT_ATLAS_COLUMNS, row = i / FONT_ATLAS_COLUMNS;
      const float u0 = (float)(col * 8) / (float)FONT_ATLAS_WIDTH;
      const float v0 = (float)(row * 8) / (float)FONT_ATLAS_HEIGHT;
      const float u1 = (float)(col * 8 + 8) / (float)FONT_ATLAS_WIDTH;
      const float v1 = (float)(row * 8 + 8) / (float)FONT_ATLAS_HEIGHT;
      n += sprite_quad(out + n, max - n, pen_x, pen_y, size, size, u0, v0, u1, v1, rgba);
    }
    pen_x += size;
  }
  return n;
}
