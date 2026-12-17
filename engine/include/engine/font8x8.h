/* The project's 8x8 bitmap font (engine/src/font8x8.c), drawn for this project.
 * Portable C11. Byte order: plain bytes, the same on every machine. */
#ifndef ENGINE_FONT8X8_H
#define ENGINE_FONT8X8_H

#include <stdint.h>

#define FONT8X8_FIRST 32 /* space */
#define FONT8X8_LAST 126 /* tilde */
#define FONT8X8_COUNT 95

/* font8x8[c - 32][row] for ASCII c from 32 to 126: row 0 is the top, bit 7 of a row byte the leftmost pixel.
 * Space is all zero; every other glyph has at least one pixel; column 7 (bit 0) is never set. */
extern const uint8_t font8x8[FONT8X8_COUNT][8];

#endif
