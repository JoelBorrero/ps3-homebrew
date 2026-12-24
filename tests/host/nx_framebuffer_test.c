/* Host test for ticket 026's framebuffer (no libnx involved): the copy of Switch Breakout's frame to the RSX's memory
 * (042: picture_copy in apps/sdlrender/source/picture.c, and what the RSX makes of the bytes by the model of its remap) on
 * hand-made buffers, the runtime's framebuffer wrappers (translator/runtime/nx.c)
 * and its itoa (translator/runtime/libc.c). The wrappers run inside a hand-made guest program: one chunk of C at
 * its main address, started through rt_start (so the arena and the heap are the runtime's own), which calls the
 * wrappers as translated code would, with the arguments in guest registers, and returns to RT_RET_MAIN with the
 * number of failed checks as main's result. The calls that must stop (exit 3) run in a child process (fork), with
 * stderr closed. Prints what it checks; exits 0 only when every check passes. */
#define _POSIX_C_SOURCE 200809L
#define RT_NX_HOST_FRAMEBUFFER
#include "../../translator/runtime/runtime.c"

#include <sys/wait.h>

#include "../../apps/sdlrender/source/picture.c"
#include "../../engine/src/font8x8.c"
#include "../../engine/src/sprite.c"

#define MAIN_ADDR UINT64_C(0x10000)
#define FB_STRUCT (MAIN_ADDR + 0x100) /* the guest Framebuffer: bytes in the segment */
#define FB_OTHER (MAIN_ADDR + 0x200)  /* another one, never created */
#define STRIDE_OUT (MAIN_ADDR + 0x300) /* the guest's u32 for framebufferBegin's out_stride */
#define ITOA_BUF (MAIN_ADDR + 0x400)

static int failures;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    failures++;
}

/* ---- The copy to the RSX's memory */

/* The shader's colour, 0xAARRGGBB, for the 4 bytes of a texel of an A8R8G8B8 texture with this remap word: byte n of the
 * texel is component n of A, R, G, B, and bits 2 * i and up of the word pick the component for output i (picture.h). */
static uint32_t sampled(const uint8_t texel[4])
{
  uint32_t v = 0;
  for (unsigned i = 0; i < 4; i++)
    v = v << 8 | texel[PICTURE_REMAP_RGBA >> (2 * i) & 3];
  return v;
}

static void upload(void)
{
  /* 3 x 2 pixels, rows of 16 bytes (4 bytes of padding, 0xEE). */
  static const uint8_t in[2 * 16] = {
      0x11, 0x22, 0x33, 0x44, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff, 0x00, 0xee, 0xee, 0xee, 0xee,
      0xee, 0x40, 0x35, 0xff, 0x01, 0x02, 0x03, 0x04, 0xfa, 0xf0, 0xe6, 0x80, 0xee, 0xee, 0xee, 0xee,
  };
  static const uint32_t want[2][3] = {
      {0x44112233u, 0xff000000u, 0x00ffffffu},
      {0xffee4035u, 0x04010203u, 0x80faf0e6u},
  };
  uint8_t out[2 * 24 + 8];
  memset(out, 0x5a, sizeof out);
  picture_copy(out, 24, in, 16, 12, 2);
  int ok = 1, padding = 1, colours = 1;
  for (int y = 0; y < 2; y++) {
    ok = ok && memcmp(out + y * 24, in + y * 16, 12) == 0;
    for (int i = 12; i < 24; i++)
      padding = padding && out[y * 24 + i] == 0x5a;
    for (int x = 0; x < 3; x++)
      colours = colours && sampled(out + y * 24 + x * 4) == want[y][x];
  }
  expect(ok, "picture_copy, rows of 16 bytes to rows of 24: the pixels' bytes as they are");
  expect(padding, "picture_copy: the padding of both sides stays out");
  expect(colours, "the remap makes 0xAARRGGBB of the bytes R, G, B, A");
  memset(out, 0x5a, sizeof out);
  picture_copy(out, 16, in, 16, 12, 2);
  ok = memcmp(out, in, 28) == 0;
  for (size_t i = 28; i < sizeof out; i++)
    ok = ok && out[i] == 0x5a;
  expect(ok, "picture_copy, equal strides: one copy that ends with the last row's pixels");
  memset(out, 0x5a, sizeof out);
  picture_copy(out, 16, in, 16, 12, 0);
  picture_copy(out, 24, in, 16, 12, 0);
  ok = 1;
  for (size_t i = 0; i < sizeof out; i++)
    ok = ok && out[i] == 0x5a;
  expect(ok, "picture_copy: a height of 0 writes nothing");
}

/* ---- The wrappers, in the guest program */

static int fb_calls;
static const uint8_t *fb_bytes;
static uint32_t fb_stride;

/* The framebuffer hook: records what framebufferEnd hands over. */
void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  fb_calls++;
  fb_bytes = rgba;
  fb_stride = stride;
}

static void call(guest_cpu *cpu, void (*fn)(guest_cpu *, uint64_t), uint64_t a0, uint64_t a1, uint64_t a2,
                 uint64_t a3, uint64_t a4, uint64_t a5)
{
  cpu->x[0] = a0;
  cpu->x[1] = a1;
  cpu->x[2] = a2;
  cpu->x[3] = a3;
  cpu->x[4] = a4;
  cpu->x[5] = a5;
  fn(cpu, MAIN_ADDR);
}

/* Runs fn(cpu) in a child process; whether the child exits with status 3 (the runtime's stop). */
static int stops(guest_cpu *cpu, void (*fn)(guest_cpu *))
{
  fflush(stdout);
  pid_t pid = fork();
  if (pid == 0) {
    fclose(stderr);
    fn(cpu);
    _exit(0);
  }
  int status = 0;
  if (pid < 0 || waitpid(pid, &status, 0) != pid)
    return 0;
  return WIFEXITED(status) && WEXITSTATUS(status) == 3;
}

static uint64_t win;

static void create_bad_size(guest_cpu *cpu) { call(cpu, rt_nx_framebufferCreate, FB_OTHER, win, 640, 480, 1, 2); }
static void create_bad_format(guest_cpu *cpu) { call(cpu, rt_nx_framebufferCreate, FB_STRUCT, win, 1280, 720, 3, 2); }
static void create_three(guest_cpu *cpu) { call(cpu, rt_nx_framebufferCreate, FB_STRUCT, win, 1280, 720, 1, 3); }
static void create_second(guest_cpu *cpu) { call(cpu, rt_nx_framebufferCreate, FB_OTHER, win, 1280, 720, 1, 2); }
static void begin_early(guest_cpu *cpu) { call(cpu, rt_nx_framebufferBegin, FB_STRUCT, STRIDE_OUT, 0, 0, 0, 0); }
static void end_early(guest_cpu *cpu) { call(cpu, rt_nx_framebufferEnd, FB_STRUCT, 0, 0, 0, 0, 0); }
static void begin_other(guest_cpu *cpu) { call(cpu, rt_nx_framebufferBegin, FB_OTHER, STRIDE_OUT, 0, 0, 0, 0); }
static void linear_again(guest_cpu *cpu) { call(cpu, rt_nx_framebufferMakeLinear, FB_STRUCT, 0, 0, 0, 0, 0); }

static void framebuffer(guest_cpu *cpu)
{
  call(cpu, rt_nx_nwindowGetDefault, 0, 0, 0, 0, 0, 0);
  win = cpu->x[0];
  call(cpu, rt_nx_nwindowGetDefault, 0, 0, 0, 0, 0, 0);
  expect(win != 0 && cpu->x[0] == win, "nwindowGetDefault: a non-null guest pointer, the same every call");

  expect(stops(cpu, create_bad_size), "framebufferCreate 640x480 stops");
  expect(stops(cpu, create_bad_format), "framebufferCreate with a format other than RGBA_8888 stops");
  expect(stops(cpu, create_three), "framebufferCreate with 3 buffers stops");
  call(cpu, rt_nx_framebufferCreate, FB_STRUCT, win, 1280, 720, 1, 2);
  expect(cpu->x[0] == 0, "framebufferCreate 1280x720 RGBA_8888, 2 buffers: returns 0");
  expect(stops(cpu, create_second), "a second framebufferCreate stops");
  expect(stops(cpu, begin_early), "framebufferBegin before framebufferMakeLinear stops");
  expect(stops(cpu, end_early), "framebufferEnd before framebufferMakeLinear stops");

  cpu->x[0] = FB_STRUCT;
  rt_nx_framebufferMakeLinear(cpu, MAIN_ADDR);
  expect(cpu->x[0] == 0, "framebufferMakeLinear: returns 0");
  expect(stops(cpu, linear_again), "a second framebufferMakeLinear stops");
  expect(stops(cpu, begin_other), "framebufferBegin of a framebuffer that was not created stops");

  g_st32(STRIDE_OUT, 0xdeadbeefu, 0);
  call(cpu, rt_nx_framebufferBegin, FB_STRUCT, STRIDE_OUT, 0, 0, 0, 0);
  const uint64_t buf = cpu->x[0];
  const unsigned char *s = rt_ptr(STRIDE_OUT, 4);
  expect(buf != 0 && s[0] == 0x00 && s[1] == 0x14 && s[2] == 0 && s[3] == 0,
         "framebufferBegin: a buffer, and *out_stride = 5120 stored little-endian (00 14 00 00)");
  const unsigned char *p = rt_ptr(buf, 1280 * 720 * 4);
  int zero = p != NULL;
  for (size_t i = 0; zero && i < 1280 * 720 * 4; i++)
    zero = p[i] == 0;
  expect(zero, "framebufferBegin: the buffer is 1280 * 720 * 4 bytes of guest memory, all zero");
  call(cpu, rt_nx_framebufferBegin, FB_STRUCT, 0, 0, 0, 0, 0);
  expect(cpu->x[0] == buf, "framebufferBegin again, out_stride null: the same buffer");

  unsigned char *w = rt_ptr(buf, 1280 * 720 * 4);
  w[0] = 0x12;
  w[1280 * 720 * 4 - 1] = 0x34;
  call(cpu, rt_nx_framebufferEnd, FB_STRUCT, 0, 0, 0, 0, 0);
  expect(fb_calls == 1 && fb_bytes == w && fb_stride == 5120 && fb_bytes[0] == 0x12 &&
             fb_bytes[1280 * 720 * 4 - 1] == 0x34,
         "framebufferEnd: the hook gets the buffer's bytes as the guest wrote them, stride 5120");

  call(cpu, rt_nx_framebufferClose, FB_STRUCT, 0, 0, 0, 0, 0);
  call(cpu, rt_c_malloc, 1280 * 720 * 4, 0, 0, 0, 0, 0);
  expect(cpu->x[0] == buf, "framebufferClose: the buffer goes back to the heap (malloc of its size returns it)");
  call(cpu, rt_c_free, cpu->x[0], 0, 0, 0, 0, 0);
  call(cpu, rt_nx_framebufferClose, FB_STRUCT, 0, 0, 0, 0, 0);
  expect(1, "framebufferClose of a closed framebuffer does nothing");
  call(cpu, rt_nx_framebufferCreate, FB_STRUCT, win, 1280, 720, 1, 1);
  expect(cpu->x[0] == 0, "framebufferCreate after framebufferClose, 1 buffer: returns 0");
}

/* ---- itoa */

static void itoa_case(guest_cpu *cpu, int32_t value, int32_t base, const char *want)
{
  char what[96];
  unsigned char *b = rt_ptr(ITOA_BUF, 40);
  memset(b, 0x5a, 40);
  call(cpu, rt_c_itoa, (uint64_t)(int64_t)value, ITOA_BUF, (uint64_t)(int64_t)base, 0, 0, 0);
  const size_t n = strlen(want) + 1;
  snprintf(what, sizeof what, "itoa(%ld, base %ld) = \"%s\", returns the buffer", (long)value, (long)base, want);
  expect(cpu->x[0] == ITOA_BUF && memcmp(b, want, n) == 0 && b[n] == 0x5a, what);
}

static void itoa_tests(guest_cpu *cpu)
{
  itoa_case(cpu, 0, 10, "0");
  itoa_case(cpu, 7, 10, "7"); /* 2 bytes: what switch-breakout's 1-byte array gets */
  itoa_case(cpu, 1234, 10, "1234");
  itoa_case(cpu, -123, 10, "-123");
  itoa_case(cpu, INT32_MIN, 10, "-2147483648");
  itoa_case(cpu, 255, 16, "ff");
  itoa_case(cpu, -1, 16, "ffffffff");
  itoa_case(cpu, -2, 2, "11111111111111111111111111111110");
  itoa_case(cpu, 35, 36, "z");
  itoa_case(cpu, 5, 2, "101");
  unsigned char *b = rt_ptr(ITOA_BUF, 2);
  b[0] = b[1] = 0x5a;
  call(cpu, rt_c_itoa, 5, ITOA_BUF, 1, 0, 0, 0);
  expect(cpu->x[0] == 0 && b[0] == 0 && b[1] == 0x5a, "itoa base 1: writes \"\" and returns NULL");
  b[0] = 0x5a;
  call(cpu, rt_c_itoa, 5, ITOA_BUF, 37, 0, 0, 0);
  expect(cpu->x[0] == 0 && b[0] == 0, "itoa base 37: writes \"\" and returns NULL");
}

/* The guest program's main. */
static void guest_main(guest_cpu *cpu)
{
  framebuffer(cpu);
  itoa_tests(cpu);
  cpu->x[0] = (uint64_t)failures;
  cpu->pc = RT_RET_MAIN;
}

static const unsigned char segment_bytes[0x1000];
static const rt_segment segments[] = {{MAIN_ADDR, sizeof segment_bytes, sizeof segment_bytes, segment_bytes, 5}};
static const rt_chunk chunks[] = {{MAIN_ADDR, MAIN_ADDR + 4, guest_main}};
static const rt_program program = {segments, 1, NULL, 0, segment_bytes, chunks, 1, MAIN_ADDR, 0, 0};

int main(void)
{
  static guest_cpu cpu;
  upload();
  if (failures)
    printf("%d checks failed before the guest program\n", failures);
  printf("the guest program:\n");
  fflush(stdout);
  rt_start(&cpu, &program); /* exits with the number of failed checks */
}
