/* Sprite vertices, quads, the font atlas and text layout (engine/src/sprite.c). Portable C11.
 * Byte order: vertices are floats and atlas texels are uint32_t values 0xAARRGGBB, both written in the machine's
 * own order. On the PS3 that is big-endian, the order the RSX reads, so nothing is swapped. */
#ifndef ENGINE_SPRITE_H
#define ENGINE_SPRITE_H

#include <stdint.h>

/* One vertex: position x, y in pixels (origin at the top-left of the screen, y down), texture coordinates u, v from
 * 0 to 1, and colour r, g, b, a from 0 to 1. 32 bytes, the stride. */
typedef struct {
  float x, y, u, v, r, g, b, a;
} sprite_vertex;

#define SPRITE_QUAD_VERTICES 6

/* Writes a w by h quad at (x, y) with texture coordinates (u0, v0) at its top-left and (u1, v1) at its
 * bottom-right, all vertices coloured rgba (white when rgba is NULL): two triangles, (top-left, bottom-left,
 * top-right) and (top-right, bottom-left, bottom-right). Returns 6, or -1 writing nothing when out is NULL or
 * max < 6. */
int sprite_quad(sprite_vertex *out, int max, float x, float y, float w, float h, float u0, float v0, float u1,
                float v1, const float rgba[4]);

/* The font atlas: 16 columns by 6 rows of 8x8 cells, 128x48 texels. Character c sits in cell i = c - 32, column
 * i % 16, row i / 16. */
#define FONT_ATLAS_WIDTH 128
#define FONT_ATLAS_HEIGHT 48
#define FONT_ATLAS_COLUMNS 16

/* Writes 128 * 48 texels, row-major: 0xFFFFFFFF where a glyph pixel is set, 0x00FFFFFF elsewhere. */
void font_atlas_fill(uint32_t *texels);

/* Lays out the text s from the pen position (x, y): one quad per character, 8 * scale pixels square, its texture
 * coordinates the character's atlas cell. The pen moves right 8 * scale per character; a space moves the pen and
 * writes nothing; '\n' returns the pen to x and moves it down 10 * scale; any other byte outside 32 to 126 is drawn
 * as '?'. Returns the number of vertices written (0 for an empty string), or -1 writing nothing when out or s is
 * NULL, scale < 1, or the text needs more than max vertices. */
int text_layout(sprite_vertex *out, int max, const char *s, float x, float y, int scale, const float rgba[4]);

#endif
