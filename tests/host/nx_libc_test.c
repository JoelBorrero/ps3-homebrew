/* Host test for ticket 051's four C calls of a libnx program (translator/runtime/libc.c; docs/translator.md, "Maths and C
 * calls (051)"): __errno, __assert_func, strcspn and srand. The wrappers run inside a hand-made guest program started
 * through rt_start, as in files_test.c. The expected values come from the rules in the docs; those of rand after srand from
 * newlib's recurrence, worked out in Python. The calls that must stop (exit 3) run in a child process, whose stdout and stderr
 * go into one pipe, so their order is checked too. tests/big-endian/nx_libc_test.c runs the same file on a big-endian CPU.
 * Prints what it checks; exits 0 only when every check passes. */
#define _POSIX_C_SOURCE 200809L
#include "../../translator/runtime/runtime.c"

#include <sys/wait.h>

#define MAIN_ADDR UINT64_C(0x10000)
#define ONE (MAIN_ADDR + 0x100) /* guest strings */
#define TWO (MAIN_ADDR + 0x200)
#define THREE (MAIN_ADDR + 0x300)
#define NOWHERE UINT64_C(0x500)
#define GARBAGE UINT64_C(0xdeadbeef00000000) /* upper register bits the caller leaves undefined */

static int failures;
static guest_cpu *cpu;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    failures++;
}

static uint64_t text(uint64_t at, const char *s)
{
  memcpy(rt_ptr(at, strlen(s) + 1), s, strlen(s) + 1);
  return at;
}

static uint64_t call(void (*fn)(guest_cpu *, uint64_t), uint64_t a0, uint64_t a1)
{
  cpu->x[0] = a0;
  cpu->x[1] = a1;
  fn(cpu, MAIN_ADDR);
  return cpu->x[0];
}

/* Whether fn, in a child process, exits with 3 after it wrote exactly want to stdout and stderr together. */
static int stops(void (*fn)(void), const char *want)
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
    dup2(fds[1], 1);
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
  if (WIFEXITED(got) && WEXITSTATUS(got) == 3 && !strcmp(said, want))
    return 1;
  printf("     status 0x%x, said: %s\n", (unsigned)got, said);
  return 0;
}

/* ---- __assert_func */

static void failed_assert(uint64_t file, uint64_t function, uint64_t what)
{
  printf("printed before\n"); /* waits in stdout's buffer */
  cpu->x[0] = file;
  cpu->x[1] = GARBAGE | 1234;
  cpu->x[2] = function;
  cpu->x[3] = what;
  rt_c_assert_func(cpu, MAIN_ADDR + 0x40);
}
static void assert_in_function(void) { failed_assert(text(ONE, "a%s.c"), text(TWO, "play"), text(THREE, "n < 4 && \"why\"")); }
static void assert_alone(void) { failed_assert(text(ONE, "a%s.c"), 0, text(THREE, "n < 4")); }
static void assert_bad_file(void) { failed_assert(NOWHERE, 0, text(THREE, "n < 4")); }
static void assert_bad_function(void) { failed_assert(text(ONE, "a.c"), NOWHERE, text(THREE, "n < 4")); }
static void assert_bad_text(void) { failed_assert(text(ONE, "a.c"), 0, NOWHERE); }

static void check_assert(void)
{
  expect(stops(assert_in_function, "printed before\n"
                                   "assertion \"n < 4 && \"why\"\" failed: file \"a%s.c\", line 1234, function: play\n"),
         "__assert_func: newlib's message with the function, after stdout, and exit 3");
  expect(stops(assert_alone, "printed before\nassertion \"n < 4\" failed: file \"a%s.c\", line 1234\n"),
         "__assert_func: without a function");
  static const char bad[] = "recomp: bad guest address 0x500 at 0x10040\nprinted before\n";
  expect(stops(assert_bad_file, bad), "__assert_func: a bad file name stops");
  expect(stops(assert_bad_function, bad), "__assert_func: a bad function name stops");
  expect(stops(assert_bad_text, bad), "__assert_func: a bad text stops");
}

/* ---- strcspn */

static uint64_t span(const char *s, const char *reject) { return call(rt_c_strcspn, text(ONE, s), text(TWO, reject)); }

static void span_bad_string(void) { call(rt_c_strcspn, NOWHERE, text(TWO, "a")); }
static void span_bad_reject(void) { call(rt_c_strcspn, text(ONE, "a"), NOWHERE); }

static void check_strcspn(void)
{
  static const char bad[] = "recomp: bad guest address 0x500 at 0x10000\n";
  expect(stops(span_bad_string, bad), "strcspn: a bad string stops");
  expect(stops(span_bad_reject, bad), "strcspn: a bad second string stops");
  expect(span("", "abc") == 0, "strcspn: an empty string");
  expect(span("hello", "") == 5, "strcspn: nothing to look for");
  expect(span("", "") == 0, "strcspn: both empty");
  expect(span("hello", "xyz") == 5, "strcspn: no match");
  expect(span("hello", "xh") == 0, "strcspn: the first character");
  expect(span("hello", "ox") == 4, "strcspn: the last character");
  expect(span("a.b/c", "/.") == 1, "strcspn: the first of two matches");
  expect(span("ab\xe9 c", "\xe9") == 2, "strcspn: a byte above 0x7f");
}

/* ---- srand */

static void check_srand(void)
{
  static const struct {
    uint32_t seed, want[4];
  } cases[] = {
      {0x0u, {0u, 1481765933u, 1085377743u, 1270216262u}},
      {0x1u, {1481765933u, 1085377743u, 1270216262u, 1191391529u}},
      {0x80000000u, {642432918u, 1494862625u, 969154889u, 351229262u}},
      {0xffffffffu, {1950583551u, 1904347508u, 668093517u, 1658550643u}},
  };
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    int ok = 1;
    call(rt_c_srand, GARBAGE | cases[i].seed, 0);
    for (unsigned j = 0; j < 4; j++)
      ok &= call(rt_c_rand, 0, 0) == cases[i].want[j];
    printf("%s srand(0x%x): the first four of rand\n", ok ? "ok  " : "FAIL", (unsigned)cases[i].seed);
    failures += !ok;
  }
}

/* ---- __errno */

static void check_errno(void)
{
  const uint64_t word = call(rt_c_errno, 0, 0);
  g_st32(word, 0, 0);
  expect(call(rt_c_fopen, text(ONE, "none"), text(TWO, "r")) == 0, "fopen of a file that is not there gives NULL");
  expect(g_ld32(call(rt_c_errno, 0, 0), 0) == 2, "__errno: ENOENT then");
  g_st32(word, 77, 0);
  const uint64_t f = call(rt_c_fopen, text(ONE, "new"), text(TWO, "w"));
  expect(f && g_ld32(call(rt_c_errno, 0, 0), 0) == 77, "__errno: a program's own value stays after an fopen that works");
  call(rt_c_fclose, f, 0);
}

static void guest_main(guest_cpu *c)
{
  cpu = c;
  check_errno();
  check_assert();
  check_strcspn();
  check_srand();
  cpu->x[0] = (uint64_t)(failures != 0);
  cpu->pc = RT_RET_MAIN;
}

static const unsigned char segment_bytes[0x1000];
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
