/* Drawing Switch Hello's text console with the RSX (apps/nxhello, ticket 025; PS3 only). */
#ifndef NXHELLO_DRAW_H
#define NXHELLO_DRAW_H

#include "console.h"

/* The console's screen: a fixed 1280x720 virtual screen, 80x45 cells of 16x16 pixels, mapped by the sprite shader
 * to the video mode's whole screen. */
#define DRAW_SCREEN_W 1280
#define DRAW_SCREEN_H 720
#define DRAW_SCALE 2 /* the 8x8 font at scale 2: 16x16 pixels per cell */
#define DRAW_BUFFERS 2 /* vertex buffers used in turn, one per colour buffer */

/* Loads the sprite programs, uploads the font atlas to RSX memory once and makes DRAW_BUFFERS vertex buffers of
 * 80 * 45 glyphs. Call after video_init. Returns 0, or -1 after printing "nxhello: error <what>". */
int draw_init(void);

/* Queues one frame: lays out the console's grid into vertex buffer `buffer` (0 to DRAW_BUFFERS - 1, which the RSX
 * finished reading DRAW_BUFFERS frames ago), clears the screen to black and draws the text in white. The caller
 * then calls video_flip. */
void draw_console(const console *c, int buffer);

#endif
