/* Host test for Switch Hello's text console (apps/nxhello/source/console.c, ticket 025). The expected grids are
 * written by hand from the rules in console.h and from what 005's hello world (tests/switch/hello) prints. Prints
 * what it checks; exits 0 only when every check passes. */
#include <stdio.h>
#include <string.h>

#include "../../apps/nxhello/source/console.c"

static int failures;

static void expect(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

/* Whether row r (0-based) is text followed by spaces to column 80. */
static int row_is(const console *c, int r, const char *text) {
  const char *row = console_row(c, r);
  const size_t n = strlen(text);
  if (strlen(row) != CONSOLE_COLS || memcmp(row, text, n) != 0) return 0;
  for (size_t i = n; i < CONSOLE_COLS; i++)
    if (row[i] != ' ') return 0;
  return 1;
}

/* Whether every row other than those listed (rows[0..n)) is blank. */
static int others_blank(const console *c, const int *rows, int n) {
  for (int r = 0; r < CONSOLE_ROWS; r++) {
    int listed = 0;
    for (int i = 0; i < n; i++) listed |= rows[i] == r;
    if (!listed && !row_is(c, r, "")) return 0;
  }
  return 1;
}

/* The hello world's output up to its third frame: two lines, then the counter line at row 4 three times, with no
 * newline. */
static const char HELLO[] = "hello from libnx\npress + to exit\n"
                            "\x1b[4;1Hframe 0\x1b[4;1Hframe 1\x1b[4;1Hframe 2";

static void check_hello(const console *c, const char *how) {
  static const int rows[] = {0, 1, 3};
  char what[128];
  snprintf(what, sizeof what, "hello world (%s): row 1 'hello from libnx'", how);
  expect(row_is(c, 0, "hello from libnx"), what);
  snprintf(what, sizeof what, "hello world (%s): row 2 'press + to exit'", how);
  expect(row_is(c, 1, "press + to exit"), what);
  snprintf(what, sizeof what, "hello world (%s): row 4 'frame 2'", how);
  expect(row_is(c, 3, "frame 2"), what);
  snprintf(what, sizeof what, "hello world (%s): every other row blank", how);
  expect(others_blank(c, rows, 3), what);
  snprintf(what, sizeof what, "hello world (%s): cursor at row 4, column 8", how);
  expect(c->row == 3 && c->col == 7 && c->state == STATE_TEXT, what);
}

/* An ESC inside an unfinished CSI sequence starts a new one (review 025). */
static int check_esc_restart(void) {
  static console c;
  console_init(&c);
  console_write(&c, "ab\x1b[\x1b[4;1Hxy", 13);
  return row_is(&c, 0, "ab") && row_is(&c, 3, "xy");
}

int main(void) {
  static console c;
  const size_t n = sizeof HELLO - 1;

  /* 1. The hello world's bytes in one call, one byte at a time, and split inside ESC[4;1H. */
  console_init(&c);
  expect(c.row == 0 && c.col == 0 && others_blank(&c, NULL, 0), "init: blank grid, cursor at row 1, column 1");
  console_write(&c, HELLO, n);
  check_hello(&c, "one call");

  console_init(&c);
  for (size_t i = 0; i < n; i++) console_write(&c, HELLO + i, 1);
  check_hello(&c, "byte by byte");

  console_init(&c);
  {
    /* Split after "\x1b[4" in the first ESC[4;1H, and after "\x1b" in the second. */
    const char *first = strstr(HELLO, "\x1b[4;1H"), *second = strstr(first + 1, "\x1b[4;1H");
    const size_t a = (size_t)(first - HELLO) + 3, b = (size_t)(second - HELLO) + 1;
    console_write(&c, HELLO, a);
    console_write(&c, HELLO + a, b - a);
    console_write(&c, HELLO + b, n - b);
  }
  check_hello(&c, "split inside ESC[4;1H");

  /* 2. Wrap at column 80: the 81st character starts row 2. */
  console_init(&c);
  {
    char line[82];
    for (int i = 0; i < 80; i++) line[i] = (char)('A' + i % 26);
    line[80] = 'Z';
    line[81] = '\0';
    console_write(&c, line, 81);
    line[80] = '\0';
    expect(row_is(&c, 0, line), "wrap: row 1 holds the first 80 characters");
    expect(row_is(&c, 1, "Z"), "wrap: the 81st character is at row 2, column 1");
    expect(c.row == 1 && c.col == 1, "wrap: cursor at row 2, column 2");
    console_init(&c);
    console_write(&c, line, 80);
    expect(c.row == 0 && c.col == 80, "wrap: after exactly 80 characters the cursor waits past column 80");
    console_write(&c, "\n", 1);
    expect(c.row == 1 && c.col == 0, "wrap: a newline after 80 characters goes to row 2 (no blank row)");
  }

  /* 3. Scroll at row 45: 46 lines leave lines 2 to 46 in rows 1 to 45. */
  console_init(&c);
  {
    char line[16];
    int ok = 1;
    for (int i = 1; i <= 46; i++) {
      snprintf(line, sizeof line, "line %d\n", i);
      console_write(&c, line, strlen(line));
    }
    /* After the 46th "\n" the grid has scrolled twice: rows 1 to 44 hold lines 3 to 46, row 45 is blank. */
    for (int r = 0; r < CONSOLE_ROWS - 1; r++) {
      snprintf(line, sizeof line, "line %d", r + 3);
      ok &= row_is(&c, r, line);
    }
    expect(ok, "scroll: rows 1 to 44 hold lines 3 to 46");
    expect(row_is(&c, CONSOLE_ROWS - 1, ""), "scroll: row 45 is blank");
    expect(c.row == CONSOLE_ROWS - 1 && c.col == 0, "scroll: cursor at row 45, column 1");
    console_write(&c, "x", 1);
    expect(row_is(&c, CONSOLE_ROWS - 1, "x"), "scroll: text after the scroll goes to row 45");
  }

  /* 4. A clamped ESC[99;99H, a missing number, and ESC[0;0H. */
  console_init(&c);
  console_write(&c, "\x1b[99;99H", 8);
  expect(c.row == CONSOLE_ROWS - 1 && c.col == CONSOLE_COLS - 1, "ESC[99;99H: cursor clamped to row 45, column 80");
  console_write(&c, "*", 1);
  expect(c.cells[CONSOLE_ROWS - 1][CONSOLE_COLS - 1] == '*', "ESC[99;99H: '*' at row 45, column 80");
  console_write(&c, "\x1b[5H", 4);
  expect(c.row == 4 && c.col == 0, "ESC[5H: row 5, column 1");
  console_write(&c, "\x1b[0;0H", 6);
  expect(c.row == 0 && c.col == 0, "ESC[0;0H: row 1, column 1");

  /* 5. An ignored ESC[2J, other escapes and control bytes. */
  console_init(&c);
  console_write(&c, "ab\x1b[2Jcd", 8);
  expect(row_is(&c, 0, "abcd"), "ESC[2J: ignored, nothing cleared or drawn");
  console_write(&c, "\x1b" "7e\x01\x7f\x80" "f\rg", 9);
  expect(row_is(&c, 0, "gbcdef"), "ESC 7, control bytes and bytes from 127 up ignored; \\r goes to column 1");

  /* 6. An ESC inside an unfinished CSI sequence starts a new one. */
  expect(check_esc_restart(), "ESC inside ESC[ restarts the sequence");

  if (failures) {
    printf("%d checks failed\n", failures);
    return 1;
  }
  printf("all checks passed\n");
  return 0;
}
