/* Host test for ticket 041's files (translator/runtime/files.c, and the wrappers of libc.c and sdl.c that write to them):
 * newlib's fopen family, SDL's streams over the same files, what is saved and when. No C library of the Switch's is
 * involved: as in sdl_files_test.c the wrappers run inside a hand-made guest program started through rt_start, and every
 * expected value was worked out by hand from the rules in docs/translator.md, "Files (041)". The files are kept by files.c's
 * own hooks, in host memory; a save fails here when the hook's malloc does. The calls that must stop (exit 3) run in a child
 * process, and what they write to stderr is checked too. tests/big-endian/files_test.c runs the same file on a big-endian
 * CPU. Prints what it checks; exits 0 only when every check passes. */
#define _POSIX_C_SOURCE 200809L
#define RT_SDL_HOST_FILES
#include <stdlib.h>
/* The runtime's malloc and realloc: the next ones fail while these are not 0. */
static int malloc_fails, realloc_fails;
static void *test_malloc(size_t n)
{
  return malloc_fails && malloc_fails-- ? NULL : malloc(n);
}
static void *test_realloc(void *p, size_t n)
{
  return realloc_fails && realloc_fails-- ? NULL : realloc(p, n);
}
#define malloc test_malloc
#define realloc test_realloc
#include "../../translator/runtime/runtime.c"
#undef malloc
#undef realloc

#include <sys/wait.h>

#define MAIN_ADDR UINT64_C(0x10000)
#define MODE (MAIN_ADDR + 0x80) /* guest strings */
#define TEXT (MAIN_ADDR + 0x100)
#define PATH (MAIN_ADDR + 0x400)
#define OUT (MAIN_ADDR + 0x1000) /* what is read */
#define OUT_SIZE 0x200
#define GARBAGE UINT64_C(0xdeadbeef00000000) /* upper register bits the caller leaves undefined */
#define MINUS_1 UINT64_C(0xffffffff)         /* the int -1 */
#define MIB (UINT64_C(1) << 20)

static int failures;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    failures++;
}

static void expect_for(int ok, const char *who, const char *what)
{
  printf("%s %s: %s\n", ok ? "ok  " : "FAIL", who, what);
  if (!ok)
    failures++;
}

/* The program's romfs:/ has one file. */
int rt_sdl_host_file(const char *path, uint8_t **data, uint32_t *size)
{
  if (strcmp(path, "d/r") != 0)
    return 0;
  *data = malloc(5);
  if (!*data)
    return -1;
  memcpy(*data, "romfs", 5);
  *size = 5;
  return 1;
}

/* ---- Short names for the calls. ints go with garbage above their type's bits. */

typedef void wrapper(guest_cpu *, uint64_t);
static guest_cpu *cpu;

static uint64_t call(wrapper *fn, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3)
{
  cpu->x[0] = a0;
  cpu->x[1] = a1;
  cpu->x[2] = a2;
  cpu->x[3] = a3;
  fn(cpu, MAIN_ADDR);
  return cpu->x[0];
}

static uint64_t arg(int64_t v)
{
  return GARBAGE | (uint32_t)v;
}

static uint64_t text(uint64_t at, const char *s)
{
  memcpy(rt_ptr(at, strlen(s) + 1), s, strlen(s) + 1);
  return at;
}

static uint64_t f_open(const char *path, const char *mode)
{
  return call(rt_c_fopen, text(PATH, path), text(MODE, mode), 0, 0);
}
static uint64_t f_close(uint64_t f) { return call(rt_c_fclose, f, 0, 0, 0); }
static uint64_t f_flush(uint64_t f) { return call(rt_c_fflush, f, 0, 0, 0); }
static uint64_t f_getc(uint64_t f) { return call(rt_c_fgetc, f, 0, 0, 0); }
static uint64_t f_putc(int c, uint64_t f) { return call(rt_c_fputc, arg(c), f, 0, 0); }
static uint64_t f_puts(const char *s, uint64_t f) { return call(rt_c_fputs, text(TEXT, s), f, 0, 0); }
static uint64_t f_printf(uint64_t f, const char *format, int64_t v)
{
  return call(rt_c_fprintf, f, text(TEXT, format), (uint64_t)v, 0);
}
static uint64_t f_write(uint64_t from, uint64_t size, uint64_t n, uint64_t f) { return call(rt_c_fwrite, from, size, n, f); }
static uint64_t f_seek(uint64_t f, int64_t offset, int whence)
{
  return call(rt_c_fseek, f, (uint64_t)offset, arg(whence), 0);
}
static uint64_t f_tell(uint64_t f) { return call(rt_c_ftell, f, 0, 0, 0); }
static uint64_t f_remove(const char *path) { return call(rt_c_remove, text(PATH, path), 0, 0, 0); }

static void clean(void)
{
  memset(rt_ptr(OUT, OUT_SIZE), '.', OUT_SIZE);
}
static uint64_t f_read(uint64_t size, uint64_t n, uint64_t f)
{
  clean();
  return call(rt_c_fread, OUT, size, n, f);
}
static uint64_t f_gets(int n, uint64_t f)
{
  clean();
  return call(rt_c_fgets, OUT, arg(n), f, 0);
}

/* Whether OUT holds these bytes, and was not written after them. */
static int out_is(const char *want, size_t n)
{
  return !memcmp(rt_ptr(OUT, n + 1), want, n) && g_ld8(OUT + n, 0) == '.';
}

/* The flags as the program's own feof and ferror see them: the two bytes. */
static int flags_are(uint64_t f, unsigned want)
{
  const uint8_t *p = rt_ptr(f + 16, 2);
  return p[0] == want && p[1] == 0;
}
#define END 0x20u
#define ERROR 0x40u

/* What is saved, past the program: files.c's own hooks. */
static int saved_bytes(const char *path, const void *want, uint32_t n)
{
  uint8_t *data = NULL;
  uint32_t size = 0;
  const int ok = rt_host_save_load(path, &data, &size) == 1 && size == n && !memcmp(data, want, n);
  free(data);
  return ok;
}
static int saved(const char *path, const char *want)
{
  return saved_bytes(path, want, (uint32_t)strlen(want));
}
static int not_saved(const char *path)
{
  uint8_t *data;
  uint32_t size;
  return rt_host_save_load(path, &data, &size) == 0;
}
static void save(const char *path, const char *bytes)
{
  if (rt_host_save_store(path, (const uint8_t *)bytes, (uint32_t)strlen(bytes)) != 0)
    failures++;
}

/* ---- Child processes */

/* Runs fn in a child process; whether it exits with this status after writing want to stderr. */
static int exits(void (*fn)(void), int status, const char *want)
{
  int fds[2], got = 0;
  char said[512];
  size_t n = 0;
  ssize_t k;
  fflush(stdout);
  if (pipe(fds))
    return 0;
  const pid_t pid = fork();
  if (pid == 0) {
    dup2(fds[1], 2);
    fn();
    _exit(0);
  }
  close(fds[1]);
  while (n < sizeof said - 1 && (k = read(fds[0], said + n, sizeof said - 1 - n)) > 0)
    n += (size_t)k;
  said[n] = 0;
  close(fds[0]);
  if (pid < 0 || waitpid(pid, &got, 0) != pid)
    return 0;
  if (WIFEXITED(got) && WEXITSTATUS(got) == status && strstr(said, want))
    return 1;
  printf("     status 0x%x, stderr: %s\n", (unsigned)got, said);
  return 0;
}

static void expect_stop(void (*fn)(void), const char *want)
{
  expect_for(exits(fn, 3, want), "stops", want);
}

/* ---- Paths */

/* Whether a path opens the file saved under this name; or none, for NULL. */
static int names(const char *path, const char *name)
{
  if (name)
    save(name, "here");
  const uint64_t f = f_open(path, "r");
  int ok = !f == !name && (!f || (f_read(1, 9, f) == 4 && out_is("here", 4)));
  if (f)
    f_close(f);
  if (name && rt_host_save_remove(name) != 0)
    ok = 0;
  return ok;
}

/* n letters, in folders of 100. */
static const char *long_path(size_t n)
{
  static char s[600];
  for (size_t i = 0; i < n; i++)
    s[i] = i % 100 == 99 ? '/' : 'a';
  s[n] = 0;
  return s;
}
static const char *long_name(size_t n)
{
  static char s[300];
  memset(s, 'n', n);
  s[n] = 0;
  return s;
}
static void path_256(void) { f_open(long_path(256), "r"); }
static void name_249(void) { f_open(long_name(249), "w"); }
static void name_new(void) { f_open("a.ps3new", "w"); }
static void name_old(void) { f_open("sdmc:/a.ps3old", "r"); }
static void folder_old(void) { f_remove("d/x.ps3old/a"); }
static void name_bare(void) { call(rt_sdl_SDL_RWFromFile, text(PATH, ".ps3new"), text(MODE, "rb"), 0, 0); }

static void paths(void)
{
  static const struct {
    const char *path, *name;
  } good[] = {{"a", "a"},           {"/a", "a"},        {"sdmc:/a", "a"},     {"sdmc:a", "a"},
              {"//a", "a"},         {"sdmc://a", "a"},  {"./a", "a"},         {"../a", "a"},
              {"/../../a", "a"},    {"d/a", "d/a"},     {"d//a", "d/a"},      {"/d///e/./a", "d/e/a"},
              {"d/../a", "a"},      {"d//../a", "a"},   {"a/", "a"},          {"a.old", "a.old"},
              {"a.ps3new.txt", "a.ps3new.txt"},         {"a.PS3NEW", "a.PS3NEW"},
              {"ps3old", "ps3old"}, {"sdmc:/b:c", "b:c"}, {"romfs", "romfs"}};
  for (size_t i = 0; i < sizeof good / sizeof good[0]; i++)
    expect_for(names(good[i].path, good[i].name), "names a file", good[i].path);
  static const char *const bad[] = {"", "/", "//", ".", "..", "d/.", "d/..", "d/../", "sdmc:", "sdmc:/", "SDMC:/a", "sd:/a",
                                    "host:a", "a:b", ":a", "/sdmc:/a", "romfs:/d/r"};
  save("a", "here");
  save("d/r", "here");
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    expect_for(names(bad[i], NULL) && !f_open(bad[i], "w") && !f_open(bad[i], "a+") && f_remove(bad[i]) == MINUS_1,
               "names none", bad[i][0] ? bad[i] : "an empty path");
  expect(names("A", NULL), "letter case counts");
  f_remove("a");
  f_remove("d/r");
  expect(names(long_path(255), long_path(255)), "a path of 255 bytes");
  expect(names(long_name(248), long_name(248)), "a name of 248 bytes");
  char longer[700];
  snprintf(longer, sizeof longer, "%s/../../../b", long_path(299));
  expect(names(longer, "b"), "a longer path whose .. leave few bytes");
  expect_stop(path_256, "fopen: a path over 255 bytes is not supported");
  expect_stop(name_249, "fopen: a name over 248 bytes is not supported");
  expect_stop(name_new, "fopen: a name that ends in .ps3new or .ps3old is not supported");
  expect_stop(name_old, "fopen: a name that ends in .ps3new or .ps3old is not supported");
  expect_stop(folder_old, "remove: a name that ends in .ps3new or .ps3old is not supported");
  expect_stop(name_bare, "SDL_RWFromFile: a name that ends in .ps3new or .ps3old is not supported");
}

/* ---- Modes */

/* Opens "abc" (there) or no file, reads one byte and writes X, closes, and says what is saved then. got is what the read
 * gives: a byte, or -1. */
static int mode_does(const char *mode, int there, int got, int writes, const char *after)
{
  rt_host_save_remove("m");
  if (there)
    save("m", "abc");
  const uint64_t f = f_open("m", mode);
  if (!f)
    return !after && (there ? saved("m", "abc") : not_saved("m"));
  int ok = after && f_getc(f) == (uint32_t)got;
  ok = ok && f_putc('X', f) == (writes ? 'X' : MINUS_1);
  ok = f_close(f) == 0 && ok;
  if (!ok || !saved("m", after)) {
    printf("     mode %s\n", mode);
    return 0;
  }
  return 1;
}

static void modes(void)
{
  expect(mode_does("r", 1, 'a', 0, "abc") && mode_does("r", 0, 0, 0, NULL), "r: reads, and gives NULL without a file");
  expect(mode_does("r+", 1, 'a', 1, "aXc") && mode_does("r+", 0, 0, 0, NULL), "r+: reads and writes, NULL without a file");
  expect(mode_does("w", 1, -1, 1, "X") && mode_does("w", 0, -1, 1, "X"), "w: writes only, from nothing");
  expect(mode_does("w+", 1, -1, 1, "X") && mode_does("w+", 0, -1, 1, "X"), "w+: from nothing");
  expect(mode_does("a", 1, -1, 1, "abcX") && mode_does("a", 0, -1, 1, "X"), "a: writes only, at the end");
  expect(mode_does("a+", 1, -1, 1, "abcX") && mode_does("a+", 0, -1, 1, "X"), "a+: starts at the end");
  expect(mode_does("rb", 1, 'a', 0, "abc") && mode_does("rb+", 1, 'a', 1, "aXc") && mode_does("r+b", 1, 'a', 1, "aXc") &&
             mode_does("wb", 1, -1, 1, "X") && mode_does("ab", 1, -1, 1, "abcX") && mode_does("wt", 1, -1, 1, "X"),
         "b anywhere, and other letters, change nothing");
  expect(mode_does("rw", 1, 'a', 0, "abc"), "rw only reads");
  expect(mode_does("wx", 1, 0, 0, NULL) && mode_does("wx", 0, -1, 1, "X") && mode_does("wbx", 1, 0, 0, NULL) &&
             mode_does("w+x", 1, 0, 0, NULL) && mode_does("ax", 1, 0, 0, NULL) && mode_does("ax", 0, -1, 1, "X"),
         "x with w or a: NULL when the file is there, which stays");
  expect(mode_does("rx", 1, 'a', 0, "abc"), "x with r changes nothing");
  expect(mode_does("", 1, 0, 0, NULL) && mode_does("b", 1, 0, 0, NULL) && mode_does("+r", 1, 0, 0, NULL) &&
             mode_does("R", 1, 0, 0, NULL),
         "another first letter gives NULL");

  uint64_t f = f_open("m", "a+");
  expect(f_tell(f) == 3 && f_seek(f, 0, 0) == 0 && f_tell(f) == 0 && f_getc(f) == 'a',
         "a+: starts at 3; reads after a seek");
  expect(f_puts("de", f) == 0 && f_tell(f) == 5 && f_seek(f, 1, 0) == 0 && f_putc('f', f) == 'f' && f_tell(f) == 6,
         "a+: every write goes to the end, and leaves the position there");
  f_close(f);
  expect(saved("m", "abcdef"), "and nothing else was changed");
}

/* ---- Reading */

static void reading(void)
{
  save("t", "ab\ncdef\n\nend");
  uint64_t f = f_open("t", "r");
  expect(f_gets(10, f) == OUT && out_is("ab\n", 4) && f_tell(f) == 3, "fgets: a line with its newline, and a 0");
  expect(f_gets(3, f) == OUT && out_is("cd", 3) && f_tell(f) == 5, "fgets: a longer line in parts");
  expect(f_gets(4, f) == OUT && out_is("ef\n", 4) && f_gets(2, f) == OUT && out_is("\n", 2), "and its end; an empty line");
  expect(f_gets(1, f) == 0 && f_gets(0, f) == 0 && f_gets(-5, f) == 0 && out_is("", 0) && f_tell(f) == 9 && flags_are(f, 0),
         "fgets: sizes below 2 give NULL and read nothing");
  expect(f_gets(4, f) == OUT && out_is("end", 4) && flags_are(f, 0), "fgets: exactly the last bytes: not the end yet");
  expect(f_gets(4, f) == 0 && out_is("", 0) && flags_are(f, END), "then NULL, the end's flag, and nothing written");
  expect(f_seek(f, -2, 2) == 0 && flags_are(f, 0) && f_gets(9, f) == OUT && out_is("nd", 3) && flags_are(f, END),
         "fgets: a last line without a newline sets the flag");
  f_close(f);

  save("t", "0123456789");
  f = f_open("t", "rb");
  expect(f_read(5, 2, f) == 2 && out_is("0123456789", 10) && flags_are(f, 0), "fread: 2 items of 5: all, not the end yet");
  expect(f_read(1, 1, f) == 0 && flags_are(f, END), "then 0 and the end's flag");
  f_seek(f, 0, 0);
  /* 3 items of 4 are 12 bytes; 10 are there: 2 items, and 2 bytes of the third. */
  expect(f_read(4, 3, f) == 2 && out_is("0123456789", 10) && f_tell(f) == 10 && flags_are(f, END),
         "fread: an item cut short is copied and not counted");
  f_seek(f, 0, 0);
  expect(f_read(0, 5, f) == 0 && f_read(5, 0, f) == 0 && f_tell(f) == 0 && flags_are(f, 0), "fread: nothing asked for");
  expect(f_getc(f) == '0' && call(rt_c_getc, f, 0, 0, 0) == '1' && f_tell(f) == 2, "fgetc and getc");
  /* The end's flag set by hand, in the middle of the file: nothing is read until it is cleared. */
  g_st16(f + 16, END, 0);
  expect(f_getc(f) == MINUS_1 && f_read(1, 3, f) == 0 && f_gets(9, f) == 0 && f_tell(f) == 2,
         "the end's flag stops every read");
  g_st16(f + 16, 0, 0); /* clearerr, which is inline */
  expect(f_getc(f) == '2', "until clearerr");
  g_st16(f + 16, END, 0);
  expect(f_seek(f, 0, 1) == 0 && flags_are(f, 0) && f_getc(f) == '3', "or a seek, to the same place too");
  f_close(f);

  save("t", "\xff\x80");
  f = f_open("t", "r");
  expect(f_getc(f) == 0xff && f_getc(f) == 0x80 && f_getc(f) == MINUS_1 && flags_are(f, END),
         "a byte 0xff is 255, not the end");
  f_close(f);

  save("t", "abc");
  f = f_open("t", "r");
  const uint64_t g = f_open("/t", "r");
  expect(f && g && f != g && f_getc(f) == 'a' && f_getc(f) == 'b' && f_getc(g) == 'a', "a file read twice: two positions");
  f_close(f);
  f_close(g);
}

/* ---- Seeking */

static void seeking(void)
{
  save("s", "0123456789");
  uint64_t f = f_open("s", "r+");
  expect(f_seek(f, 4, 0) == 0 && f_seek(f, -3, 1) == 0 && f_tell(f) == 1 && f_seek(f, -2, 2) == 0 && f_tell(f) == 8,
         "from the start, the position and the end");
  f_read(1, 9, f);
  int ok = f_seek(f, -1, 0) == MINUS_1 && f_seek(f, -11, 1) == MINUS_1 && f_seek(f, -11, 2) == MINUS_1;
  ok = ok && f_seek(f, INT64_MAX, 1) == MINUS_1 && f_seek(f, INT64_MIN, 2) == MINUS_1;
  ok = ok && f_seek(f, 0, 3) == MINUS_1 && f_seek(f, 0, -1) == MINUS_1;
  expect(ok && f_tell(f) == 10 && flags_are(f, END),
         "before the start, beyond 63 bits, another whence: -1, and nothing moves");
  expect(f_seek(f, 13, 0) == 0 && f_tell(f) == 13 && f_getc(f) == MINUS_1 && flags_are(f, END),
         "past the end: nothing there");
  expect(f_flush(f) == 0 && saved("s", "0123456789"), "and the file is no longer for it");
  expect(f_seek(f, 3, 2) == 0 && f_puts("xy", f) == 0 && f_tell(f) == 15, "a write there");
  f_close(f);
  expect(saved_bytes("s", "0123456789\0\0\0xy", 15), "fills the gap with zeros");
  f = f_open("s", "r");
  f_read(1, 99, f);
  f_putc('x', f);
  ok = flags_are(f, END | ERROR);
  call(rt_c_rewind, f, 0, 0, 0);
  expect(ok && f_tell(f) == 0 && flags_are(f, 0) && f_getc(f) == '0', "rewind: the start, without either flag");
  f_close(f);
}

/* ---- Writing */

static void writing(void)
{
  uint64_t f = f_open("w", "w");
  expect(f_puts("one\n", f) == 0 && f_putc('A' + 256, f) == 'A' && call(rt_c_putc, arg('B'), f, 0, 0) == 'B',
         "fputs gives 0; fputc and putc a byte");
  expect(f_printf(f, "%d\n", 12450) == 6 && f_printf(f, "[%5lld]", -7) == 7 && f_printf(f, "", 0) == 0,
         "fprintf gives the length");
  text(TEXT, "itemsNOT");
  expect(f_write(TEXT, 2, 2, f) == 2 && f_write(TEXT, 0, 7, f) == 7 && f_write(TEXT, 7, 0, f) == 0,
         "fwrite: the items; n for a size of 0");
  expect(f_puts("", f) == 0 && f_tell(f) == 23 && flags_are(f, 0) && not_saved("w"), "nothing is saved yet");
  expect(f_close(f) == 0 && saved("w", "one\nAB12450\n[   -7]item"), "fclose saves it all");

  save("w", "abcdef");
  f = f_open("w", "r+");
  f_read(1, 2, f);
  expect(f_puts("XY", f) == 0 && f_tell(f) == 4 && f_getc(f) == 'e',
         "a write after a read lands at the position, and so does a read");
  f_read(1, 9, f);
  expect(flags_are(f, END) && f_putc('g', f) == 'g' && flags_are(f, 0) && f_getc(f) == MINUS_1 && flags_are(f, END),
         "a write clears the end's flag");
  expect(f_printf(f, "", 0) == 0 && flags_are(f, 0), "and so does an fprintf of nothing");
  f_close(f);
  expect(saved("w", "abXYefg"), "the file grew by one");
  save("w", "abc");
  f = f_open("w", "a+");
  f_getc(f);
  expect(flags_are(f, END) && f_puts("de", f) == 0 && f_seek(f, 0, 0) == 0 && f_read(1, 9, f) == 5 && out_is("abcde", 5),
         "a+: the end, a write, a seek, and all of it is read");
  f_close(f);

  save("w", "abc");
  f = f_open("w", "w");
  int ok = f_getc(f) == MINUS_1 && flags_are(f, ERROR);
  g_st16(f + 16, 0, 0);
  ok = ok && f_read(1, 3, f) == 0 && flags_are(f, ERROR);
  g_st16(f + 16, 0, 0);
  ok = ok && f_gets(5, f) == 0 && flags_are(f, ERROR) && out_is("", 0);
  expect(ok, "reads of a file open for writing: the error value and flag");
  f_close(f);
  expect(saved("w", ""), "w alone leaves an empty file");
  save("w", "abc");
  f = f_open("w", "r");
  static const char *const what[] = {"fputc", "fputs", "fwrite", "fprintf", "an fprintf of nothing"};
  for (int i = 0; i < 5; i++) {
    g_st16(f + 16, 0, 0);
    const uint64_t got = i == 0   ? f_putc('x', f)
                         : i == 1 ? f_puts("x", f)
                         : i == 2 ? f_write(TEXT, 1, 1, f)
                         : i == 3 ? f_printf(f, "%d", 1)
                                  : f_printf(f, "", 0);
    expect_for(got == (i == 2 ? 0 : MINUS_1) && flags_are(f, ERROR), "a file open for reading", what[i]);
  }
  g_st16(f + 16, 0, 0);
  expect(f_puts("", f) == 0 && f_write(TEXT, 1, 0, f) == 0 && f_write(TEXT, 0, 3, f) == 3 && flags_are(f, 0),
         "nothing to write is no error there");
  expect(f_close(f) == 0 && saved("w", "abc"), "and it stays as it was");
}

/* ---- What is saved, and when */

static void saving(void)
{
  expect(f_close(0) == 0, "fclose(NULL) gives 0");
  save("p", "old");
  uint64_t f = f_open("p", "w"), g = f_open("q", "a");
  f_puts("new", f);
  expect(saved("p", "old") && not_saved("q"), "opening and writing save nothing");
  expect(f_flush(f) == 0 && saved("p", "new") && not_saved("q"), "fflush saves one file");
  f_puts("er", f);
  expect(f_flush(0) == 0 && saved("p", "newer") && saved("q", ""), "fflush(NULL) saves all, also one that a only created");
  rt_host_save_remove("p");
  rt_host_save_remove("q");
  expect(f_flush(0) == 0 && f_close(f) == 0 && f_close(g) == 0 && not_saved("p") && not_saved("q"),
         "unchanged files are not saved again");
  save("p", "old");
  f = f_open("p", "r+");
  rt_host_save_remove("p");
  f_seek(f, 9, 0);
  expect(f_close(f) == 0 && not_saved("p"), "nor one that was only read and moved");

  /* The hook's malloc fails: so does the save. */
  save("p", "old");
  f = f_open("p", "w");
  f_puts("new", f);
  malloc_fails = 1;
  expect(f_flush(f) == MINUS_1 && flags_are(f, ERROR) && saved("p", "old"), "a failed fflush: -1, the flag, the old file");
  expect(f_printf(f, "%d", 7) == MINUS_1 && saved("p", "old"), "fprintf gives -1 while the error flag is set");
  expect(f_flush(f) == 0 && saved("p", "new7"), "and it is written: the next fflush tries again");
  g_st16(f + 16, 0, 0);
  expect(f_seek(f, 3, 0) == 0 && f_puts("er", f) == 0 && f_close(f) == 0 && saved("p", "newer"),
         "the program goes on, and fclose saves it");
  f = f_open("p", "r+");
  f_puts("NEW", f);
  malloc_fails = 1;
  expect(f_flush(f) == MINUS_1 && f_close(f) == 0 && saved("p", "NEWer"), "after a failed fflush fclose tries again");
  save("p", "newer");
  f = f_open("p", "w");
  malloc_fails = 1;
  expect(f_close(f) == MINUS_1 && saved("p", "newer"), "a failed fclose: -1, the old file");
  f = f_open("p", "w");
  g = f_open("q", "w");
  malloc_fails = 1;
  expect(f_flush(0) == MINUS_1 && saved("p", "newer") && saved("q", ""),
         "fflush(NULL): -1 if one fails; the others are saved");
  f_close(f);
  f_close(g);

  expect(f_remove("sdmc:/p") == 0 && not_saved("p") && f_remove("p") == MINUS_1, "remove: 0, then -1");
  f_remove("q");

  /* 64 MiB at most, all or nothing */
  f = f_open("p", "w");
  f_seek(f, 64 * MIB - 1, 0);
  text(TEXT, "xy");
  expect(f_write(TEXT, 1, 2, f) == 0 && flags_are(f, ERROR) && f_tell(f) == 64 * MIB - 1,
         "a write past 64 MiB writes nothing");
  g_st16(f + 16, 0, 0);
  expect(f_printf(f, "%d", 12) == MINUS_1 && flags_are(f, ERROR) && f_tell(f) == 64 * MIB - 1, "an fprintf neither");
  f_seek(f, 0, 2);
  expect(f_tell(f) == 0, "the file is still empty");
  f_seek(f, 64 * MIB - 1, 0);
  g_st16(f + 16, 0, 0);
  expect(f_putc('x', f) == 'x' && f_tell(f) == 64 * MIB && flags_are(f, 0), "64 MiB fit");
  expect(f_putc('x', f) == MINUS_1 && f_puts("x", f) == MINUS_1 && flags_are(f, ERROR), "and not a byte more");
  f_seek(f, INT64_MAX, 0);
  expect(f_putc('x', f) == MINUS_1, "nor far away");
  malloc_fails = 1;
  f_close(f);
  f = f_open("p", "w");
  f_puts("abc", f); /* in a first block of 4 KiB */
  f_seek(f, 5000, 0);
  realloc_fails = 2;
  expect(f_putc('x', f) == MINUS_1 && flags_are(f, ERROR) && f_tell(f) == 5000,
         "without host memory a write writes nothing");
  realloc_fails = 1;
  expect(f_putc('x', f) == 'x', "it asks for less before it gives up");
  f_close(f);
  uint8_t *data = NULL;
  uint32_t size = 0;
  rt_host_save_load("p", &data, &size);
  expect(size == 5001 && data && data[2] == 'c' && !data[3] && !data[4999] && data[5000] == 'x', "and the rest is there");
  free(data);

  /* A closed FILE's block is used again, but not at once. */
  uint64_t first = f_open("p", "r"), top = 0;
  f_close(first);
  int early = 0;
  for (int i = 1; i <= 300; i++) {
    f = f_open("p", "r");
    early += f == first && i <= 64;
    f_close(f);
    if (i == 100)
      top = c_heap_top;
  }
  expect(!early && top == c_heap_top, "300 files opened and closed: a closed FILE rests for 64, and the heap stays");
}

/* ---- stdin, stdout and stderr, and wrong streams */

static uint64_t reent, open_file, closed_file;
static void read_stdin(void) { f_gets(5, g_ld64(reent + 8, 0)); }
static void print_stdin(void) { f_puts("x", g_ld64(reent + 8, 0)); }
static void close_stdout(void) { f_close(g_ld64(reent + 16, 0)); }
static void close_stderr(void) { f_close(g_ld64(reent + 24, 0)); }
static void seek_stdout(void) { f_seek(g_ld64(reent + 16, 0), 0, 0); }
static void close_twice(void) { f_close(closed_file); }
static void print_closed(void) { f_printf(closed_file, "x", 0); }
static void read_inside(void) { f_getc(open_file + 16); }
static void read_null(void) { f_getc(0); }
static void flush_other(void) { f_flush(OUT); }
static void err_line(void)
{
  f_printf(g_ld64(reent + 24, 0), "to stderr %d\n", 5);
  _exit(3);
}

static void streams(void)
{
  reent = call(rt_c_getreent, 0, 0, 0, 0);
  expect(reent && call(rt_c_getreent, 0, 0, 0, 0) == reent, "__getreent gives one block");
  const uint64_t out = g_ld64(reent + 16, 0);
  int ok = f_printf(out, "through __getreent: %d\n", 41) == 23;
  ok = f_puts("fputs\n", out) == 1 && f_putc('\n', out) == '\n' && f_flush(out) == 0 && ok;
  expect(ok && flags_are(out, 0), "its stdout prints");
  expect(exits(err_line, 3, "to stderr 5\n"), "its stderr prints");
  save("c", "abc");
  closed_file = f_open("c", "r");
  open_file = f_open("c", "r");
  f_close(closed_file);
  expect_stop(read_stdin, "recomp: unsupported stream 0x");
  expect_stop(print_stdin, "recomp: unsupported stream 0x");
  expect_stop(close_twice, "recomp: unsupported stream 0x");
  expect_stop(print_closed, "recomp: unsupported stream 0x");
  expect_stop(read_inside, "recomp: unsupported stream 0x");
  expect_stop(read_null, "recomp: unsupported stream 0x0 at 0x10000");
  expect_stop(flush_other, "recomp: unsupported stream 0x11000 at 0x10000");
  expect_stop(close_stdout, "recomp: fclose: stdout or stderr is not supported");
  expect_stop(close_stderr, "recomp: fclose: stdout or stderr is not supported");
  expect_stop(seek_stdout, "recomp: fseek: stdout or stderr is not supported");
  f_close(open_file);
}

/* ---- One file, open twice */

static void write_twice(void) { f_open("o", "w"); f_open("/o", "a"); }
static void write_read(void) { f_open("o", "w"); f_open("sdmc:/o", "r"); }
static void read_write(void) { f_open("o", "r"); f_open("d/../o", "r+"); }
static void read_sdl(void) { f_open("o", "w"); call(rt_sdl_SDL_RWFromFile, text(PATH, "o"), text(MODE, "rb"), 0, 0); }
static void remove_open(void) { f_open("o", "r"); f_remove("/o"); }
static void unreadable(void) { malloc_fails = 2; f_open("o", "r"); } /* the path's memory comes from calloc */

static void open_twice(void)
{
  save("o", "abc");
  expect_stop(write_twice, "recomp: fopen: o is open already");
  expect_stop(write_read, "recomp: fopen: o is open already");
  expect_stop(read_write, "recomp: fopen: o is open already");
  expect_stop(read_sdl, "recomp: SDL_RWFromFile: o is open already");
  expect_stop(remove_open, "recomp: remove: o is open");
  expect_stop(unreadable, "recomp: fopen: o cannot be read, is over 64 MiB or does not fit in memory");
}

/* ---- romfs:/ and SDL's streams */

static uint64_t rw_open(const char *path, const char *mode)
{
  return call(rt_sdl_SDL_RWFromFile, text(PATH, path), text(MODE, mode), 0, 0);
}
static uint64_t rw_write(uint64_t rw, const char *s, uint64_t size, uint64_t n)
{
  return call(rt_sdl_SDL_RWwrite, rw, text(TEXT, s), size, n);
}
static uint64_t rw_read(uint64_t rw, uint64_t size, uint64_t n)
{
  clean();
  return call(rt_sdl_SDL_RWread, rw, OUT, size, n);
}
static uint64_t rw_seek(uint64_t rw, int64_t offset, int whence)
{
  return call(rt_sdl_SDL_RWseek, rw, (uint64_t)offset, arg(whence), 0);
}
static uint64_t rw_size(uint64_t rw) { return call(rt_sdl_SDL_RWsize, rw, 0, 0, 0); }
static uint64_t rw_close(uint64_t rw) { return call(rt_sdl_SDL_RWclose, rw, 0, 0, 0); }

static void romfs_and_sdl(void)
{
  int ok = !f_open("romfs:/d/r", "r");
  call(rt_nx_romfsMountSelf, text(PATH, "romfs"), 0, 0, 0);
  save("d/r", "saved");
  uint64_t f = f_open("romfs:/d/r", "r"), g = f_open("d/r", "r+");
  expect(ok && f_read(1, 9, f) == 5 && out_is("romfs", 5) && flags_are(f, END) && f_read(1, 9, g) == 5 && out_is("saved", 5),
         "romfs:/ opens with fopen while it is mounted, apart from the save folder");
  expect(!f_open("romfs:/d/r", "w") && !f_open("romfs:/d/r", "r+") && !f_open("romfs:/d/r", "a") &&
         !f_open("romfs:/none", "r"),
         "not for writing");
  expect(f_putc('x', f) == MINUS_1 && f_close(f) == 0 && f_close(g) == 0, "and is not saved");
  call(rt_nx_romfsUnmount, text(PATH, "romfs"), 0, 0, 0);
  f_remove("d/r");

  uint64_t rw = rw_open("sdmc:/dir/f", "wb");
  expect(rw && rw_write(rw, "abcdef", 2, 3) == 3 && rw_size(rw) == 6 && rw_write(rw, "", 0, 7) == 7 &&
         rw_write(rw, "", 7, 0) == 0,
         "SDL: writes whole items; a size of 0 gives the number");
  expect(rw_write(rw, "", UINT64_C(1) << 33, UINT64_C(1) << 31) == 0, "a product beyond 64 bits writes nothing");
  expect(rw_seek(rw, 2, 2) == 8 && rw_size(rw) == 6 && rw_write(rw, "g", 1, 1) == 1 && rw_size(rw) == 9 &&
         rw_seek(rw, 0, 1) == 9 &&
             rw_seek(rw, -10, 1) == UINT64_MAX && rw_seek(rw, 0, 3) == UINT64_MAX,
         "a seek past the end, then a write");
  rw_seek(rw, 0, 0);
  expect(rw_read(rw, 1, 1) == 0 && call(rt_sdl_SDL_ReadU8, rw, 0, 0, 0) == 0 && rw_seek(rw, 0, 1) == 0,
         "nothing is read from a file open for writing");
  expect(not_saved("dir/f") && rw_close(rw) == 0 && saved_bytes("dir/f", "abcdef\0\0g", 9), "SDL_RWclose saves it");
  rw = rw_open("/dir/f", "r+b");
  expect(rw_read(rw, 1, 2) == 2 && out_is("ab", 2) && rw_write(rw, "XY", 1, 2) == 2 && rw_read(rw, 2, 9) == 2 &&
         rw_seek(rw, 0, 1) == 9,
         "r+: reads and writes");
  malloc_fails = 1;
  expect(rw_close(rw) == MINUS_1 && saved_bytes("dir/f", "abcdef\0\0g", 9), "a failed save: SDL_RWclose gives -1");
  rw = rw_open("dir/f", "ab");
  expect(rw_seek(rw, 0, 0) == 0 && rw_write(rw, "h", 1, 1) == 1 && rw_seek(rw, 0, 1) == 10 && rw_close(rw) == 0,
         "a: at the end");
  uint64_t size = 0, block = call(rt_sdl_SDL_LoadFile, text(PATH, "dir/f"), OUT, 0, 0);
  size = g_ld64(OUT, 0);
  expect(block && size == 10 && !memcmp(rt_ptr(block, 11), "abcdef\0\0gh", 11), "SDL_LoadFile reads it");
  rw = rw_open("dir/f", "rb");
  expect(rw_write(rw, "x", 1, 1) == 0 && rw_write(rw, "", 0, 7) == 0 && rw_close(rw) == 0,
         "nothing is written to one open for reading");
  expect(!rw_open("dir/f", "wx") && !rw_open("none", "r+") && !rw_open("d:/f", "w"), "NULL as fopen gives it");
  f = f_open("dir/f", "r");
  expect(f_getc(f) == 'a' && f_close(f) == 0 && f_remove("dir/f") == 0, "the same files as fopen's");
}

/* ---- The end of the program */

static void say_end(void)
{
  fprintf(stderr, "%s", saved("end", "unsaved so far") ? "all saved" : saved("end", "old") ? "old kept" : "wrong");
}
static void leave_open(void)
{
  save("end", "old");
  const uint64_t f = f_open("end", "w");
  f_puts("unsaved so far", f);
}
static void end_exit(void) { atexit(say_end); leave_open(); call((wrapper *)rt_c_exit, arg(7), 0, 0, 0); }
static void end_error(void) { atexit(say_end); leave_open(); f_getc(0); }
static void end_fails(void) { atexit(say_end); leave_open(); malloc_fails = 1; call((wrapper *)rt_c_exit, arg(7), 0, 0, 0); }

/* The last check: main returns with a file open. */
static void after_main(void)
{
  expect(saved("end", "unsaved so far"), "a return from main saves the file left open");
  fflush(stdout);
  _exit(failures != 0);
}

static void guest_main(guest_cpu *c)
{
  cpu = c;
  paths();
  modes();
  reading();
  seeking();
  writing();
  saving();
  streams();
  open_twice();
  romfs_and_sdl();
  expect(!c_files, "no file is left open");
  expect(exits(end_exit, 7, "all saved"), "exit saves a file left open");
  expect(exits(end_error, 3, "old kept"), "a stop with an error does not");
  expect(exits(end_fails, 7, "old kept"), "a save that fails at the end changes nothing, the status neither");
  atexit(after_main);
  leave_open();
  cpu->x[0] = (uint64_t)failures;
  cpu->pc = RT_RET_MAIN;
}

static const unsigned char segment_bytes[0x2000];
static const rt_segment segments[] = {{MAIN_ADDR, sizeof segment_bytes, sizeof segment_bytes, segment_bytes, 5}};
static const rt_chunk chunks[] = {{MAIN_ADDR, MAIN_ADDR + 4, guest_main}};
static const rt_program program = {segments, 1, NULL, 0, segment_bytes, chunks, 1, MAIN_ADDR, 0, 0};

int main(void)
{
  static guest_cpu state;
  printf("the guest program:\n");
  fflush(stdout);
  rt_start(&state, &program);
}
