/* Host test for ticket 039's SDL2 wrappers (translator/runtime/sdl.c and nx.c): romfs paths, streams, whole files,
 * memory, BMP pictures, the BGR24 and INDEX8 surfaces they give, conversions and WAV sounds. No SDL is involved. As in
 * sdl_surface_test.c, the wrappers run inside a hand-made guest program started through rt_start. The files are made
 * here, byte by byte, and every expected value was worked out by hand from the rules in docs/translator.md, "SDL2 files
 * and images (039)"; the comments give the working. The calls that must stop (exit 3) run in a child process, and what
 * they write to stderr is checked too. tests/big-endian/sdl_files_test.c runs the same file on a big-endian CPU. Prints
 * what it checks; exits 0 only when every check passes. */
#define _POSIX_C_SOURCE 200809L
#define RT_SDL_HOST_FILES
#include <stdlib.h>
/* The runtime frees through this, which counts the blocks of files the hook gave. */
static void counted_free(void *p);
#define free counted_free
#include "../../translator/runtime/runtime.c"
#undef free

#include <sys/wait.h>

#define MAIN_ADDR UINT64_C(0x10000)
#define MODE (MAIN_ADDR + 0x80)    /* guest strings */
#define PATH (MAIN_ADDR + 0x100)
#define RECT_S (MAIN_ADDR + 0x800) /* guest SDL_Rects */
#define RECT_D (MAIN_ADDR + 0x810)
#define OUT (MAIN_ADDR + 0x900)    /* out pointers and small buffers */
#define SPEC (MAIN_ADDR + 0xa00)   /* an SDL_AudioSpec, and SDL_LoadWAV_RW's other two pointers */
#define BUF (MAIN_ADDR + 0xa40)
#define LEN (MAIN_ADDR + 0xa48)
#define MEM (MAIN_ADDR + 0x1000)   /* a memory stream's bytes */
#define MEM_SIZE 0x4000
#define GARBAGE UINT64_C(0xdeadbeef00000000) /* upper register bits the caller leaves undefined */

#define ARGB 0x16362004u /* in memory B, G, R, A */
#define ABGR 0x16762004u /* R, G, B, A */
#define XRGB 0x16161804u /* B, G, R, X */
#define XBGR 0x16561804u /* R, G, B, X */
#define BGR24 0x17401803u /* B, G, R */
#define INDEX8 0x13000801u
static const uint32_t formats[4] = {ARGB, ABGR, XRGB, XBGR};
static const char *const names[6] = {"ARGB8888", "ABGR8888", "XRGB8888", "XBGR8888", "BGR24", "INDEX8"};

#define NONE 0
#define BLEND 1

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

/* ---- The host's one file: every path that is not refused before the hook gives it. */

static uint8_t file[0x4000];  /* the file being made, and its length */
static size_t file_n;
static uint32_t file_fake;    /* not 0: a file of so many zeros instead */
static int file_rc = 1;       /* the hook's answer */
static char asked[300];       /* the last path asked for */
static int asks;
static void *held[8];         /* the blocks given and not freed yet */

static int blocks_held(void)
{
  int n = 0;
  for (size_t i = 0; i < sizeof held / sizeof held[0]; i++)
    n += held[i] != NULL;
  return n;
}

static void counted_free(void *p)
{
  for (size_t i = 0; p && i < sizeof held / sizeof held[0]; i++)
    if (held[i] == p)
      held[i] = NULL;
  free(p);
}

int rt_sdl_host_file(const char *path, uint8_t **data, uint32_t *size)
{
  asks++;
  snprintf(asked, sizeof asked, "%s", path);
  if (file_rc != 1)
    return file_rc;
  *size = file_fake ? file_fake : (uint32_t)file_n;
  *data = calloc(1, (size_t)*size + 1);
  if (*data && !file_fake)
    memcpy(*data, file, file_n);
  size_t i = 0;
  while (i < sizeof held / sizeof held[0] && held[i])
    i++;
  if (!*data || i == sizeof held / sizeof held[0]) /* or 8 files whose blocks were never freed */
    return -1;
  held[i] = *data;
  return 1;
}

/* ---- Short names for the calls. ints and Uint8s go with garbage above their type's bits. */

static uint64_t win, ren;

typedef void wrapper(guest_cpu *, uint64_t);

static uint64_t call(guest_cpu *cpu, wrapper *fn, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4)
{
  cpu->x[0] = a0;
  cpu->x[1] = a1;
  cpu->x[2] = a2;
  cpu->x[3] = a3;
  cpu->x[4] = a4;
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

static uint64_t open_as(guest_cpu *cpu, const char *path, const char *mode)
{
  return call(cpu, rt_sdl_SDL_RWFromFile, text(PATH, path), text(MODE, mode), 0, 0, 0);
}

/* A stream over the file, at a position; or over a copy of it in guest memory. */
static uint64_t seek(guest_cpu *cpu, uint64_t rw, int64_t offset, int whence)
{
  return call(cpu, rt_sdl_SDL_RWseek, rw, (uint64_t)offset, arg(whence), 0, 0);
}

static uint64_t disk(guest_cpu *cpu, int64_t pos)
{
  const uint64_t rw = open_as(cpu, "romfs:/file", "rb");
  seek(cpu, rw, pos, 0);
  return rw;
}

static uint64_t memory(guest_cpu *cpu, int64_t pos)
{
  memcpy(rt_ptr(MEM, MEM_SIZE), file, file_n);
  const uint64_t rw = call(cpu, rt_sdl_SDL_RWFromConstMem, MEM, arg((int64_t)file_n), 0, 0, 0);
  seek(cpu, rw, pos, 0);
  return rw;
}

static uint64_t tell(guest_cpu *cpu, uint64_t rw)
{
  return call(cpu, rt_sdl_SDL_RWtell, rw, 0, 0, 0, 0);
}

static uint64_t take(guest_cpu *cpu, uint64_t rw, uint64_t size, uint64_t n)
{
  return call(cpu, rt_sdl_SDL_RWread, rw, OUT, size, n, 0);
}

static void shut(guest_cpu *cpu, uint64_t rw)
{
  call(cpu, rt_sdl_SDL_RWclose, rw, 0, 0, 0, 0);
}

static int bytes_are(uint64_t at, const void *want, size_t n)
{
  return memcmp(rt_ptr(at, n), want, n) == 0;
}

/* Whether a stream's handle was closed; and the open streams. */
static int closed(uint64_t rw)
{
  return sdl_find(rw)->dead;
}

static int open_streams(void)
{
  int n = 0;
  for (size_t i = 0; i < sdl_nhandles; i++)
    n += sdl_handles[i].kind == SDL_K_RWOPS && !sdl_handles[i].dead;
  return n;
}

/* Runs fn(cpu) in a child process; whether it exits with status 3 (the runtime's stop) after writing text to stderr. */
static int stops(guest_cpu *cpu, void (*fn)(guest_cpu *), const char *want)
{
  int fds[2];
  char said[512];
  size_t n = 0;
  ssize_t k;
  fflush(stdout);
  if (pipe(fds))
    return 0;
  const pid_t pid = fork();
  if (pid == 0) {
    dup2(fds[1], 2);
    fn(cpu);
    _exit(0);
  }
  close(fds[1]);
  while (n < sizeof said - 1 && (k = read(fds[0], said + n, sizeof said - 1 - n)) > 0)
    n += (size_t)k;
  said[n] = 0;
  close(fds[0]);
  int status = 0;
  if (pid < 0 || waitpid(pid, &status, 0) != pid)
    return 0;
  if (WIFEXITED(status) && WEXITSTATUS(status) == 3 && strstr(said, want))
    return 1;
  printf("     status 0x%x, stderr: %s\n", (unsigned)status, said);
  return 0;
}

static void expect_stop(guest_cpu *cpu, void (*fn)(guest_cpu *), const char *want)
{
  expect_for(stops(cpu, fn, want), "stops", want);
}

/* ---- Paths */

/* Whether a path is opened, and the host was asked for want; or, with want NULL, refused without asking. */
static int opens(guest_cpu *cpu, const char *path, const char *mode, const char *want)
{
  asks = 0;
  const uint64_t rw = open_as(cpu, path, mode);
  const int ok = want ? rw && asks == 1 && !strcmp(asked, want) : !rw && !asks;
  if (!ok)
    printf("     %s, %s: 0x%llx, %d asked, \"%s\"\n", path, mode, (unsigned long long)rw, asks, asked);
  if (rw)
    shut(cpu, rw);
  return ok;
}

static void mount_other(guest_cpu *cpu) { call(cpu, rt_nx_romfsMountSelf, text(PATH, "data"), 0, 0, 0, 0); }
static void mount_longer(guest_cpu *cpu) { call(cpu, rt_nx_romfsMountSelf, text(PATH, "romfs2"), 0, 0, 0, 0); }

/* Whether a write mode opens a file (041), without asking for one of romfs:/; it is closed and removed. */
static int opens_to_write(guest_cpu *cpu, const char *path, const char *mode)
{
  asks = 0;
  const uint64_t rw = open_as(cpu, path, mode);
  return rw && !asks && call(cpu, rt_sdl_SDL_RWclose, rw, 0, 0, 0, 0) == 0 &&
         call(cpu, rt_c_remove, text(PATH, path), 0, 0, 0, 0) == 0;
}

/* n letters a, in folders of 100 so that no part is too long: "romfs:/" and then aaa.../aaa.../aaa. */
static const char *long_path(size_t n)
{
  static char s[600];
  strcpy(s, "romfs:/");
  for (size_t i = 0; i < n; i++)
    s[7 + i] = i % 100 == 99 ? '/' : 'a';
  s[7 + n] = 0;
  return s;
}
static void path_256(guest_cpu *cpu) { open_as(cpu, long_path(256), "rb"); }
static void unreadable(guest_cpu *cpu)
{
  file_rc = -1;
  open_as(cpu, "romfs:/img/../snd/a.wav", "rb");
}

static uint64_t mount(guest_cpu *cpu)
{
  return call(cpu, rt_nx_romfsMountSelf, text(PATH, "romfs"), 0, 0, 0, 0);
}

static uint64_t unmount(guest_cpu *cpu, const char *name)
{
  return call(cpu, rt_nx_romfsUnmount, text(PATH, name), 0, 0, 0, 0);
}

static void paths(guest_cpu *cpu)
{
  int ok = opens(cpu, "romfs:/a", "rb", NULL) && opens(cpu, "romfs:/a", "wb", NULL);
  expect(ok && unmount(cpu, "romfs") == 0x1359, "before romfsMountSelf: no file, and romfsUnmount gives 0x1359");
  ok = mount(cpu) == 0 && opens(cpu, "romfs:/a", "rb", "a") && unmount(cpu, "romfs2") == 0x1359 &&
       opens(cpu, "romfs:/a", "rb", "a");
  ok = ok && unmount(cpu, "romfs") == 0 && opens(cpu, "romfs:/a", "rb", NULL);
  expect(ok && unmount(cpu, "romfs") == 0x1359, "mounted once, unmounted once");
  ok = mount(cpu) == 0 && mount(cpu) == 0 && unmount(cpu, "romfs") == 0 && opens(cpu, "romfs:/a", "rb", NULL);
  ok = ok && unmount(cpu, "romfs") == 0 && unmount(cpu, "romfs") == 0x1359;
  expect(ok, "mounted twice: the first unmount ends it, the second still gives 0, the third 0x1359");
  mount(cpu);

  static const struct {
    const char *path, *want;
  } good[] = {{"romfs:/a.bmp", "a.bmp"},
              {"romfs:a.bmp", "a.bmp"},
              {"romfs:/img/a.bmp", "img/a.bmp"},
              {"romfs:/./img/./a.bmp", "img/a.bmp"},
              {"romfs:/img/../a.bmp", "a.bmp"},
              {"romfs:/none/../a.bmp", "a.bmp"},
              {"romfs:/../../a.bmp", "a.bmp"},
              {"romfs:/a/b/../../c/d", "c/d"},
              {"romfs:/a/b/../c", "a/c"},
              {"romfs:../a/./../b/c", "b/c"},
              {"romfs:/Img/A.BMP", "Img/A.BMP"},
              {"romfs:/a:b", "a:b"},
              {"romfs:/.../..a/.b", ".../..a/.b"}};
  for (size_t i = 0; i < sizeof good / sizeof good[0]; i++)
    expect_for(opens(cpu, good[i].path, "rb", good[i].want), "opens", good[i].path);
  static const char *const bad[] = {"romfs:",         "romfs:/",         "romfs://a.bmp", "romfs:/img//a.bmp",
                                    "romfs:/a.bmp/",  "romfs:/.",        "romfs:/..",     "romfs:/img/.",
                                    "romfs:/img/..",  "romfs:/a.bmp/.",  "romfs:///",     "a.bmp",
                                    "sdmc:/a.bmp",    "romfs",           "ROMFS:/a.bmp",  "/romfs:/a.bmp",
                                    ""};
  for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
    expect_for(opens(cpu, bad[i], "rb", NULL), "NULL without asking", bad[i][0] ? bad[i] : "an empty path");

  static const char *const reads[] = {"r", "rb", "rt", "rw", "ra", "rx"};
  static const char *const no[] = {"r+", "r+b", "rb+", "w", "wb", "w+", "a", "ab", "a+", "x", "b", "+", ""};
  ok = 1;
  for (size_t i = 0; i < sizeof reads / sizeof reads[0]; i++)
    ok = ok && opens(cpu, "romfs:/a", reads[i], "a");
  expect(ok, "modes r, rb, rt, rw, ra and rx read");
  for (size_t i = 0; i < sizeof no / sizeof no[0]; i++)
    ok = ok && opens(cpu, "romfs:/a", no[i], NULL);
  expect(ok, "modes with +, a w or a first, another first letter, or none give NULL");
  expect(opens(cpu, "a", "r+", NULL) && opens(cpu, "a", "x", NULL), "elsewhere r+ gives NULL, and so does x");
  text(PATH, "romfs:/a");
  text(MODE, "rb");
  asks = 0;
  expect(!call(cpu, rt_sdl_SDL_RWFromFile, 0, MODE, 0, 0, 0) && !call(cpu, rt_sdl_SDL_RWFromFile, PATH, 0, 0, 0, 0) &&
             !asks,
         "a NULL path or mode");
  expect(opens(cpu, long_path(255), "rb", long_path(255) + 7), "a path of 255 bytes");
  char longer[600];
  snprintf(longer, sizeof longer, "%s/../../../b", long_path(299)); /* its 3 parts of 99 bytes are dropped */
  expect(opens(cpu, longer, "rb", "b"), "a longer one whose .. leave few bytes");
  file_rc = 0;
  asks = 0;
  expect(!open_as(cpu, "romfs:/none", "rb") && asks == 1, "a file the host does not have");
  file_rc = 1;
  expect(g_ld8(call(cpu, rt_sdl_SDL_GetError, 0, 0, 0, 0, 0), 0) == 0, "SDL_GetError stays empty");
  expect(!call(cpu, rt_sdl_SDL_GetBasePath, 5, 0, 0, 0, 0) && !call(cpu, rt_sdl_SDL_GetPrefPath, PATH, PATH, 0, 0, 0),
         "SDL_GetBasePath and SDL_GetPrefPath give NULL");

  expect_stop(cpu, mount_other, "romfsMountSelf of a name other than romfs");
  expect_stop(cpu, mount_longer, "romfsMountSelf of a name other than romfs");
  expect_for(opens_to_write(cpu, "save.dat", "wb"), "a write mode opens", "save.dat, wb");
  expect_for(opens_to_write(cpu, "sdmc:/save.dat", "a"), "a write mode opens", "sdmc:/save.dat, a");
  expect_stop(cpu, path_256, "SDL_RWFromFile: a path over 255 bytes");
  expect_stop(cpu, unreadable, "SDL_RWFromFile: romfs:/snd/a.wav cannot be read, is over 64 MiB or does not fit in memory");
}

/* ---- Streams */

static void put(const void *bytes, size_t n)
{
  memcpy(file, bytes, n);
  file_n = n;
}

static uint64_t closed_rw, surface;
static void use_closed(guest_cpu *cpu) { tell(cpu, closed_rw); }
static void use_null(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_ReadU8, 0, 0, 0, 0, 0); }
static void use_other(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_RWsize, surface, 0, 0, 0, 0); }
static void close_twice(guest_cpu *cpu) { shut(cpu, closed_rw); }
static void load_closed(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_LoadBMP_RW, closed_rw, 0, 0, 0, 0); }

/* The stream's 72 guest bytes: only the type. */
static int is_block(uint64_t rw, uint8_t type)
{
  uint8_t want[72] = {0};
  want[40] = type;
  return rw && bytes_are(rw, want, sizeof want);
}

/* What is the same for a file and for memory: 10 bytes, "abcdefghij". */
static void common(guest_cpu *cpu, uint64_t rw, const char *who)
{
  int ok = call(cpu, rt_sdl_SDL_RWsize, rw, 0, 0, 0, 0) == 10 && tell(cpu, rw) == 0;
  memset(rt_ptr(OUT, 16), '.', 16);
  ok = ok && take(cpu, rw, 3, 2) == 2 && tell(cpu, rw) == 6 && bytes_are(OUT, "abcdef.", 7);
  expect_for(ok, who, "the size, and a read of 2 items of 3 bytes");
  /* 4 bytes are left: 1 whole item of 3, and a byte of the next. */
  ok = take(cpu, rw, 3, 2) == 1 && tell(cpu, rw) == 10 && bytes_are(OUT, "ghijef.", 7);
  ok = ok && take(cpu, rw, 1, 1) == 0 && tell(cpu, rw) == 10;
  expect_for(ok, who, "an item cut in half is copied and not counted; at the end nothing is read");
  seek(cpu, rw, 2, 0);
  ok = take(cpu, rw, 0, 5) == 0 && take(cpu, rw, 5, 0) == 0 && tell(cpu, rw) == 2;
  /* 2^33 * 2^31 = 2^64 */
  ok = ok && take(cpu, rw, UINT64_C(1) << 33, UINT64_C(1) << 31) == 0 && tell(cpu, rw) == 2;
  /* (2^63 + 1) * 2 = 2^64 + 2 */
  ok = ok && take(cpu, rw, (UINT64_C(1) << 63) + 1, 2) == 0 && tell(cpu, rw) == 2;
  expect_for(ok, who, "sizes of 0, or beyond 64 bits, read nothing and do not move");
  ok = take(cpu, rw, UINT64_C(1) << 62, 3) == 0 && tell(cpu, rw) == 10 && bytes_are(OUT, "cdefghij", 8);
  ok = ok && seek(cpu, rw, 0, 0) == 0 && take(cpu, rw, 1, UINT64_MAX) == 10;
  expect_for(ok, who, "the largest products that fit read what is left");
  ok = seek(cpu, rw, 4, 0) == 4 && seek(cpu, rw, -3, 1) == 1 && seek(cpu, rw, 2, 1) == 3 && seek(cpu, rw, -2, 2) == 8;
  ok = ok && take(cpu, rw, 1, 1) == 1 && bytes_are(OUT, "i", 1) && seek(cpu, rw, 0, 2) == 10;
  expect_for(ok, who, "seeks from the start, the position and the end");
  seek(cpu, rw, 5, 0);
  ok = seek(cpu, rw, 0, 3) == UINT64_MAX && seek(cpu, rw, 0, -1) == UINT64_MAX && tell(cpu, rw) == 5;
  expect_for(ok, who, "another whence gives -1");
}

static void streams(guest_cpu *cpu)
{
  put("abcdefghij", 10);
  uint64_t rw = disk(cpu, 0);
  expect(is_block(rw, 2), "a file: 72 bytes, only the type, 2");
  common(cpu, rw, "a file");
  int ok = seek(cpu, rw, 5, 2) == 15 && tell(cpu, rw) == 15 && take(cpu, rw, 1, 1) == 0 && tell(cpu, rw) == 15;
  ok = ok && call(cpu, rt_sdl_SDL_ReadLE32, rw, 0, 0, 0, 0) == 0 && tell(cpu, rw) == 15;
  expect(ok, "a file: a position past the end is kept, and gives nothing");
  ok = seek(cpu, rw, -1, 0) == UINT64_MAX && seek(cpu, rw, -16, 1) == UINT64_MAX && seek(cpu, rw, -11, 2) == UINT64_MAX;
  ok = ok && seek(cpu, rw, INT64_MAX, 1) == UINT64_MAX && seek(cpu, rw, INT64_MIN, 1) == UINT64_MAX;
  expect(ok && tell(cpu, rw) == 15 && seek(cpu, rw, INT64_MAX, 0) == INT64_MAX,
         "a file: a position below 0, or beyond 63 bits, gives -1 and moves nothing");
  seek(cpu, rw, 0, 0);
  ok = call(cpu, rt_sdl_SDL_RWwrite, rw, OUT, 1, 1, 0) == 0 && call(cpu, rt_sdl_SDL_RWwrite, rw, OUT, 0, 7, 0) == 0;
  expect(ok && tell(cpu, rw) == 0, "a file: SDL_RWwrite gives 0");
  unmount(cpu, "romfs");
  ok = take(cpu, rw, 1, 2) == 2 && bytes_are(OUT, "ab", 2);
  mount(cpu);
  expect(ok, "an open file stays usable after romfsUnmount");
  expect(call(cpu, rt_sdl_SDL_RWclose, rw, 0, 0, 0, 0) == 0 && closed(rw), "SDL_RWclose gives 0");
  closed_rw = rw;

  rw = memory(cpu, 0);
  expect(is_block(rw, 5), "SDL_RWFromConstMem: type 5");
  common(cpu, rw, "const memory");
  ok = call(cpu, rt_sdl_SDL_RWwrite, rw, OUT, 1, 1, 0) == 0 && call(cpu, rt_sdl_SDL_RWwrite, rw, OUT, 0, 7, 0) == 0;
  expect(ok && tell(cpu, rw) == 5 && bytes_are(MEM, "abcdefghij", 10), "const memory: SDL_RWwrite gives 0");
  shut(cpu, rw);

  rw = call(cpu, rt_sdl_SDL_RWFromMem, MEM, arg(10), 0, 0, 0);
  expect(is_block(rw, 4), "SDL_RWFromMem: type 4");
  common(cpu, rw, "memory");
  ok = seek(cpu, rw, -1, 0) == 0 && seek(cpu, rw, 11, 0) == 10 && seek(cpu, rw, 1, 2) == 10 &&
       seek(cpu, rw, -11, 2) == 0 && seek(cpu, rw, INT64_MAX, 1) == 10 && seek(cpu, rw, INT64_MAX, 1) == 10 &&
       seek(cpu, rw, INT64_MIN, 1) == 0;
  expect(ok, "memory: the position stays from 0 to the size");
  text(OUT, "ABCDEFGH");
  ok = seek(cpu, rw, 1, 0) == 1 && call(cpu, rt_sdl_SDL_RWwrite, rw, OUT, 2, 2, 0) == 2 && tell(cpu, rw) == 5 &&
       bytes_are(MEM, "aABCDfghij", 10);
  expect(ok, "memory: SDL_RWwrite of 2 items of 2 bytes");
  /* 5 bytes are left: 2 whole items of 2. */
  ok = call(cpu, rt_sdl_SDL_RWwrite, rw, OUT, 2, 4, 0) == 2 && tell(cpu, rw) == 9 && bytes_are(MEM, "aABCDABCDj", 10);
  ok = ok && call(cpu, rt_sdl_SDL_RWwrite, rw, OUT, 2, 1, 0) == 0 && tell(cpu, rw) == 9;
  expect(ok, "memory: only the whole items that fit are written");
  ok = call(cpu, rt_sdl_SDL_RWwrite, rw, 0, 0, 7, 0) == 7 && call(cpu, rt_sdl_SDL_RWwrite, rw, 0, 3, 0, 0) == 0;
  /* 2^33 * 2^31 = 2^64 */
  ok = ok && call(cpu, rt_sdl_SDL_RWwrite, rw, 0, UINT64_C(1) << 33, UINT64_C(1) << 31, 0) == 0 && tell(cpu, rw) == 9;
  expect(ok, "memory: a size of 0 gives the number; a product beyond 64 bits writes nothing");
  g_st8(MEM + 9, 'Z', 0);
  ok = take(cpu, rw, 1, 1) == 1 && bytes_are(OUT, "Z", 1);
  expect(ok, "memory: reads see the program's later changes");
  shut(cpu, rw);
  rw = call(cpu, rt_sdl_SDL_RWFromMem, MEM, arg(10), 0, 0, 0); /* onto itself, one byte on */
  text(MEM, "abcdefghij");
  call(cpu, rt_sdl_SDL_RWread, rw, MEM + 1, 1, 5, 0);
  expect(bytes_are(MEM, "aabcdeghij", 10), "memory: a read into the stream's own bytes");
  shut(cpu, rw);
  ok = 1;
  for (int i = 0; i < 2; i++) {
    wrapper *fn = i ? rt_sdl_SDL_RWFromMem : rt_sdl_SDL_RWFromConstMem;
    ok = ok && !call(cpu, fn, 0, arg(10), 0, 0, 0) && !call(cpu, fn, MEM, arg(0), 0, 0, 0) &&
         !call(cpu, fn, MEM, arg(-1), 0, 0, 0);
  }
  expect(ok, "SDL_RWFromMem and SDL_RWFromConstMem of NULL, 0 bytes and -1 bytes give NULL");

  file_n = 0;
  rw = disk(cpu, 0);
  expect(rw && call(cpu, rt_sdl_SDL_RWsize, rw, 0, 0, 0, 0) == 0 && take(cpu, rw, 1, 1) == 0, "an empty file");
  call(cpu, rt_sdl_SDL_Init, 0x20, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_Quit, 0, 0, 0, 0, 0);
  expect(tell(cpu, rw) == 0, "SDL_Quit leaves streams alone");
  shut(cpu, rw);
  expect(open_streams() == 0, "no stream is left open so far");
  surface = call(cpu, rt_sdl_SDL_CreateRGBSurfaceWithFormat, 0, arg(1), arg(1), 0, ARGB);
  expect_stop(cpu, use_closed, "SDL_RWtell: the rwops");
  expect_stop(cpu, close_twice, "SDL_RWclose: the rwops");
  expect_stop(cpu, load_closed, "SDL_LoadBMP_RW: the rwops");
  expect_stop(cpu, use_null, "SDL_ReadU8: 0x0 is not a rwops");
  expect_stop(cpu, use_other, "SDL_RWsize: 0x");
}

static void numbers(guest_cpu *cpu)
{
  static const uint8_t eight[] = {0x81, 0x92, 0xa3, 0xb4, 0xc5, 0xd6, 0xe7, 0xf8};
  static const struct {
    wrapper *fn;
    const char *name;
    unsigned size;
    uint64_t all, cut; /* of all 8 bytes; and at the last one (two for U8: none is left after it) */
  } cases[] = {
      {rt_sdl_SDL_ReadU8, "SDL_ReadU8", 1, 0x81, 0xf8},
      {rt_sdl_SDL_ReadLE16, "SDL_ReadLE16", 2, 0x9281, 0xf8},
      {rt_sdl_SDL_ReadLE32, "SDL_ReadLE32", 4, 0xb4a39281, 0xf8},
      {rt_sdl_SDL_ReadLE64, "SDL_ReadLE64", 8, UINT64_C(0xf8e7d6c5b4a39281), 0xf8},
      {rt_sdl_SDL_ReadBE16, "SDL_ReadBE16", 2, 0x8192, 0xf800},
      {rt_sdl_SDL_ReadBE32, "SDL_ReadBE32", 4, 0x8192a3b4, 0xf8000000},
      {rt_sdl_SDL_ReadBE64, "SDL_ReadBE64", 8, UINT64_C(0x8192a3b4c5d6e7f8), UINT64_C(0xf800000000000000)}};
  put(eight, 8);
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    int ok = 1;
    for (int m = 0; m < 2; m++) {
      const uint64_t rw = m ? memory(cpu, 0) : disk(cpu, 0);
      ok = ok && call(cpu, cases[i].fn, rw, 0, 0, 0, 0) == cases[i].all && tell(cpu, rw) == cases[i].size;
      seek(cpu, rw, 7, 0);
      ok = ok && call(cpu, cases[i].fn, rw, 0, 0, 0, 0) == cases[i].cut && tell(cpu, rw) == 8;
      ok = ok && call(cpu, cases[i].fn, rw, 0, 0, 0, 0) == 0 && tell(cpu, rw) == 8;
      shut(cpu, rw);
    }
    expect_for(ok, cases[i].name, "the value in all of x0, one cut short, and none left");
  }
}

/* ---- Whole files and memory */

/* Leaves less than 16 MiB of the heap: a request of 2^24 bytes and more does not fit. */
static void fill_heap(guest_cpu *cpu)
{
  call(cpu, rt_c_malloc, RT_HEAP_SIZE - (16u << 20), 0, 0, 0, 0);
}

static void load_16_mib(guest_cpu *cpu)
{
  fill_heap(cpu);
  file_fake = 16u << 20;
  call(cpu, rt_sdl_SDL_LoadFile, text(PATH, "romfs:/big"), 0, 0, 0, 0);
}
static void load_rw_16_mib(guest_cpu *cpu)
{
  fill_heap(cpu);
  file_fake = 16u << 20;
  call(cpu, rt_sdl_SDL_LoadFile_RW, disk(cpu, 0), 0, 1, 0, 0);
}

/* Frees a block of 16 bytes that are not 0: the next one of that size is the same block. */
static uint64_t used_block(guest_cpu *cpu)
{
  const uint64_t a = call(cpu, rt_c_malloc, 16, 0, 0, 0, 0);
  memset(rt_ptr(a, 16), 0xee, 16);
  call(cpu, rt_c_free, a, 0, 0, 0, 0);
  return a;
}

static void whole_files(guest_cpu *cpu)
{
  put("abcdefghij", 10);
  uint64_t rw = disk(cpu, 4);
  g_st64(OUT, 77, 0);
  uint64_t used = used_block(cpu), p = call(cpu, rt_sdl_SDL_LoadFile_RW, rw, OUT, arg(0), 0, 0);
  int ok = p == used && bytes_are(p, "efghij", 7) && g_ld64(OUT, 0) == 6 && !closed(rw) && tell(cpu, rw) == 10;
  expect(ok, "SDL_LoadFile_RW from the middle: 6 bytes and a 0, and the stream stays open at its end");
  call(cpu, rt_sdl_SDL_free, p, 0, 0, 0, 0);
  p = call(cpu, rt_sdl_SDL_LoadFile_RW, rw, 0, arg(1), 0, 0);
  expect(p && g_ld8(p, 0) == 0 && closed(rw), "at the end: only the 0; no datasize; the stream closed");
  call(cpu, rt_c_free, p, 0, 0, 0, 0);
  rw = disk(cpu, 12);
  p = call(cpu, rt_sdl_SDL_LoadFile_RW, rw, OUT, arg(1), 0, 0);
  expect(p && g_ld8(p, 0) == 0 && g_ld64(OUT, 0) == 0, "past the end: 0 bytes");
  call(cpu, rt_sdl_SDL_FreeWAV, p, 0, 0, 0, 0);
  g_st64(OUT, 77, 0);
  expect(!call(cpu, rt_sdl_SDL_LoadFile_RW, 0, OUT, arg(1), 0, 0) && g_ld64(OUT, 0) == 77, "a NULL stream");
  used = used_block(cpu);
  p = call(cpu, rt_sdl_SDL_LoadFile, text(PATH, "romfs:/t.txt"), OUT, 0, 0, 0);
  ok = p == used && bytes_are(p, "abcdefghij", 11) && g_ld64(OUT, 0) == 10 && !open_streams() && !strcmp(asked, "t.txt");
  expect(ok, "SDL_LoadFile: 10 bytes and a 0, and no stream left open");
  call(cpu, rt_sdl_SDL_free, p, 0, 0, 0, 0);
  file_rc = 0;
  expect(!call(cpu, rt_sdl_SDL_LoadFile, PATH, OUT, 0, 0, 0), "SDL_LoadFile of a missing file");
  file_rc = 1;
  expect(!call(cpu, rt_sdl_SDL_LoadFile, 0, OUT, 0, 0, 0), "SDL_LoadFile of a NULL path");
  /* 2^24 bytes and a 0, with less than that left. */
  expect_stop(cpu, load_16_mib, "SDL_LoadFile: out of guest heap for 16777217 bytes");
  expect_stop(cpu, load_rw_16_mib, "SDL_LoadFile_RW: out of guest heap for 16777217 bytes");
}

static void free_surface(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_free, surface, 0, 0, 0, 0); }
static void free_stream(guest_cpu *cpu) { call(cpu, rt_c_free, disk(cpu, 0), 0, 0, 0, 0); }

/* The bytes the program's or the runtime's block at a holds, or 0 when no block in use starts there. */
static uint64_t block_holds(uint64_t a)
{
  const uint32_t word = c_head(a);
  return c_live(word & ~C_OWNED, 0) ? c_size(word) - 8 : 0;
}

static int is_block_free(uint64_t a)
{
  return !block_holds(a);
}

static void blocks(guest_cpu *cpu)
{
  uint64_t a = call(cpu, rt_sdl_SDL_malloc, 0, 0, 0, 0, 0), b = call(cpu, rt_sdl_SDL_malloc, 100, 0, 0, 0, 0);
  int ok = a && b && a != b && block_holds(a) == 24 && block_holds(b) == 104; /* 8 less than 32 and 112 */
  expect(ok, "SDL_malloc of 0 and of 100");
  memset(rt_ptr(b, 100), 7, 100);
  b = call(cpu, rt_sdl_SDL_realloc, b, 1000, 0, 0, 0);
  ok = b && block_holds(b) == 1000 && g_ld8(b, 0) == 7 && g_ld8(b + 99, 0) == 7;
  const uint64_t c = call(cpu, rt_sdl_SDL_realloc, 0, 0, 0, 0, 0);
  expect(ok && c && block_holds(c) == 24, "SDL_realloc: a longer block, and NULL with 0");
  call(cpu, rt_c_free, a, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_free, b, 0, 0, 0, 0);
  memset(rt_ptr(c, 16), 9, 16);
  call(cpu, rt_sdl_SDL_FreeWAV, c, 0, 0, 0, 0);
  expect(is_block_free(c), "SDL_FreeWAV frees");
  a = call(cpu, rt_sdl_SDL_calloc, 0, 9, 0, 0, 0);
  b = call(cpu, rt_sdl_SDL_calloc, 9, 0, 0, 0, 0);
  ok = a && b && block_holds(a) == 24 && block_holds(b) == 24 && g_ld8(a, 0) == 0 && g_ld8(b, 0) == 0;
  uint64_t d = call(cpu, rt_c_malloc, 40, 0, 0, 0, 0);
  memset(rt_ptr(d, 40), 9, 40);
  call(cpu, rt_sdl_SDL_free, d, 0, 0, 0, 0);
  d = call(cpu, rt_sdl_SDL_calloc, 5, 8, 0, 0, 0);
  for (unsigned i = 0; i < 40; i++)
    ok = ok && g_ld8(d + i, 0) == 0;
  expect(ok, "SDL_calloc: a 0 on either side, and 5 by 8 zeroed");
  ok = !call(cpu, rt_sdl_SDL_malloc, RT_HEAP_SIZE, 0, 0, 0, 0) &&
       !call(cpu, rt_sdl_SDL_calloc, UINT64_C(1) << 33, UINT64_C(1) << 31, 0, 0, 0) &&
       !call(cpu, rt_sdl_SDL_realloc, d, UINT64_MAX, 0, 0, 0) && block_holds(d) == 40;
  expect(ok, "a size that does not fit gives NULL");
  call(cpu, rt_sdl_SDL_free, a, 0, 0, 0, 0);
  call(cpu, rt_c_free, b, 0, 0, 0, 0);
  expect(call(cpu, rt_sdl_SDL_realloc, d, 0, 0, 0, 0) == 0 && is_block_free(a) && is_block_free(b) && is_block_free(d),
         "blocks freed by each other's functions, and by a realloc to 0");
  call(cpu, rt_sdl_SDL_free, 0, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_FreeWAV, 0, 0, 0, 0, 0);
  expect(1, "SDL_free and SDL_FreeWAV of NULL");
  expect_stop(cpu, free_surface, "bad free of 0x");
  expect_stop(cpu, free_stream, "bad free of 0x");

  /* SDL_memset (040): only the low 8 bits of c, only len bytes, and dst back. It speaks only when it fails, so that
   * 039's expected output stays. */
  a = call(cpu, rt_sdl_SDL_malloc, 32, 0, 0, 0, 0);
  memset(rt_ptr(a, 32), 9, 32);
  ok = call(cpu, rt_sdl_SDL_memset, a + 1, 0xffffff40, 30, 0, 0) == a + 1 &&
       call(cpu, rt_sdl_SDL_memset, a + 2, 5, 0, 0, 0) == a + 2;
  for (unsigned i = 0; i < 32; i++)
    ok = ok && g_ld8(a + i, 0) == (i == 0 || i == 31 ? 9u : 0x40u);
  if (!ok)
    expect(0, "SDL_memset");
  call(cpu, rt_sdl_SDL_free, a, 0, 0, 0, 0);
}

/* ---- BMP files */

static void p16(uint32_t v)
{
  file[file_n++] = (uint8_t)v;
  file[file_n++] = (uint8_t)(v >> 8);
}

static void p32(uint32_t v)
{
  p16(v & 0xffff);
  p16(v >> 16);
}

static void pbytes(const void *p, size_t n)
{
  memcpy(file + file_n, p, n);
  file_n += n;
}

static void w32(size_t at, uint32_t v)
{
  for (int i = 0; i < 4; i++)
    file[at + (size_t)i] = (uint8_t)(v >> (8 * i));
}

/* What a file starts with, before the colours: masks for compression 3, 4 from a header of 56 bytes on, else 3; after a
 * header of 40. The first row is at offset bytes from the file's start. Every field SDL ignores is 0xee. */
static void bmp(uint32_t header, int32_t w, int32_t h, unsigned bits, uint32_t compression, uint32_t used,
                const uint32_t *masks, uint32_t offset)
{
  file_n = 0;
  pbytes("BM", 2);
  p32(0xeeeeeeee);
  p32(0xeeeeeeee);
  p32(offset);
  p32(header);
  if (header == 12) {
    p16((uint32_t)w);
    p16((uint32_t)h);
    p16(0xeeee); /* the planes, whatever they are */
    p16(bits);
    return;
  }
  p32((uint32_t)w);
  p32((uint32_t)h);
  p16(0xeeee);
  p16(bits);
  p32(compression);
  p32(0xeeeeeeee);
  p32(0xeeeeeeee);
  p32(0xeeeeeeee);
  p32(used);
  p32(0xeeeeeeee);
  for (unsigned i = 0; masks && i < (header >= 56 ? 4 : 3); i++)
    p32(masks[i]);
  while (file_n < 14 + header)
    file[file_n++] = 0xee;
}

static uint64_t load(guest_cpu *cpu, uint64_t rw, int freesrc)
{
  return call(cpu, rt_sdl_SDL_LoadBMP_RW, rw, arg(freesrc), 0, 0, 0);
}

static void drop(guest_cpu *cpu, uint64_t s)
{
  call(cpu, rt_sdl_SDL_FreeSurface, s, 0, 0, 0, 0);
}

/* A surface's fields, read as the guest reads them. */
static uint32_t field(uint64_t s, unsigned offset)
{
  return (uint32_t)g_ld32(s + offset, 0);
}

static uint64_t format_at(uint64_t s) { return g_ld64(s + 8, 0); }
static uint64_t pixels(uint64_t s) { return g_ld64(s + 32, 0); }
static uint64_t palette_at(uint64_t s) { return g_ld64(format_at(s) + 8, 0); }
static uint64_t colors_at(uint64_t s) { return g_ld64(palette_at(s) + 8, 0); }

/* Whether s is a surface of a format and size whose h * pitch bytes, from the top row on, are want. */
static int is(uint64_t s, uint32_t format, int32_t w, int32_t h, uint32_t pitch, const void *want)
{
  if (!s)
    return 0;
  const int ok = field(format_at(s), 0) == format && field(s, 16) == (uint32_t)w && field(s, 20) == (uint32_t)h &&
                 field(s, 24) == pitch && bytes_are(pixels(s), want, pitch * (size_t)h);
  if (!ok) {
    printf("     0x%08x %ux%u pitch %u:", (unsigned)field(format_at(s), 0), (unsigned)field(s, 16),
           (unsigned)field(s, 20), (unsigned)field(s, 24));
    for (uint32_t i = 0; i < pitch * (uint32_t)h; i++)
      printf(" %02x", (unsigned)g_ld8(pixels(s) + i, 0));
    printf("\n");
  }
  return ok;
}

/* Loads the file from disk, from memory, and from the middle of a stream; whether each gives this surface, and leaves
 * the stream where it should (end), counted from the file's start. */
static int gives(guest_cpu *cpu, uint32_t format, int32_t w, int32_t h, uint32_t pitch, const void *want, size_t end)
{
  int ok = 1;
  for (int i = 0; i < 4; i++) {
    const size_t before = i >= 2 ? 5 : 0;
    memmove(file + before, file, file_n);
    memset(file, 'B', before);
    file_n += before;
    const uint64_t rw = i % 2 ? memory(cpu, (int64_t)before) : disk(cpu, (int64_t)before);
    const uint64_t s = load(cpu, rw, 0);
    ok = ok && is(s, format, w, h, pitch, want) && tell(cpu, rw) == before + end;
    drop(cpu, s);
    shut(cpu, rw);
    file_n -= before;
    memmove(file, file + before, file_n);
  }
  return ok;
}

static const uint8_t two[] = {0x33, 0x22, 0x11, 0xee, 0x66, 0x55, 0x44, 0xee}; /* the colours 112233 and 445566 */

/* A file of 1 bit, 10x2: rows of 2 bytes and 2 of padding. 0xa5 0x40 is 1010 0101 01, 0x0f 0x80 is 0000 1111 10. */
static void bmp1(void)
{
  static const uint8_t rows[] = {0xa5, 0x40, 0xee, 0xee, 0x0f, 0x80, 0xee, 0xee};
  bmp(40, 10, 2, 1, 0, 2, NULL, 62); /* 14 + 40 + 2 * 4 */
  pbytes(two, 8);
  pbytes(rows, 8);
}
/* From the top, in rows of 10 indexes and 2 bytes of padding, which are 0. */
static const uint8_t bmp1_px[24] = {0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 0};

/* A file of 24 bits, 1x2. */
static void bmp24(void)
{
  static const uint8_t rows[] = {1, 2, 3, 0xd1, 4, 5, 6, 0xd2};
  bmp(40, 1, 2, 24, 0, 0, NULL, 54);
  pbytes(rows, 8);
}

/* A file of 8 bits, 3x2, with n colours, of which two are there. */
static void bmp8(uint32_t n)
{
  static const uint8_t rows[] = {0, 1, 0, 0xd1, 1, 1, 0, 0xd2};
  bmp(40, 3, 2, 8, 0, n, NULL, 62);
  pbytes(two, 8);
  pbytes(rows, 8);
}

static const uint32_t masks[4][4] = {{0xff0000, 0xff00, 0xff, 0xff000000},
                                     {0xff, 0xff00, 0xff0000, 0xff000000},
                                     {0xff0000, 0xff00, 0xff, 0},
                                     {0xff, 0xff00, 0xff0000, 0}};

static int colors_are(uint64_t s, uint32_t n, uint32_t given, const void *want)
{
  int ok = field(palette_at(s), 0) == n && bytes_are(colors_at(s), want, given * (size_t)4);
  for (uint32_t i = given * 4; i < 1024; i++)
    ok = ok && g_ld8(colors_at(s) + i, 0) == 255;
  return ok;
}

static const uint8_t two_rgba[] = {0x11, 0x22, 0x33, 255, 0x44, 0x55, 0x66, 255};

static void pictures(guest_cpu *cpu)
{
  bmp1();
  expect(gives(cpu, INDEX8, 10, 2, 12, bmp1_px, 70), "1 bit, 10x2: from the bottom up, the first pixel in the top bit");
  file_n = 68; /* the last row's 2 bytes of padding are missing */
  expect(gives(cpu, INDEX8, 10, 2, 12, bmp1_px, 68), "1 bit, without the last padding");

  static const uint8_t row2[] = {0x1b, 0x80, 0xee, 0xee}, px2[] = {0, 1, 2, 3, 2, 0, 0, 0}; /* 00 01 10 11, 10 */
  bmp(40, 5, 1, 2, 0, 4, NULL, 54);
  pbytes(row2, 4); /* its colours are these bytes too: the offset says so */
  expect(gives(cpu, INDEX8, 5, 1, 8, px2, 58), "2 bits, 5x1");

  static const uint8_t row4[] = {0x12, 0x3f, 0xee, 0xee}, px4[] = {1, 2, 3, 0};
  bmp(40, 3, 1, 4, 0, 16, NULL, 54);
  pbytes(row4, 4);
  expect(gives(cpu, INDEX8, 3, 1, 4, px4, 58), "4 bits, 3x1: the unused half of a byte does not count");

  static const uint8_t px8[] = {1, 1, 0, 0xd2, 0, 1, 0, 0xd1}, px8_down[] = {0, 1, 0, 0xd1, 1, 1, 0, 0xd2};
  bmp8(2);
  expect(gives(cpu, INDEX8, 3, 2, 4, px8, 70), "8 bits, 3x2: the padding is copied");
  w32(22, (uint32_t)-2);
  expect(gives(cpu, INDEX8, 3, 2, 4, px8_down, 70), "a height of -2: from the top down");

  static const uint8_t px24[] = {4, 5, 6, 0xd2, 1, 2, 3, 0xd1};
  bmp24();
  expect(gives(cpu, BGR24, 1, 2, 4, px24, 62), "24 bits, 1x2: B, G, R, and the padding");

  static const uint8_t row32[] = {1, 2, 3, 0, 4, 5, 6, 0}, px32[] = {1, 2, 3, 255, 4, 5, 6, 255};
  bmp(40, 2, 1, 32, 0, 0, NULL, 54);
  pbytes(row32, 8);
  expect(gives(cpu, ARGB, 2, 1, 8, px32, 62), "32 bits, every alpha 0: all 255");
  static const uint8_t some32[] = {1, 2, 3, 0, 4, 5, 6, 9};
  file[61] = 9;
  expect(gives(cpu, ARGB, 2, 1, 8, some32, 62), "32 bits, one alpha not 0: kept as they are");
  for (int i = 0; i < 4; i++) { /* every alpha 0 again: with masks it is kept */
    static const uint32_t headers[4] = {56, 108, 40, 52};
    const uint32_t offset = 14 + headers[i] + (i == 2 ? 12 : 0);
    bmp(headers[i], 2, 1, 32, 3, 0, masks[i], offset);
    pbytes(row32, 8);
    expect_for(gives(cpu, formats[i], 2, 1, 8, row32, offset + 8), names[i],
               i == 0   ? "from the masks of a 56-byte header"
               : i == 1 ? "from the masks of a 108-byte header"
               : i == 2 ? "from the masks after a 40-byte header"
                        : "from the masks of a 52-byte header");
  }

  /* A header of 12 bytes: 16-bit sides, 3 bytes a colour, always 256 colours. */
  static const uint8_t old_colors[] = {0x33, 0x22, 0x11, 0x66, 0x55, 0x44};
  static const uint8_t old_px[] = {1, 0, 1, 0};
  bmp(12, 3, 1, 1, 0, 0, NULL, 32); /* 26 + 2 * 3 */
  pbytes(old_colors, 6);
  file[file_n++] = 0xa0; /* 101; no padding */
  expect(gives(cpu, INDEX8, 3, 1, 4, old_px, 33), "a 12-byte header, 1 bit, 3x1");
  uint64_t s = load(cpu, disk(cpu, 0), 1);
  static const uint8_t old_rgba[] = {0x11, 0x22, 0x33, 255, 0x44, 0x55, 0x66, 255, 255, 255, 0xa0, 255};
  expect(colors_are(s, 256, 3, old_rgba), "its colours: 3 bytes each, 256 of them; what is past the file's end is 255");
  drop(cpu, s);
  bmp(12, 0xffff, 1, 12, 0, 0, NULL, 26);
  expect(!load(cpu, disk(cpu, 0), 1), "its width of 65535 is not negative (then 12 bits give NULL)");

  bmp8(2);
  s = load(cpu, disk(cpu, 0), 1);
  expect(colors_are(s, 2, 2, two_rgba), "2 colours: B, G, R and a byte that is ignored");
  drop(cpu, s);
  static const uint32_t many[] = {0, 257, 0xffffffff, 256};
  int ok = 1;
  /* The next two colours are the rows' bytes: 0 1 0 d1 and 1 1 0 d2. */
  static const uint8_t four_rgba[] = {0x11, 0x22, 0x33, 255, 0x44, 0x55, 0x66, 255, 0, 1, 0, 255, 0, 1, 1, 255};
  for (size_t i = 0; i < 4; i++) {
    bmp8(many[i]);
    s = load(cpu, disk(cpu, 0), 1);
    ok = ok && s && colors_are(s, 256, 4, four_rgba);
    drop(cpu, s);
  }
  expect(ok, "0, 257, 2^32 - 1 and 256 colours: 256, read up to the file's end");

  bmp24();
  w32(10, 60); /* 6 bytes further on */
  static const uint8_t moved[] = {4, 5, 6, 0xd2, 1, 2, 3, 0xd1};
  memmove(file + 60, file + 54, 8);
  file_n = 68;
  expect(gives(cpu, BGR24, 1, 2, 4, moved, 68), "the rows are where the file header says");
}

/* What gives NULL, from a file that loads otherwise: the stream does not move. */
static int refused(guest_cpu *cpu)
{
  int ok = 1;
  for (int i = 0; i < 2; i++) {
    memmove(file + 3, file, file_n);
    file_n += 3;
    const uint64_t rw = i ? memory(cpu, 3) : disk(cpu, 3);
    ok = ok && !load(cpu, rw, 0) && !closed(rw) && tell(cpu, rw) == 3;
    ok = ok && !load(cpu, rw, 1) && closed(rw);
    file_n -= 3;
    memmove(file, file + 3, file_n);
  }
  return ok;
}

static void no_pictures(guest_cpu *cpu)
{
  expect(!load(cpu, 0, 1), "SDL_LoadBMP_RW(NULL)");
  static const struct {
    size_t at;
    uint32_t v;
    const char *what;
  } cases[] = {{0, 0xeeee4d43, "CM instead of BM"},
               {14, 39, "a header of 39 bytes"},
               {14, 16, "a header of 16 bytes"},
               {14, 0, "a header of 0 bytes"},
               {14, 49, "a header longer than the file"},
               {14, 0xffffffff, "a header of 2^32 - 1 bytes"},
               {18, 0, "a width of 0"},
               {18, 0xffffffff, "a width of -1"},
               {22, 0, "a height of 0"},
               {28, 0, "0 bits"},
               {28, 12, "12 bits"},
               {28, 23, "23 bits"},
               {28, 64, "64 bits"},
               {10, 55, "rows that end 1 byte after the file"},
               {10, 0xffffffff, "rows 2^32 - 1 bytes on"},
               {22, 3, "a third row that is not there"},
               {18, 16384, "a width of 16384 that is not there"}};
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    bmp24();
    w32(cases[i].at, cases[i].v);
    expect_for(refused(cpu), "NULL", cases[i].what);
  }
  bmp8(1);
  expect_for(refused(cpu), "NULL", "8 bits: index 1 of 1 colour");
  static const uint8_t row4[] = {0x12, 0, 0, 0};
  bmp(40, 2, 1, 4, 0, 2, NULL, 54);
  pbytes(row4, 4);
  expect_for(refused(cpu), "NULL", "4 bits: index 2 of 2 colours");
  /* An SDL failure comes before a stop. */
  bmp24();
  w32(28, 16);
  w32(18, 0);
  expect_for(refused(cpu), "NULL", "a width of 0 with 16 bits");
  bmp24();
  w32(28, 12);
  w32(30, 1);
  w32(18, 20000);
  expect_for(refused(cpu), "NULL", "12 bits with RLE and a width of 20000");
  bmp8(2);
  file_n = 69;
  expect_for(refused(cpu), "NULL", "8 bits, without the last padding");
  bmp(40, 1, 1, 32, 3, 0, masks[2], 0);
  file_n = 65; /* 14 + 40 + 11 */
  expect_for(refused(cpu), "NULL", "the third mask cut short");

  /* Cut at every byte. bmp1 needs all but its last 2; bmp24 and a 12-byte header all. */
  int ok = 1;
  for (int k = 0; k < 2; k++) {
    if (k)
      bmp24();
    else
      bmp1();
    const size_t all = file_n, enough = k ? all : all - 2;
    for (file_n = 0; file_n <= all; file_n++)
      for (int i = 0; i < 2; i++) {
        const uint64_t rw = file_n && i ? memory(cpu, 0) : disk(cpu, 0), s = load(cpu, rw, 1);
        static const uint8_t px24[] = {4, 5, 6, 0xd2, 1, 2, 3, 0xd1};
        ok = ok && (file_n < enough ? !s : k ? is(s, BGR24, 1, 2, 4, px24) : is(s, INDEX8, 10, 2, 12, bmp1_px));
        if (s)
          drop(cpu, s);
      }
  }
  expect(ok, "files of 1 and 24 bits cut at every byte: NULL, or the right picture");
}

static void load_file(guest_cpu *cpu) { load(cpu, disk(cpu, 0), 1); }
static void bmp_with(guest_cpu *cpu, size_t at, uint32_t v)
{
  bmp24();
  w32(at, v);
  load_file(cpu);
}
static void bits_16(guest_cpu *cpu) { bmp_with(cpu, 28, 16); }
static void bits_15(guest_cpu *cpu) { bmp_with(cpu, 28, 15); }
static void rle_8(guest_cpu *cpu)
{
  bmp8(2);
  w32(30, 1);
  w32(18, 20000); /* the compression comes before the size */
  load_file(cpu);
}
static void bitfields_24(guest_cpu *cpu) { bmp_with(cpu, 30, 3); }
static void header_64(guest_cpu *cpu)
{
  bmp(64, 1, 1, 32, 3, 0, masks[0], 78);
  p32(0);
  load_file(cpu);
}
static void odd_masks(guest_cpu *cpu)
{
  static const uint32_t rgba[4] = {0xff000000, 0xff0000, 0xff00, 0xff};
  bmp(108, 1, 1, 32, 3, 0, rgba, 122);
  p32(0);
  load_file(cpu);
}
static void wide(guest_cpu *cpu) { bmp_with(cpu, 18, 16385); }
static void high(guest_cpu *cpu) { bmp_with(cpu, 22, 16385); }
static void deepest(guest_cpu *cpu) { bmp_with(cpu, 22, 0x80000000); }
static void too_big(guest_cpu *cpu) /* 2049x2048 of 4 bytes: 16785408. The file is all there, in a host's block. */
{
  fill_heap(cpu);
  bmp(40, 2049, 2048, 32, 0, 0, NULL, 54);
  const uint64_t rw = disk(cpu, 0);
  sdl_rwops *r = sdl_get(rw, SDL_K_RWOPS, "too_big", 0);
  r->size = 54 + 16785408;
  r->data = realloc(r->data, (size_t)r->size);
  if (r->data)
    load(cpu, rw, 1);
}

static void stopped_pictures(guest_cpu *cpu)
{
  expect_stop(cpu, bits_16, "SDL_LoadBMP_RW: a BMP file of 16 bits is not supported");
  expect_stop(cpu, bits_15, "SDL_LoadBMP_RW: a BMP file of 15 bits is not supported");
  expect_stop(cpu, rle_8, "SDL_LoadBMP_RW: BMP compression 1 with 8 bits and a header of 40 bytes");
  expect_stop(cpu, bitfields_24, "SDL_LoadBMP_RW: BMP compression 3 with 24 bits and a header of 40 bytes");
  expect_stop(cpu, header_64, "SDL_LoadBMP_RW: BMP compression 3 with 32 bits and a header of 64 bytes");
  expect_stop(cpu, odd_masks, "a BMP file with the masks 0xff000000, 0x00ff0000, 0x0000ff00, 0x000000ff");
  expect_stop(cpu, wide, "SDL_LoadBMP_RW: a picture of 16385x2");
  expect_stop(cpu, high, "SDL_LoadBMP_RW: a picture of 1x16385");
  expect_stop(cpu, deepest, "SDL_LoadBMP_RW: a picture of 1x2147483648");
  expect_stop(cpu, too_big, "SDL_LoadBMP_RW: out of guest heap for 16785408 bytes");
}

/* ---- The two formats */

static uint64_t bgr(guest_cpu *cpu) /* 1x2: 060504 over 030201 */
{
  bmp24();
  return load(cpu, disk(cpu, 0), 1);
}

/* w x h of zeros in either format (INDEX8: with n colours, two of them given). */
static uint64_t blank(guest_cpu *cpu, int32_t w, int32_t h, uint32_t format, uint32_t n)
{
  const uint32_t stride = ((uint32_t)w * (format == BGR24 ? 3 : 1) + 3) / 4 * 4;
  bmp(40, w, h, format == BGR24 ? 24 : 8, 0, n, NULL, 62);
  pbytes(two, 8);
  memset(file + file_n, 0, stride * (size_t)h);
  file_n += stride * (size_t)h;
  return load(cpu, disk(cpu, 0), 1);
}

static uint64_t make(guest_cpu *cpu, int32_t w, int32_t h, uint32_t format)
{
  if (format == BGR24 || format == INDEX8)
    return blank(cpu, w, h, format, 2);
  return call(cpu, rt_sdl_SDL_CreateRGBSurfaceWithFormat, 0, arg(w), arg(h), 0, GARBAGE | format);
}

/* The bytes of the struct of a new surface, but for its format and pixel pointers. */
static int is_struct(uint64_t s, uint8_t w, uint8_t h, uint8_t pitch)
{
  uint8_t want[96] = {0};
  memcpy(want + 8, rt_ptr(s + 8, 8), 8);
  memcpy(want + 32, rt_ptr(s + 32, 8), 8);
  want[0] = 8; /* SDL_SIMD_ALIGNED */
  want[16] = want[72] = w;
  want[20] = want[76] = h;
  want[24] = pitch;
  want[88] = 1;
  return bytes_are(s, want, 96);
}

static void structs(guest_cpu *cpu)
{
  /* format, a gap, palette; 24 bits and 3 bytes a pixel, a gap; the masks of R, G, B and A; the losses; the shifts;
   * refcount; next. */
  static const uint8_t f24[56] = {0x03, 0x18, 0x40, 0x17, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 24, 3, 0, 0,
                                  0,    0,    0xff, 0,    0, 0xff, 0, 0, 0xff, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8,
                                  16,   8,    0,    0,    1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  uint64_t s = bgr(cpu), t = bgr(cpu);
  const uint64_t f = format_at(s);
  int ok = is_struct(s, 1, 2, 4) && format_at(t) == f && field(f, 44) == 2;
  drop(cpu, t);
  expect(ok && bytes_are(f, f24, 56), "BGR24: the 96 bytes of a surface, and the 56 of the one format they share");
  drop(cpu, s);
  expect(field(f, 44) == 0 && !is_block_free(f), "BGR24: the format stays, with a refcount of 0");

  uint8_t f8[56] = {0x01, 0x08, 0x00, 0x13, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 1};
  memset(f8 + 36, 8, 4); /* the losses */
  f8[44] = 1;
  s = blank(cpu, 3, 2, INDEX8, 2);
  t = blank(cpu, 5, 1, INDEX8, 2);
  const uint64_t g = format_at(s), p = palette_at(s), c = colors_at(s), px = pixels(s);
  memcpy(f8 + 8, rt_ptr(g + 8, 8), 8);
  uint8_t pal[24] = {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0}; /* ncolors, colors, */
  memcpy(pal + 8, rt_ptr(p + 8, 8), 8);                                                  /* version, refcount */
  ok = is_struct(s, 3, 2, 4) && is_struct(t, 5, 1, 8) && bytes_are(g, f8, 56) && bytes_are(p, pal, 24);
  expect(ok, "INDEX8: the 96 bytes of a surface, the 56 of its format and the 24 of its palette");
  expect(format_at(t) != g && palette_at(t) != p && colors_at(t) != c, "INDEX8: each surface has its own");
  drop(cpu, s);
  ok = is_block_free(g) && is_block_free(p) && is_block_free(c) && is_block_free(px);
  expect(ok && colors_are(t, 2, 2, two_rgba), "INDEX8: format, palette and colours go with their surface");
  drop(cpu, t);

  uint64_t top = 0;
  size_t entries = 0;
  for (int i = 0; i < 5000; i++) {
    if (i == 2200) {
      top = c_heap_top;
      entries = sdl_nhandles;
    }
    bmp8(2);
    s = load(cpu, i & 1 ? disk(cpu, 0) : memory(cpu, 0), 1);
    drop(cpu, s);
  }
  expect(c_heap_top == top && sdl_nhandles == entries && !sdl_indexed,
         "after 2,200 loads and frees, 2,800 more grow neither the heap nor the handle table");
}

static void colours(guest_cpu *cpu)
{
  uint64_t s = blank(cpu, 1, 1, BGR24, 0);
  int ok = call(cpu, rt_sdl_SDL_MapRGB, format_at(s), arg(0x11), arg(0x22), arg(0x33), 0) == 0x112233;
  ok = ok && call(cpu, rt_sdl_SDL_MapRGBA, format_at(s), arg(0x11), arg(0x22), arg(0x33), arg(0x44)) == 0x112233;
  expect(ok, "BGR24: SDL_MapRGB and SDL_MapRGBA");
  drop(cpu, s);

  s = blank(cpu, 1, 1, INDEX8, 5);
  static const uint8_t five[20] = {10, 10, 10, 255, 20, 10, 10, 255, 10, 10, 10, 255, 0, 0, 0, 255, 15, 10, 10, 255};
  memcpy(rt_ptr(colors_at(s), 20), five, 20);
  static const struct {
    uint8_t r, g, b;
    uint32_t index;
  } near[] = {{10, 10, 10, 0},  /* 0 and 2 are the same: the first */
              {18, 10, 10, 1},  /* 64, 4, 64, 524, 9 */
              {17, 10, 10, 4},  /* 49, 9, 49, 489, 4 */
              {4, 4, 4, 3},     /* 108, 328, 108, 48, 193 */
              {5, 5, 5, 0},     /* 75, 275, 75, 75, 150: the first of three */
              {255, 255, 255, 1}}; /* the largest: 235^2 + 2 * 245^2 against 240^2 and 245^2 + 2 * 245^2 */
  ok = 1;
  for (size_t i = 0; i < sizeof near / sizeof near[0]; i++) {
    ok = ok && call(cpu, rt_sdl_SDL_MapRGB, format_at(s), near[i].r, near[i].g, near[i].b, 0) == near[i].index;
    ok = ok && call(cpu, rt_sdl_SDL_MapRGBA, format_at(s), near[i].r, near[i].g, near[i].b, 7) == near[i].index;
  }
  expect(ok, "INDEX8: SDL_MapRGB and SDL_MapRGBA give the first of the nearest colours");
  static const uint8_t green[20] = {0, 0, 0, 255, 0, 100, 0, 255, 0, 0, 100, 255, 0, 0, 0, 255, 0, 0, 0, 255};
  memcpy(rt_ptr(colors_at(s), 20), green, 20);
  ok = call(cpu, rt_sdl_SDL_MapRGB, format_at(s), 0, 90, 0, 0) == 1;         /* 8100, 100, 18100 */
  ok = ok && call(cpu, rt_sdl_SDL_MapRGB, format_at(s), 0, 0, 90, 0) == 2;   /* 8100, 18100, 100 */
  ok = ok && call(cpu, rt_sdl_SDL_MapRGB, format_at(s), 0, 90, 80, 0) == 1;  /* 14500, 6500, 8500 */
  ok = ok && call(cpu, rt_sdl_SDL_MapRGB, format_at(s), 0, 40, 0, 0) == 0;   /* 1600, 3600, 11600 */
  expect(ok, "INDEX8: green and blue count as red does");
  memcpy(rt_ptr(colors_at(s), 20), five, 20);

  static const struct {
    uint32_t pixel;
    uint8_t c[4];
  } six[6] = {{0x44112233, {0x11, 0x22, 0x33, 0x44}}, {0x44332211, {0x11, 0x22, 0x33, 0x44}},
              {0x44112233, {0x11, 0x22, 0x33, 255}},  {0x44332211, {0x11, 0x22, 0x33, 255}},
              {0x44112233, {0x11, 0x22, 0x33, 255}},  {4, {15, 10, 10, 255}}};
  uint64_t b = blank(cpu, 1, 1, BGR24, 0);
  for (int i = 0; i < 6; i++) {
    const uint64_t t = i < 4 ? make(cpu, 1, 1, formats[i]) : 0, f = format_at(t ? t : i == 4 ? b : s);
    if (t)
      drop(cpu, t); /* a shared block outlives its surfaces */
    memset(rt_ptr(OUT, 8), 7, 8);
    cpu->x[5] = OUT + 3;
    call(cpu, rt_sdl_SDL_GetRGBA, GARBAGE | six[i].pixel, f, OUT, OUT + 1, OUT + 2);
    ok = bytes_are(OUT, six[i].c, 4);
    call(cpu, rt_sdl_SDL_GetRGB, GARBAGE | six[i].pixel, f, OUT + 4, OUT + 5, OUT + 6);
    ok = ok && bytes_are(OUT + 4, six[i].c, 3) && g_ld8(OUT + 7, 0) == 7;
    expect_for(ok, names[i], "SDL_GetRGBA and SDL_GetRGB");
  }
  static const uint8_t zeros[4] = {0};
  memset(rt_ptr(OUT, 4), 7, 4);
  cpu->x[5] = OUT + 3;
  call(cpu, rt_sdl_SDL_GetRGBA, 5, format_at(s), OUT, OUT + 1, OUT + 2);
  ok = bytes_are(OUT, zeros, 4);
  memset(rt_ptr(OUT, 4), 7, 4);
  call(cpu, rt_sdl_SDL_GetRGB, 0x100, format_at(s), OUT, OUT + 1, OUT + 2);
  expect(ok && bytes_are(OUT, zeros, 3), "INDEX8: an index without a colour gives 0");
  drop(cpu, b);
  drop(cpu, s);
}

static uint64_t blit(guest_cpu *cpu, uint64_t s, uint64_t d, int32_t x, int32_t y)
{
  g_st32(RECT_D, (uint32_t)x, 0);
  g_st32(RECT_D + 4, (uint32_t)y, 0);
  return call(cpu, rt_sdl_SDL_UpperBlit, s, 0, d, RECT_D, 0);
}

static uint64_t key(guest_cpu *cpu, uint64_t s, int flag, uint32_t k)
{
  return call(cpu, rt_sdl_SDL_SetColorKey, s, arg(flag), GARBAGE | k, 0, 0);
}

static void fill(guest_cpu *cpu, uint64_t s, uint32_t color)
{
  call(cpu, rt_sdl_SDL_FillRect, s, 0, GARBAGE | color, 0, 0);
}

static void poke(uint64_t at, const void *bytes, size_t n)
{
  memcpy(rt_ptr(at, n), bytes, n);
}

static void surface_calls(guest_cpu *cpu)
{
  /* Fills: 3x2, a pitch of 12 (9 and 3 of padding) and 4 (3 and 1). */
  uint64_t s = blank(cpu, 3, 2, BGR24, 0);
  g_st32(RECT_S, 1, 0);
  g_st32(RECT_S + 4, 1, 0);
  g_st32(RECT_S + 8, 9, 0);
  g_st32(RECT_S + 12, 9, 0);
  static const uint8_t fill24[24] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x33, 0x22, 0x11, 0x33, 0x22, 0x11};
  int ok = call(cpu, rt_sdl_SDL_FillRect, s, RECT_S, GARBAGE | 0x99112233, 0, 0) == 0;
  expect(ok && is(s, BGR24, 3, 2, 12, fill24), "BGR24: SDL_FillRect writes 3 bytes a pixel, clipped, and no padding");
  ok = call(cpu, rt_sdl_SDL_LockSurface, s, 0, 0, 0, 0) == 0 && field(s, 48) == 1;
  call(cpu, rt_sdl_SDL_UnlockSurface, s, 0, 0, 0, 0);
  drop(cpu, s);
  s = blank(cpu, 3, 2, INDEX8, 2);
  static const uint8_t fill8[8] = {0, 0, 0, 0, 0, 0x33, 0x33, 0};
  call(cpu, rt_sdl_SDL_FillRect, s, RECT_S, GARBAGE | 0x99112233, 0, 0);
  expect(ok && is(s, INDEX8, 3, 2, 4, fill8), "INDEX8: SDL_FillRect writes the low byte");
  drop(cpu, s);

  /* 112233 and 445566 from each new format to each of the five, blend mode NONE at first. An X byte is written as 0. */
  static const uint8_t to[5][8] = {{0x33, 0x22, 0x11, 255, 0x66, 0x55, 0x44, 255},
                                   {0x11, 0x22, 0x33, 255, 0x44, 0x55, 0x66, 255},
                                   {0x33, 0x22, 0x11, 0, 0x66, 0x55, 0x44, 0},
                                   {0x11, 0x22, 0x33, 0, 0x44, 0x55, 0x66, 0},
                                   {0x33, 0x22, 0x11, 0x66, 0x55, 0x44, 0, 0}};
  static const uint8_t px24[6] = {0x33, 0x22, 0x11, 0x66, 0x55, 0x44}, px8[2] = {0, 1};
  for (int i = 0; i < 2; i++) {
    const uint64_t from = make(cpu, 2, 1, i ? INDEX8 : BGR24);
    poke(pixels(from), i ? px8 : px24, i ? 2 : 6);
    ok = 1;
    for (int k = 0; k < 5; k++) {
      const uint32_t df = k < 4 ? formats[k] : BGR24;
      const uint64_t d = make(cpu, 2, 1, df);
      if (k < 4)
        fill(cpu, d, 0x77777777);
      ok = ok && blit(cpu, from, d, 0, 0) == 0 && is(d, df, 2, 1, 8, to[k]);
      drop(cpu, d);
    }
    expect_for(ok, names[4 + i], "blits to the five other formats, alpha 255");

    /* Mods: 0x44 * 128 / 255 = 34 (0x22), 0x55 * 255 / 255, 0x66 * 0; alpha 255 * 100 / 255 = 100. BLEND over 200:
     * (34 * 100 + 200 * 155 + 127) / 255 = 135, (85 * 100 + 31000 + 127) / 255 = 155, (0 + 31127) / 255 = 122, and
     * alpha 100 + 200 * 155 / 255 = 221. */
    call(cpu, rt_sdl_SDL_SetSurfaceColorMod, from, arg(128), arg(255), arg(0), 0);
    call(cpu, rt_sdl_SDL_SetSurfaceAlphaMod, from, arg(100), 0, 0, 0);
    call(cpu, rt_sdl_SDL_SetSurfaceBlendMode, from, arg(BLEND), 0, 0, 0);
    const uint64_t d = make(cpu, 1, 1, ARGB);
    fill(cpu, d, 0xc8c8c8c8);
    blit(cpu, from, d, -1, 0);
    static const uint8_t mixed[4] = {122, 155, 135, 221};
    expect_for(is(d, ARGB, 1, 1, 4, mixed), names[4 + i], "a blit with the mods and BLEND, clipped at the left");
    drop(cpu, d);
    drop(cpu, from);
  }

  /* BGR24 as a destination has alpha 255, which is not written: 0x40 with alpha 0x80 over 200 is
   * (64 * 128 + 200 * 127 + 127) / 255 = 132. */
  uint64_t from = make(cpu, 1, 1, ARGB), d = make(cpu, 2, 1, BGR24);
  fill(cpu, from, 0x80404040);
  fill(cpu, d, 0xc8c8c8);
  blit(cpu, from, d, 1, 0);
  static const uint8_t half[8] = {200, 200, 200, 132, 132, 132, 0, 0};
  expect(is(d, BGR24, 2, 1, 8, half), "BGR24: blended onto, 3 bytes a pixel");
  drop(cpu, from);
  drop(cpu, d);
  s = make(cpu, 3, 1, BGR24);
  static const uint8_t abc[9] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i'};
  poke(pixels(s), abc, 9);
  blit(cpu, s, s, 1, 0);
  expect(is(s, BGR24, 3, 1, 12, "abcabcdef\0\0"), "BGR24: a blit onto itself");

  /* The key: the pixel's 24 bits against all 32 of the key. 'c' 'b' 'a' is 0x636261. */
  poke(pixels(s), abc, 9);
  d = make(cpu, 3, 1, XRGB);
  key(cpu, s, 1, 0x666564);
  blit(cpu, s, d, 0, 0);
  ok = is(d, XRGB, 3, 1, 12, "abc\0\0\0\0\0ghi");
  key(cpu, s, 1, 0x01636261); /* no pixel is that */
  fill(cpu, d, 0);
  blit(cpu, s, d, 0, 0);
  ok = ok && is(d, XRGB, 3, 1, 12, "abc\0def\0ghi");
  expect(ok, "BGR24: the colour key is compared whole in a blit");
  drop(cpu, s);
  s = make(cpu, 3, 1, INDEX8); /* colours 0 and 1, and the same colour again as 1 */
  static const uint8_t px010[3] = {0, 1, 0}, same[4] = {0x11, 0x22, 0x33, 255};
  poke(pixels(s), px010, 3);
  poke(colors_at(s) + 4, same, 4);
  ok = key(cpu, s, 1, 0) == 0;
  fill(cpu, d, 0);
  blit(cpu, s, d, 0, 0);
  static const uint8_t middle[12] = {0, 0, 0, 0, 0x33, 0x22, 0x11, 0};
  ok = ok && is(d, XRGB, 3, 1, 12, middle);
  expect(ok, "INDEX8: the colour key is an index, not a colour");
  ok = key(cpu, s, 1, 2) == UINT32_MAX && key(cpu, s, 0, 2) == UINT32_MAX && key(cpu, s, 0, 0x100) == UINT32_MAX;
  fill(cpu, d, 0);
  blit(cpu, s, d, 0, 0);
  ok = ok && is(d, XRGB, 3, 1, 12, middle) && key(cpu, s, 0, 1) == 0;
  blit(cpu, s, d, 0, 0);
  static const uint8_t every[12] = {0x33, 0x22, 0x11, 0, 0x33, 0x22, 0x11, 0, 0x33, 0x22, 0x11, 0};
  expect(ok && is(d, XRGB, 3, 1, 12, every), "INDEX8: SDL_SetColorKey at or above ncolors gives -1 and changes nothing");
  static const uint8_t red[4] = {0xff, 0, 0, 255};
  poke(colors_at(s) + 4, red, 4);
  blit(cpu, s, d, 0, 0);
  static const uint8_t now_red[12] = {0x33, 0x22, 0x11, 0, 0, 0, 0xff, 0, 0x33, 0x22, 0x11, 0};
  expect(is(d, XRGB, 3, 1, 12, now_red), "INDEX8: a colour the program wrote counts at once");
  drop(cpu, s);
  drop(cpu, d);
}

/* A texture made from s: whether it has this format, blend mode and pixels (R, G, B, A). */
static int texture_is(guest_cpu *cpu, uint64_t s, uint32_t format, int blend, const uint8_t *rgba, size_t n)
{
  const uint64_t h = call(cpu, rt_sdl_SDL_CreateTextureFromSurface, ren, s, 0, 0, 0);
  const sdl_texture *t = sdl_get(h, SDL_K_TEXTURE, "texture_is", 0);
  const int ok = t->format == format && t->blend == blend && t->mod == 77 && t->cmod[1] == 88 &&
                 !memcmp(t->rgba, rgba, n);
  if (!ok)
    printf("     0x%08x blend %d mods %d %d: %02x %02x %02x %02x\n", (unsigned)t->format, t->blend, t->mod, t->cmod[1],
           t->rgba[0], t->rgba[1], t->rgba[2], t->rgba[3]);
  call(cpu, rt_sdl_SDL_DestroyTexture, h, 0, 0, 0, 0);
  return ok;
}

static void textures(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_Init, 0x20, 0, 0, 0, 0);
  win = call(cpu, rt_sdl_SDL_CreateWindow, 0, 0, 0, 1280, 720);
  ren = call(cpu, rt_sdl_SDL_CreateRenderer, win, 0, 0, 0, 0);
  static const uint8_t px24[9] = {0x33, 0x22, 0x11, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11}, px8[3] = {0, 1, 0};
  static const uint8_t plain[12] = {0x11, 0x22, 0x33, 255, 0x44, 0x55, 0x66, 255, 0x11, 0x22, 0x33, 255};
  static const uint8_t holes[12] = {0x11, 0x22, 0x33, 0, 0x44, 0x55, 0x66, 255, 0x11, 0x22, 0x33, 0};
  for (int i = 0; i < 2; i++) {
    const uint64_t s = make(cpu, 3, 1, i ? INDEX8 : BGR24);
    poke(pixels(s), i ? px8 : px24, i ? 3 : 9);
    call(cpu, rt_sdl_SDL_SetSurfaceAlphaMod, s, arg(77), 0, 0, 0);
    call(cpu, rt_sdl_SDL_SetSurfaceColorMod, s, arg(1), arg(88), arg(2), 0);
    expect_for(texture_is(cpu, s, XRGB, NONE, plain, 12), names[4 + i], "SDL_CreateTextureFromSurface: XRGB8888, the mods");
    call(cpu, rt_sdl_SDL_LockSurface, s, 0, 0, 0, 0);
    key(cpu, s, 1, i ? 0 : 0x99112233); /* by R, G and B here: the high byte does not count */
    expect_for(texture_is(cpu, s, ARGB, BLEND, holes, 12), names[4 + i], "with a colour key: ARGB8888, alpha 0 there, BLEND");
    drop(cpu, s);
  }
}

static uint64_t indexed; /* a 2x1 INDEX8 surface with 2 colours, for the stops */

static void to_index8(guest_cpu *cpu) { blit(cpu, make(cpu, 1, 1, ARGB), indexed, 0, 0); }
static void texture_24(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_CreateTexture, ren, BGR24, 0, 4, 4); }
static void texture_8(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_CreateTexture, ren, INDEX8, 0, 4, 4); }
static void surface_24(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_CreateRGBSurfaceWithFormat, 0, 1, 1, 24, BGR24); }
static void surface_8(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_CreateRGBSurfaceWithFormat, 0, 1, 1, 8, INDEX8); }
static void depth_24(guest_cpu *cpu)
{
  cpu->x[5] = 0xff00;
  cpu->x[6] = 0xff;
  cpu->x[7] = 0;
  call(cpu, rt_sdl_SDL_CreateRGBSurface, 0, 1, 1, 24, 0xff0000);
}
static void new_palette(guest_cpu *cpu)
{
  g_st64(format_at(indexed) + 8, MEM, 0);
  fill(cpu, indexed, 0);
}
static void no_palette(guest_cpu *cpu)
{
  g_st64(format_at(indexed) + 8, 0, 0);
  drop(cpu, indexed);
}
static void new_colors(guest_cpu *cpu)
{
  g_st64(palette_at(indexed) + 8, MEM, 0);
  call(cpu, rt_sdl_SDL_LockSurface, indexed, 0, 0, 0, 0);
}
static void no_colors(guest_cpu *cpu)
{
  g_st32(palette_at(indexed), 0, 0);
  call(cpu, rt_sdl_SDL_MapRGB, format_at(indexed), 0, 0, 0, 0);
}
static void colors_257(guest_cpu *cpu)
{
  g_st32(palette_at(indexed), 257, 0);
  key(cpu, indexed, 0, 0);
}
static void new_pitch(guest_cpu *cpu)
{
  g_st32(indexed + 24, 8, 0);
  fill(cpu, indexed, 0);
}
static void clear_alpha(guest_cpu *cpu)
{
  (void)cpu;
  g_st8(colors_at(indexed) + 7, 0, 0);
}
static void alpha_blit(guest_cpu *cpu) { clear_alpha(cpu); blit(cpu, indexed, make(cpu, 2, 1, ARGB), 0, 0); }
static void alpha_texture(guest_cpu *cpu)
{
  clear_alpha(cpu);
  call(cpu, rt_sdl_SDL_CreateTextureFromSurface, ren, indexed, 0, 0, 0);
}
static void alpha_map(guest_cpu *cpu) { clear_alpha(cpu); call(cpu, rt_sdl_SDL_MapRGBA, format_at(indexed), 0, 0, 0, 0); }
static void alpha_get(guest_cpu *cpu) { clear_alpha(cpu); call(cpu, rt_sdl_SDL_GetRGB, 0, format_at(indexed), OUT, OUT, OUT); }
static void alpha_convert(guest_cpu *cpu)
{
  clear_alpha(cpu);
  call(cpu, rt_sdl_SDL_ConvertSurfaceFormat, indexed, ARGB, 0, 0, 0);
}
static void index_blit(guest_cpu *cpu) { fill(cpu, indexed, 2); blit(cpu, indexed, make(cpu, 2, 1, BGR24), 0, 0); }
static void index_below(guest_cpu *cpu) /* in the second row, 4 bytes on */
{
  const uint64_t s = make(cpu, 2, 2, INDEX8);
  g_st8(pixels(s) + 5, 2, 0);
  blit(cpu, s, make(cpu, 2, 2, ARGB), 0, 0);
}
static void index_texture(guest_cpu *cpu)
{
  fill(cpu, indexed, 2);
  call(cpu, rt_sdl_SDL_CreateTextureFromSurface, ren, indexed, 0, 0, 0);
}
static void index_convert(guest_cpu *cpu)
{
  g_st8(pixels(indexed) + 1, 255, 0);
  call(cpu, rt_sdl_SDL_ConvertSurface, indexed, format_at(make(cpu, 1, 1, XBGR)), 0, 0, 0);
}
static void key_convert(guest_cpu *cpu)
{
  key(cpu, indexed, 1, 1);
  g_st32(palette_at(indexed), 1, 0);
  call(cpu, rt_sdl_SDL_ConvertSurfaceFormat, indexed, XRGB, 0, 0, 0);
}
static void locked_blit(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_LockSurface, indexed, 0, 0, 0, 0);
  blit(cpu, indexed, make(cpu, 2, 1, ARGB), 0, 0);
}
static void old_format_map(guest_cpu *cpu)
{
  const uint64_t f = format_at(indexed);
  drop(cpu, indexed);
  call(cpu, rt_sdl_SDL_MapRGB, f, 0, 0, 0, 0);
}
static void old_format_get(guest_cpu *cpu)
{
  const uint64_t f = format_at(indexed);
  drop(cpu, indexed);
  call(cpu, rt_sdl_SDL_GetRGBA, 0, f, OUT, OUT, OUT);
}
static void old_format_convert(guest_cpu *cpu)
{
  const uint64_t f = format_at(indexed);
  drop(cpu, indexed);
  call(cpu, rt_sdl_SDL_ConvertSurface, make(cpu, 1, 1, ARGB), f, 0, 0, 0);
}
static void null_format_get(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_GetRGB, 0, 0, OUT, OUT, OUT); }
static void convert_to_8(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_ConvertSurface, make(cpu, 1, 1, ARGB), format_at(indexed), 0, 0, 0);
}
static void convert_to_24(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_ConvertSurfaceFormat, indexed, BGR24, 0, 0, 0); }

static void surface_stops(guest_cpu *cpu)
{
  static const struct {
    void (*fn)(guest_cpu *);
    const char *what;
  } cases[] = {
      {to_index8, "SDL_UpperBlit: a blit to an INDEX8 surface is not supported"},
      {locked_blit, "SDL_UpperBlit: a blit from or to a locked surface is not supported"},
      {texture_24, "SDL_CreateTexture: pixel format 0x17401803 is not supported"},
      {texture_8, "SDL_CreateTexture: pixel format 0x13000801 is not supported"},
      {surface_24, "SDL_CreateRGBSurfaceWithFormat: pixel format 0x17401803 is not supported"},
      {surface_8, "SDL_CreateRGBSurfaceWithFormat: pixel format 0x13000801 is not supported"},
      {depth_24, "SDL_CreateRGBSurface: a surface depth of 24"},
      {new_palette, "SDL_FillRect: a palette or colors pointer the program changed"},
      {no_palette, "SDL_FreeSurface: a palette or colors pointer the program changed"},
      {new_colors, "SDL_LockSurface: a palette or colors pointer the program changed"},
      {no_colors, "SDL_MapRGB: a palette or colors pointer the program changed, or an ncolors outside 1 to 256"},
      {colors_257, "SDL_SetColorKey: a palette or colors pointer the program changed, or an ncolors outside 1 to 256"},
      {new_pitch, "SDL_FillRect: a surface whose format, w, h, pitch"},
      {alpha_blit, "SDL_UpperBlit: the palette's alpha"},
      {alpha_texture, "SDL_CreateTextureFromSurface: the palette's alpha"},
      {alpha_map, "SDL_MapRGBA: the palette's alpha"},
      {alpha_get, "SDL_GetRGB: the palette's alpha"},
      {alpha_convert, "SDL_ConvertSurfaceFormat: the palette's alpha"},
      {index_blit, "SDL_UpperBlit: a pixel whose index is at or above ncolors"},
      {index_below, "SDL_UpperBlit: a pixel whose index is at or above ncolors"},
      {index_texture, "SDL_CreateTextureFromSurface: a pixel whose index is at or above ncolors"},
      {index_convert, "SDL_ConvertSurface: a pixel whose index is at or above ncolors"},
      {key_convert, "SDL_ConvertSurfaceFormat: a colour key at or above ncolors"},
      {old_format_map, "SDL_MapRGB: a pixel format that is not a surface's"},
      {old_format_get, "SDL_GetRGBA: a pixel format that is not a surface's"},
      {old_format_convert, "SDL_ConvertSurface: a pixel format that is not a surface's"},
      {null_format_get, "SDL_GetRGB: a pixel format that is not a surface's"},
      {convert_to_8, "SDL_ConvertSurface: pixel format 0x13000801 is not supported"},
      {convert_to_24, "SDL_ConvertSurfaceFormat: pixel format 0x17401803 is not supported"}};
  indexed = make(cpu, 2, 1, INDEX8);
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++)
    expect_stop(cpu, cases[i].fn, cases[i].what);

  /* What the program may do: fewer colours, other colours, an alpha above ncolors. */
  g_st32(palette_at(indexed), 1, 0);
  g_st8(colors_at(indexed) + 7, 0, 0);
  const uint64_t d = make(cpu, 2, 1, ARGB);
  static const uint8_t twice[8] = {0x33, 0x22, 0x11, 255, 0x33, 0x22, 0x11, 255};
  const int ok = blit(cpu, indexed, d, 0, 0) == 0 && is(d, ARGB, 2, 1, 8, twice);
  expect(ok, "an ncolors of 1, and an alpha in a colour above it, are accepted");
  drop(cpu, d);
  drop(cpu, indexed);
}

/* ---- Conversions */

/* The pixel r, g, b, a of a surface in one of the 32-bit formats, or r, g, b in BGR24. */
static void set(uint64_t s, int x, int format, const uint8_t *c)
{
  const uint8_t rgb[4] = {c[0], c[1], c[2], c[3]}, bgra[4] = {c[2], c[1], c[0], c[3]};
  if (format == 4)
    poke(pixels(s) + (uint64_t)x * 3, bgra, 3);
  else
    poke(pixels(s) + (uint64_t)x * 4, format % 2 ? rgb : bgra, 4);
}

static void conversions(guest_cpu *cpu)
{
  static const uint8_t one[4] = {0x11, 0x22, 0x33, 0x99}, other[4] = {0x44, 0x55, 0x66, 0x77};
  static const uint8_t px8[2] = {0, 1};
  static const uint32_t key_of_one[6] = {0x00112233, 0x00332211, 0xee112233, 0xee332211, 0x00112233, 0};
  /* The two pixels in each format, but for their alpha. */
  static const uint32_t want[4][2] = {{0x112233, 0x445566}, {0x332211, 0x665544}, {0x112233, 0x445566},
                                      {0x332211, 0x665544}};
  for (int i = 0; i < 6; i++) {
    int ok = 1;
    for (int k = 0; k < 4; k++)
      for (int keyed = 0; keyed < 2; keyed++)
        for (int mod = 0; mod < 2; mod++) {
          const uint64_t s = make(cpu, 2, 1, i < 4 ? formats[i] : i == 4 ? BGR24 : INDEX8);
          if (i == 5) {
            poke(pixels(s), px8, 2);
          } else {
            set(s, 0, i, one);
            set(s, 1, i, other);
          }
          if (keyed)
            key(cpu, s, 1, key_of_one[i]);
          call(cpu, rt_sdl_SDL_SetSurfaceColorMod, s, arg(1), arg(2), arg(3), 0);
          if (mod)
            call(cpu, rt_sdl_SDL_SetSurfaceAlphaMod, s, arg(200), 0, 0, 0);
          call(cpu, rt_sdl_SDL_SetSurfaceBlendMode, s, arg(i < 2 ? NONE : BLEND), 0, 0, 0); /* does not count */
          call(cpu, rt_sdl_SDL_LockSurface, s, 0, 0, 0, 0);                              /* nor does a lock */
          g_st64(s + 40, 5, 0); /* userdata */
          uint64_t d;
          if (mod) {
            const uint64_t like = make(cpu, 1, 1, formats[k]);
            d = call(cpu, rt_sdl_SDL_ConvertSurface, s, format_at(like), arg(0x1234), 0, 0);
            drop(cpu, like);
          } else {
            d = call(cpu, rt_sdl_SDL_ConvertSurfaceFormat, s, GARBAGE | formats[k], arg(-1), 0, 0);
          }
          const uint32_t a0 = k >= 2 || keyed ? 0 : i < 2 ? 0x99 : 0xff, a1 = k >= 2 ? 0 : i < 2 ? 0x77 : 0xff;
          ok = ok && d && d != s && format_at(d) != 0 && field(format_at(d), 0) == formats[k] && field(d, 16) == 2 &&
               field(d, 20) == 1 && field(d, 48) == 0 && g_ld64(d + 40, 0) == 0 && field(d, 88) == 1;
          ok = ok && field(pixels(d), 0) == (want[k][0] | a0 << 24) && field(pixels(d), 4) == (want[k][1] | a1 << 24);
          const sdl_surface *n = sdl_get_surface(d, "conversions", 0);
          ok = ok && n->mod == (mod ? 200 : 255) && n->cmod[0] == 1 && n->cmod[1] == 2 && n->cmod[2] == 3;
          ok = ok && n->keyed == (keyed && k >= 2) && (!n->keyed || n->key == want[k][0]);
          /* BLEND: to alpha from alpha or a key; or an alpha mod. */
          ok = ok && n->blend == ((k < 2 && (i < 2 || keyed)) || mod ? BLEND : NONE);
          drop(cpu, s);
          drop(cpu, d);
        }
    expect_for(ok, names[i], "converted to the four formats, with and without a key and an alpha mod");
  }
  uint64_t s = make(cpu, 1, 1, ARGB);
  int ok = !call(cpu, rt_sdl_SDL_ConvertSurface, 0, format_at(s), 0, 0, 0) &&
           !call(cpu, rt_sdl_SDL_ConvertSurface, s, 0, 0, 0, 0) &&
           !call(cpu, rt_sdl_SDL_ConvertSurfaceFormat, 0, ARGB, 0, 0, 0);
  expect(ok, "conversions of a NULL surface, or to a NULL format, give NULL");
  drop(cpu, s);
  s = make(cpu, 0, 3, ABGR);
  const uint64_t d = call(cpu, rt_sdl_SDL_ConvertSurfaceFormat, s, XRGB, 0, 0, 0);
  expect(d && field(d, 16) == 0 && field(d, 20) == 3 && !pixels(d), "a surface without pixels converts");
  drop(cpu, s);
  drop(cpu, d);

  /* 2x2 of 4 bytes: a block of 16. A second conversion gets the first one's block; the 16 bytes after it must stay. */
  s = make(cpu, 2, 2, BGR24);
  static const uint8_t rows[16] = {1, 2, 3, 4, 5, 6, 0, 0, 7, 8, 9, 10, 11, 12, 0, 0};
  static const uint8_t made_of[16] = {1, 2, 3, 0, 4, 5, 6, 0, 7, 8, 9, 0, 10, 11, 12, 0};
  poke(pixels(s), rows, 16);
  uint64_t e = call(cpu, rt_sdl_SDL_ConvertSurfaceFormat, s, XRGB, 0, 0, 0);
  const uint64_t at = pixels(e);
  drop(cpu, e);
  uint8_t before[16], guard[16];
  memcpy(before, rt_ptr(at + 16, 16), 16);
  memset(guard, 0x5a, 16);
  poke(at + 16, guard, 16);
  e = call(cpu, rt_sdl_SDL_ConvertSurfaceFormat, s, XRGB, 0, 0, 0);
  ok = pixels(e) == at && is(e, XRGB, 2, 2, 8, made_of) && bytes_are(at + 16, guard, 16);
  poke(at + 16, before, 16);
  expect(ok, "two rows convert, and nothing is written after them");
  drop(cpu, s);
  drop(cpu, e);
}

/* ---- WAV files */

static void chunk(const char *name, uint32_t length)
{
  pbytes(name, 4);
  p32(length);
}

static void format_chunk(uint32_t length, unsigned tag, unsigned channels, uint32_t rate, unsigned block, unsigned bits)
{
  chunk("fmt ", length);
  p16(tag);
  p16(channels);
  p32(rate);
  p32(0xeeeeeeee); /* the byte rate does not count */
  p16(block);
  p16(bits);
}

static void riff(void)
{
  file_n = 0;
  chunk("RIFF", 0);
  pbytes("WAVE", 4);
}

/* Ends a file: its RIFF length is all but its first 8 bytes. */
static void riff_end(void)
{
  w32(4, (uint32_t)file_n - 8);
}

static const uint8_t sound[] = {1, 2, 3, 4, 5, 6, 7, 0x80, 9, 10, 11, 12, 13, 14, 15, 16, 17};

/* A whole file with n bytes of sound. */
static void wav(unsigned tag, unsigned channels, uint32_t rate, unsigned block, unsigned bits, uint32_t n)
{
  riff();
  format_chunk(16, tag, channels, rate, block, bits);
  chunk("data", n);
  pbytes(sound, n);
  if (n & 1)
    file[file_n++] = 0xee;
  riff_end();
}

static uint64_t load_wav(guest_cpu *cpu, uint64_t rw, int freesrc)
{
  memset(rt_ptr(SPEC, 0x60), 0xaa, 0x60);
  return call(cpu, rt_sdl_SDL_LoadWAV_RW, rw, arg(freesrc), SPEC, BUF, LEN);
}

/* Whether the last load gave this sound, which is then freed. */
static int heard(guest_cpu *cpu, const void *want, uint32_t n)
{
  const uint64_t p = g_ld64(BUF, 0);
  const int ok = n ? p && field(LEN, 0) == n && bytes_are(p, want, n) : !p && field(LEN, 0) == 0;
  if (!ok)
    printf("     %u bytes at 0x%llx\n", (unsigned)field(LEN, 0), (unsigned long long)p);
  call(cpu, rt_sdl_SDL_FreeWAV, p, 0, 0, 0, 0);
  return ok;
}

/* Loads the file from disk, from memory and from the middle of a stream; whether each gives this sound, with this spec,
 * and leaves the stream at end, counted from the file's start. */
static int plays(guest_cpu *cpu, const uint8_t *spec, const void *want, uint32_t n, size_t end)
{
  int ok = 1;
  for (int i = 0; i < 4; i++) {
    const size_t before = i >= 2 ? 5 : 0;
    memmove(file + before, file, file_n);
    memset(file, 'R', before);
    file_n += before;
    const uint64_t rw = i % 2 ? memory(cpu, (int64_t)before) : disk(cpu, (int64_t)before);
    ok = ok && load_wav(cpu, rw, 0) == SPEC && heard(cpu, want, n) && !closed(rw) && tell(cpu, rw) == before + end;
    ok = ok && (!spec || bytes_are(SPEC, spec, 32));
    if (!ok)
      printf("     load %d: at %llu, not %llu\n", i, (unsigned long long)tell(cpu, rw), (unsigned long long)(before + end));
    shut(cpu, rw);
    file_n -= before;
    memmove(file, file + before, file_n);
  }
  return ok;
}

/* Whether the file gives NULL, 0 bytes and an untouched spec, and freesrc closes. */
static int silent(guest_cpu *cpu)
{
  int ok = 1;
  uint8_t untouched[32];
  memset(untouched, 0xaa, sizeof untouched);
  for (int i = 0; i < 2; i++) {
    const uint64_t rw = file_n && i ? memory(cpu, 0) : disk(cpu, 0);
    ok = ok && load_wav(cpu, rw, 1) == 0 && heard(cpu, NULL, 0) && closed(rw) && bytes_are(SPEC, untouched, 32);
  }
  return ok;
}

/* freq, format, channels, silence, samples 4096, a gap, size, a gap, callback, userdata: the numbers little-endian. */
#define SPEC_OF(freq_low, freq_high, format_low, format_high, channels, silence)                                      \
  {freq_low, freq_high, 0, 0, format_low, format_high, channels, silence, 0, 0x10}

static void sounds(guest_cpu *cpu)
{
  static const uint8_t u8[32] = SPEC_OF(0x40, 0x1f, 0x08, 0x00, 1, 0x80);  /* 8000 = 0x1f40 */
  static const uint8_t s16[32] = SPEC_OF(0x44, 0xac, 0x10, 0x80, 2, 0);    /* 44100 = 0xac44 */
  static const uint8_t s32[32] = SPEC_OF(0x80, 0xbb, 0x20, 0x80, 1, 0);    /* 48000 = 0xbb80 */
  static const uint8_t f32[32] = SPEC_OF(0x80, 0xbb, 0x20, 0x81, 1, 0);
  static const uint8_t s24[32] = SPEC_OF(0x80, 0xbb, 0x20, 0x80, 2, 0);
  wav(1, 1, 8000, 1, 8, 7);
  expect(plays(cpu, u8, sound, 7, 52), "8 bits, mono, 7 bytes (odd): the sound, and the 32 bytes of its spec");
  wav(1, 1, 8000, 0, 8, 7);
  expect(plays(cpu, u8, sound, 7, 52), "a block size of 0 counts as 1");
  wav(1, 2, 44100, 4, 16, 11);
  expect(plays(cpu, s16, sound, 8, 56), "16 bits, stereo, 11 bytes: 2 whole blocks");
  wav(1, 1, 48000, 4, 32, 8);
  expect(plays(cpu, s32, sound, 8, 52), "32 bits");
  wav(3, 1, 48000, 4, 32, 8);
  expect(plays(cpu, f32, sound, 8, 52), "32-bit floats");
  /* 2 blocks of 2 samples: 1 2 3, 4 5 6, 7 0x80 9, 10 11 12. */
  static const uint8_t wide[] = {0, 1, 2, 3, 0, 4, 5, 6, 0, 7, 0x80, 9, 0, 10, 11, 12};
  wav(1, 2, 48000, 6, 24, 17);
  expect(plays(cpu, s24, wide, 16, 62), "24 bits, 17 bytes: 2 blocks, as 32 bits with a low byte of 0");
  wav(1, 2, 48000, 6, 24, 5);
  expect(plays(cpu, s24, NULL, 0, 50), "no whole block: NULL and 0 bytes, and the call succeeds");
  wav(1, 2, 44100, 4, 16, 0);
  expect(plays(cpu, s16, NULL, 0, 44), "an empty data chunk");
  wav(1, 255, 0x7fffffff, 255, 8, 4);
  expect(plays(cpu, NULL, NULL, 0, 48), "255 channels and a rate of 2^31 - 1");

  /* The extensible header: 40 bytes, 22 of them extra: valid bits, the channels' mask, the GUID. */
  static const uint8_t extra[24] = {22, 0, 16, 0, 3, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0x10, 0, 0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71};
  for (int k = 0; k < 2; k++) {
    riff();
    format_chunk(40, 0xfffe, k ? 1 : 2, k ? 48000 : 44100, 4, k ? 32 : 16);
    pbytes(extra, 24);
    file[44] = k ? 3 : 1; /* 12 + 8 + 24 */
    chunk("data", 8);
    pbytes(sound, 8);
    riff_end();
    expect(plays(cpu, k ? f32 : s16, sound, 8, 76), k ? "the extensible header, floats" : "the extensible header, 16 bits");
  }
  file[45] = 1;
  expect_for(silent(cpu), "NULL", "a tag of 0x103 in the GUID");
  file[45] = 0;
  file[59] = 0x70;
  expect_for(silent(cpu), "NULL", "another GUID");
  file[59] = 0x71;
  file[36] = 21;
  expect_for(silent(cpu), "NULL", "21 extra bytes");
  file[36] = 22;
  expect(load_wav(cpu, disk(cpu, 0), 1) == SPEC && heard(cpu, sound, 8), "and it loads again without those changes");

  /* Chunks of no interest, one of odd length with its padding, a second fmt and a second data. */
  riff();
  chunk("LIST", 3);
  pbytes("abc\356", 4);
  format_chunk(18, 1, 1, 8000, 1, 8);
  p16(0);
  chunk("fact", 4);
  p32(1);
  format_chunk(16, 7, 0, 0, 0, 0);
  chunk("data", 3);
  const size_t sound_at = file_n;
  pbytes(sound, 4);
  chunk("data", 2);
  pbytes("zz", 2);
  chunk("LIST", 0);
  riff_end();
  expect(plays(cpu, u8, sound, 3, file_n), "other chunks before, between and after; the first fmt and data count");
  w32(4, 0);
  expect(plays(cpu, u8, sound, 3, sound_at + 3), "a RIFF length of 0: the stream is left after the data chunk");
}

static void lengths(guest_cpu *cpu)
{
  /* 12, fmt to 36, data's header to 44, 8 bytes of sound to 52. */
  wav(1, 1, 8000, 1, 8, 8);
  w32(4, 36 - 8 + 1);
  expect(plays(cpu, NULL, sound, 8, 37), "a RIFF length that ends 1 byte into the data chunk: it is used whole");
  w32(4, 36 - 8);
  expect_for(silent(cpu), "NULL", "a RIFF length that ends just before it");
  w32(4, 1000);
  uint64_t rw = disk(cpu, 0);
  int ok = load_wav(cpu, rw, 0) == SPEC && heard(cpu, sound, 8) && tell(cpu, rw) == 1008;
  shut(cpu, rw);
  rw = memory(cpu, 0);
  ok = ok && load_wav(cpu, rw, 0) == SPEC && heard(cpu, sound, 8) && tell(cpu, rw) == 52;
  shut(cpu, rw);
  expect(ok, "a RIFF length past the end: a file is left there, memory at its end");
  riff_end();
  w32(40, 0xffffffff);
  expect(plays(cpu, NULL, sound, 8, 52), "a data length of 2^32 - 1: the bytes that are there");
  w32(4, 0xffffffff);
  rw = disk(cpu, 0);
  ok = load_wav(cpu, rw, 0) == SPEC && heard(cpu, sound, 8) && tell(cpu, rw) == UINT64_C(0x100000007);
  shut(cpu, rw);
  expect(ok, "and both");
  wav(1, 1, 8000, 1, 8, 8);
  w32(16, 0xffffffff); /* the next chunk would be 4 GiB on */
  expect_for(silent(cpu), "NULL", "a fmt chunk of 2^32 - 1 bytes");
  w32(4, 0);
  expect_for(silent(cpu), "NULL", "and an unknown RIFF length");

  /* WAVE without RIFF: the first chunk is at byte 4 of the stream, wherever it stands. */
  file_n = 0;
  pbytes("WAVE", 4);
  format_chunk(16, 1, 1, 8000, 1, 8);
  chunk("data", 3);
  pbytes(sound, 3);
  pbytes("WAVE", 4);
  ok = 1;
  for (int i = 0; i < 4; i++) {
    const int64_t from = i & 2 ? 39 : 0;
    rw = i & 1 ? memory(cpu, from) : disk(cpu, from);
    ok = ok && load_wav(cpu, rw, 0) == SPEC && heard(cpu, sound, 3) && tell(cpu, rw) == 39;
    shut(cpu, rw);
  }
  expect(ok, "WAVE without RIFF: the first chunk is at byte 4 of the stream, even from byte 39");

  /* Cut at every byte: once all of the data chunk's header is there it is a sound, of the bytes that are there. */
  wav(1, 1, 8000, 1, 8, 7);
  const size_t all = file_n;
  ok = 1;
  for (file_n = 0; file_n <= all; file_n++) {
    const uint32_t n = file_n < 44 ? 0 : file_n > 51 ? 7 : (uint32_t)file_n - 44;
    if (file_n < 44)
      ok = ok && silent(cpu);
    else
      ok = ok && load_wav(cpu, disk(cpu, 0), 1) == SPEC && heard(cpu, sound, n) &&
           load_wav(cpu, memory(cpu, 0), 1) == SPEC && heard(cpu, sound, n);
  }
  expect(ok, "a file cut at every byte: NULL, or the sound that is there");

  /* 10,000 chunks at most, the fmt and data among them. */
  for (int k = 0; k < 2; k++) {
    const uint32_t extras = k ? 9999 : 9998;
    rw = disk(cpu, 0);
    sdl_rwops *r = sdl_get(rw, SDL_K_RWOPS, "lengths", 0);
    wav(1, 1, 8000, 1, 8, 7);
    counted_free(r->data);
    r->size = 12 + extras * 8 + 40;
    r->data = calloc(1, (size_t)r->size); /* the extra chunks are all 0: no name and no bytes */
    if (!r->data)
      exit(1);
    memcpy(r->data, file, 12);
    memset(r->data + 4, 0, 4); /* the RIFF length: unknown */
    memcpy(r->data + 12 + extras * 8, file + 12, 40);
    if (k)
      expect(load_wav(cpu, rw, 1) == 0 && closed(rw), "the data as the 10,001st chunk gives NULL");
    else
      expect(load_wav(cpu, rw, 1) == SPEC && heard(cpu, sound, 7), "the data as the 10,000th chunk is found");
  }
}

static void no_sounds(guest_cpu *cpu)
{
  static const struct {
    unsigned tag, channels;
    uint32_t rate;
    unsigned block, bits;
    const char *what;
  } cases[] = {{0x55, 1, 8000, 1, 8, "tag 0x55"},
               {0, 1, 8000, 1, 8, "tag 0"},
               {1, 1, 8000, 2, 12, "12 bits"},
               {1, 1, 8000, 8, 64, "64 bits"},
               {3, 1, 8000, 2, 16, "16-bit floats"},
               {3, 1, 8000, 8, 64, "64-bit floats"},
               {1, 1, 8000, 1, 0, "0 bits"},
               {1, 0, 8000, 1, 8, "0 channels"},
               {1, 256, 8000, 256, 8, "256 channels"},
               {1, 1, 0, 1, 8, "a rate of 0"},
               {1, 1, 0x80000000, 1, 8, "a rate of 2^31"},
               {1, 2, 8000, 3, 16, "a block size of 3 for frames of 4 bytes"},
               {1, 2, 8000, 8, 16, "a block size of 8 for frames of 4 bytes"},
               /* An SDL failure comes before a stop. */
               {2, 0, 8000, 1, 4, "tag 2 with 0 channels"},
               {17, 1, 0, 1, 4, "tag 17 with a rate of 0"},
               {7, 1, 8000, 1, 0, "tag 7 with 0 bits"}};
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    wav(cases[i].tag, cases[i].channels, cases[i].rate, cases[i].block, cases[i].bits, 8);
    expect_for(silent(cpu), "NULL", cases[i].what);
  }
  riff();
  chunk("data", 4);
  pbytes(sound, 4);
  format_chunk(16, 1, 1, 8000, 1, 8);
  riff_end();
  expect_for(silent(cpu), "NULL", "fmt after data");
  file_n = 24;
  riff_end();
  expect_for(silent(cpu), "NULL", "no fmt");
  wav(2, 1, 8000, 1, 8, 0);
  file_n = 36;
  riff_end();
  expect_for(silent(cpu), "NULL", "no data (with tag 2)");
  riff();
  chunk("fmt ", 14);
  pbytes(sound, 14);
  chunk("data", 0);
  riff_end();
  expect_for(silent(cpu), "NULL", "a fmt chunk of 14 bytes");
  wav(1, 1, 8000, 1, 8, 8);
  w32(20, 0x0001fffe);
  expect_for(silent(cpu), "NULL", "tag 0xfffe in 16 bytes");
  wav(1, 1, 8000, 1, 8, 8);
  file[0] = 'r';
  expect_for(silent(cpu), "NULL", "rIFF");
  file[0] = 'R';
  file[8] = 'w';
  expect_for(silent(cpu), "NULL", "wAVE");
  file[8] = 'W';

  const uint64_t rw = disk(cpu, 0);
  int ok = 1;
  static const uint64_t args[4][3] = {{0, BUF, LEN}, {SPEC, 0, LEN}, {SPEC, BUF, 0}, {SPEC, BUF, LEN}};
  for (int i = 0; i < 4; i++) {
    g_st64(BUF, 5, 0);
    ok = ok && !call(cpu, rt_sdl_SDL_LoadWAV_RW, i < 3 ? rw : 0, arg(1), args[i][0], args[i][1], args[i][2]);
    ok = ok && g_ld64(BUF, 0) == 5 && !closed(rw);
  }
  expect(ok, "a NULL pointer: NULL, nothing written, and the stream stays open");
  shut(cpu, rw);
}

static void load_sound(guest_cpu *cpu) { load_wav(cpu, disk(cpu, 0), 1); }
static void tag_2(guest_cpu *cpu) { wav(2, 1, 8000, 256, 4, 8); load_sound(cpu); }
static void tag_6(guest_cpu *cpu) { wav(6, 1, 8000, 1, 8, 8); load_sound(cpu); }
static void tag_7(guest_cpu *cpu) { wav(7, 1, 8000, 1, 8, 8); load_sound(cpu); }
static void tag_17(guest_cpu *cpu) { wav(17, 1, 8000, 256, 4, 8); load_sound(cpu); }
static void block_2(guest_cpu *cpu) { wav(1, 2, 8000, 2, 16, 8); load_sound(cpu); }
static void block_0(guest_cpu *cpu) { wav(1, 1, 8000, 0, 16, 8); load_sound(cpu); }

/* A file of n bytes of sound, in a host's block. */
static void load_long(guest_cpu *cpu, unsigned bits, uint32_t n)
{
  fill_heap(cpu);
  wav(1, 1, 8000, bits / 8, bits, 0);
  w32(40, n);
  const uint64_t rw = disk(cpu, 0);
  sdl_rwops *r = sdl_get(rw, SDL_K_RWOPS, "load_long", 0);
  r->size = 44 + (uint64_t)n;
  r->data = realloc(r->data, (size_t)r->size);
  if (r->data)
    load_wav(cpu, rw, 1);
}
static void long_16(guest_cpu *cpu) { load_long(cpu, 16, (16u << 20) + 2); }
static void long_24(guest_cpu *cpu) { load_long(cpu, 24, (12u << 20) + 3); } /* times 4 / 3 */

static void stopped_sounds(guest_cpu *cpu)
{
  expect_stop(cpu, tag_2, "SDL_LoadWAV_RW: a WAV file with format tag 2 is not supported");
  expect_stop(cpu, tag_6, "SDL_LoadWAV_RW: a WAV file with format tag 6 is not supported");
  expect_stop(cpu, tag_7, "SDL_LoadWAV_RW: a WAV file with format tag 7 is not supported");
  expect_stop(cpu, tag_17, "SDL_LoadWAV_RW: a WAV file with format tag 17 is not supported");
  expect_stop(cpu, block_2, "SDL_LoadWAV_RW: a WAV file with a block size of 2, not 4,");
  expect_stop(cpu, block_0, "SDL_LoadWAV_RW: a WAV file with a block size of 1, not 2,");
  expect_stop(cpu, long_16, "SDL_LoadWAV_RW: out of guest heap for 16777218 bytes");
  expect_stop(cpu, long_24, "SDL_LoadWAV_RW: out of guest heap for 16777220 bytes");
}

/* The guest program's main. */
static void guest_main(guest_cpu *cpu)
{
  put("x", 1);
  paths(cpu);
  streams(cpu);
  numbers(cpu);
  whole_files(cpu);
  blocks(cpu);
  pictures(cpu);
  no_pictures(cpu);
  stopped_pictures(cpu);
  structs(cpu);
  colours(cpu);
  surface_calls(cpu);
  textures(cpu);
  surface_stops(cpu);
  conversions(cpu);
  sounds(cpu);
  lengths(cpu);
  no_sounds(cpu);
  stopped_sounds(cpu);
  expect(open_streams() == 0, "no stream is left open");
  expect(blocks_held() == 0, "the runtime freed every file the host gave it");
  call(cpu, rt_sdl_SDL_Quit, 0, 0, 0, 0, 0);
  cpu->x[0] = (uint64_t)failures;
  cpu->pc = RT_RET_MAIN;
}

static const unsigned char segment_bytes[0x1000 + MEM_SIZE];
static const rt_segment segments[] = {{MAIN_ADDR, sizeof segment_bytes, sizeof segment_bytes, segment_bytes, 5}};
static const rt_chunk chunks[] = {{MAIN_ADDR, MAIN_ADDR + 4, guest_main}};
static const rt_program program = {segments, 1, NULL, 0, segment_bytes, chunks, 1, MAIN_ADDR, 0, 0};

int main(void)
{
  static guest_cpu cpu;
  printf("the guest program:\n");
  fflush(stdout);
  rt_start(&cpu, &program); /* exits with the number of failed checks */
}
