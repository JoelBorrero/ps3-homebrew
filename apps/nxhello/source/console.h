/* The text console of Switch Hello (apps/nxhello, ticket 025): a grid of 80 columns by 45 rows, libnx's default
 * console on a 1280x720 screen, fed with the bytes the translated program writes to its stdout. Portable C11, tested
 * on the host (tests/host/nx_console_test.c); drawing is in draw.c.
 *
 * Bytes: printable ASCII (32 to 126) is written at the cursor, which then moves right; a character that arrives
 * when the cursor is past column 80 first wraps to column 1 of the next row. '\n' moves to column 1 of the next
 * row, '\r' to column 1 of this row; moving down from row 45 scrolls the grid up by one row (the new bottom row is
 * blank). ESC [ <row> ; <col> H moves the cursor (1-based; a missing or 0 number is 1; clamped to the grid). Other
 * escape sequences (ESC followed by any byte other than '[', and CSI sequences ending in any other final byte) are
 * consumed and ignored, as are other bytes below 32 and bytes from 127 up. The parser state is kept between calls,
 * so a sequence may be split across any number of console_write calls. */
#ifndef NXHELLO_CONSOLE_H
#define NXHELLO_CONSOLE_H

#include <stddef.h>

#define CONSOLE_COLS 80
#define CONSOLE_ROWS 45
#define CONSOLE_PARAMS 2 /* numbers kept from a CSI sequence; more are consumed and ignored */

typedef struct {
  /* Each row is CONSOLE_COLS characters (blank cells are spaces) and a NUL, so it can be drawn as a string. */
  char cells[CONSOLE_ROWS][CONSOLE_COLS + 1];
  int row, col;                /* the cursor, 0-based; col is CONSOLE_COLS after a character in the last column */
  int state;                   /* parser state: plain text, after ESC, or inside a CSI sequence */
  int params[CONSOLE_PARAMS];  /* the CSI numbers read so far */
  int nparams;                 /* the index of the number being read */
} console;

/* A blank grid, the cursor at row 1, column 1. */
void console_init(console *c);

/* Feeds len bytes to the console. */
void console_write(console *c, const void *bytes, size_t len);

/* Row r (0-based) as a NUL-terminated string of CONSOLE_COLS characters. */
const char *console_row(const console *c, int r);

#endif
