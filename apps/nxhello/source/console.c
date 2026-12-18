/* The text console of Switch Hello; see console.h. Portable C11. */
#include "console.h"

#include <string.h>

#define ESC 0x1b
#define CSI_NUMBER_MAX 9999 /* larger numbers are kept at this value (they are clamped to the grid anyway) */

enum { STATE_TEXT, STATE_ESC, STATE_CSI };

static void blank_row(console *c, int r) {
  memset(c->cells[r], ' ', CONSOLE_COLS);
  c->cells[r][CONSOLE_COLS] = '\0';
}

void console_init(console *c) {
  for (int r = 0; r < CONSOLE_ROWS; r++) blank_row(c, r);
  c->row = 0;
  c->col = 0;
  c->state = STATE_TEXT;
  c->nparams = 0;
  memset(c->params, 0, sizeof c->params);
}

/* Column 1 of the next row, scrolling at the bottom. */
static void new_line(console *c) {
  c->col = 0;
  if (c->row < CONSOLE_ROWS - 1) {
    c->row++;
    return;
  }
  memmove(c->cells[0], c->cells[1], sizeof c->cells[0] * (CONSOLE_ROWS - 1));
  blank_row(c, CONSOLE_ROWS - 1);
}

static int clamp(int v, int lo, int hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

/* The final byte of a CSI sequence: only H (cursor position) does anything. */
static void csi_end(console *c, unsigned char final) {
  if (final == 'H') {
    const int row = c->params[0] ? c->params[0] : 1, col = c->params[1] ? c->params[1] : 1;
    c->row = clamp(row, 1, CONSOLE_ROWS) - 1;
    c->col = clamp(col, 1, CONSOLE_COLS) - 1;
  }
  c->state = STATE_TEXT;
}

static void put(console *c, unsigned char b) {
  switch (c->state) {
  case STATE_ESC:
    if (b == '[') {
      c->state = STATE_CSI;
      c->nparams = 0;
      memset(c->params, 0, sizeof c->params);
    } else {
      c->state = STATE_TEXT; /* a two-byte escape sequence: ignored */
    }
    return;
  case STATE_CSI:
    if (b == ESC) {
      c->state = STATE_ESC; /* an ESC starts a new sequence and drops the unfinished one */
    } else if (b == 0x18 || b == 0x1a) {
      c->state = STATE_TEXT; /* CAN and SUB abort the sequence */
    } else if (b >= '0' && b <= '9') {
      if (c->nparams < CONSOLE_PARAMS) {
        int *p = &c->params[c->nparams];
        *p = *p * 10 + (b - '0');
        if (*p > CSI_NUMBER_MAX) *p = CSI_NUMBER_MAX;
      }
    } else if (b == ';') {
      if (c->nparams < CONSOLE_PARAMS) c->nparams++;
    } else if (b >= 0x40 && b <= 0x7e) {
      csi_end(c, b);
    }
    /* Anything else inside a CSI sequence (intermediate bytes, '?', control bytes) is consumed. */
    return;
  default:
    break;
  }
  if (b == ESC) {
    c->state = STATE_ESC;
  } else if (b == '\n') {
    new_line(c);
  } else if (b == '\r') {
    c->col = 0;
  } else if (b >= 32 && b <= 126) {
    if (c->col >= CONSOLE_COLS) new_line(c);
    c->cells[c->row][c->col++] = (char)b;
  }
}

void console_write(console *c, const void *bytes, size_t len) {
  const unsigned char *p = (const unsigned char *)bytes;
  for (size_t i = 0; i < len; i++) put(c, p[i]);
}

const char *console_row(const console *c, int r) {
  return c->cells[r];
}
