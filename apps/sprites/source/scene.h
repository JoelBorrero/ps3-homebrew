/* The fixed scene of Sprites and Text: the 16x16 tile texture and the vertices of the 4 tiles and the text, all in
 * pixels inside a 640x400 box. tools/sprites-reference.py repeats these numbers to draw the expected picture.
 * Byte order: texels are uint32_t 0xAARRGGBB and vertices floats, in the PPU's big-endian order, the RSX's. */
#ifndef SPRITES_SCENE_H
#define SPRITES_SCENE_H

#include <stdint.h>

#include "engine/sprite.h"

#define SCENE_BOX_W 640
#define SCENE_BOX_H 400
#define SCENE_BACKGROUND 0xff102040u /* dark blue, as in Hello PS3 and First Triangle */
#define SCENE_TILE_SIZE 16           /* texels square */
#define SCENE_MAX_VERTICES 1024

/* Vertex ranges of a built scene: the tiles (drawn with the tile texture), then the text (drawn with the atlas). */
typedef struct {
  int tile_first, tile_count;
  int text_first, text_count;
} scene_ranges;

/* Writes the 16 * 16 opaque tile texels, row-major: a white border ring, a near-black middle square (texels 6 to 9)
 * and four coloured quadrants. */
void scene_tile_fill(uint32_t *texels);

/* Writes the scene's vertices for a box whose top-left is (ox, oy): the 4 tiles first, then the text. Returns the
 * number of vertices written and fills *ranges, or -1 when they do not fit in max. */
int scene_build(sprite_vertex *out, int max, int ox, int oy, scene_ranges *ranges);

#endif
