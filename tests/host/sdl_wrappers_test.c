/* Host test for ticket 034's SDL2 wrappers (translator/runtime/sdl.c), no SDL involved. The wrappers run inside a
 * hand-made guest program, as in nx_framebuffer_test.c: one chunk of C at its main address, started through
 * rt_start (so the arena and the heap are the runtime's own), calls the wrappers as translated code would, with the
 * arguments in guest registers and guest structs in guest memory, and returns to RT_RET_MAIN with the number of
 * failed checks as main's result. The picture is read through the framebuffer hook after SDL_RenderPresent. The
 * calls that must stop (exit 3) run in a child process (fork), with stderr closed. Every expected pixel below was
 * worked out by hand from the rules in docs/translator.md, "SDL2 video and render (034)". Prints what it checks;
 * exits 0 only when every check passes. */
#define _POSIX_C_SOURCE 200809L
#define RT_NX_HOST_FRAMEBUFFER
#include "../../translator/runtime/runtime.c"

#include <sys/wait.h>

#define MAIN_ADDR UINT64_C(0x10000)
#define RECT_A (MAIN_ADDR + 0x100)  /* guest SDL_Rects, 16 bytes each */
#define RECT_B (MAIN_ADDR + 0x110)
#define RECTS (MAIN_ADDR + 0x140)   /* an array of 3 */
#define PIXELS_OUT (MAIN_ADDR + 0x200) /* LockTexture's void ** */
#define PITCH_OUT (MAIN_ADDR + 0x210)  /* LockTexture's int * */
#define PIX (MAIN_ADDR + 0x400)     /* guest pixel data for UpdateTexture */
#define GARBAGE UINT64_C(0xdeadbeef00000000) /* upper register bits the caller leaves undefined */

#define ABGR8888 UINT64_C(0x16762004)
#define ARGB8888 UINT64_C(0x16362004)

static int failures;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    failures++;
}

static int presents;
static const uint8_t *fb;
static uint32_t fb_stride;

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  presents++;
  fb = rgba;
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

static void rect(uint64_t at, int32_t x, int32_t y, int32_t w, int32_t h)
{
  g_st32(at, (uint32_t)x, 0);
  g_st32(at + 4, (uint32_t)y, 0);
  g_st32(at + 8, (uint32_t)w, 0);
  g_st32(at + 12, (uint32_t)h, 0);
}

/* Whether the screen pixel (x, y) is r, g, b, a (after a present). */
static int px(int x, int y, unsigned r, unsigned g, unsigned b, unsigned a)
{
  const uint8_t *p = fb + (size_t)y * fb_stride + (size_t)x * 4;
  return p[0] == r && p[1] == g && p[2] == b && p[3] == a;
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

static uint64_t win, ren, tex, tex_dead;

static void clear_to(guest_cpu *cpu, unsigned r, unsigned g, unsigned b, unsigned a)
{
  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, r, g, b, a, 0);
  call(cpu, rt_sdl_SDL_RenderClear, ren, 0, 0, 0, 0, 0);
}

static void present(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_RenderPresent, ren, 0, 0, 0, 0, 0);
}

/* ---- Stops */

static void bad_window_size(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_CreateWindow, 0, 0, 0, 640, 480, 0); }
static void wrong_handle(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_RenderClear, tex, 0, 0, 0, 0, 0); }
static void null_handle(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_RenderClear, 0, 0, 0, 0, 0, 0); }
static void after_destroy(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_RenderCopy, ren, tex_dead, 0, 0, 0, 0); }
static void bad_blend(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_SetTextureBlendMode, tex, 2, 0, 0, 0, 0); }
static void bad_draw_blend(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_SetRenderDrawBlendMode, ren, 4, 0, 0, 0, 0); }
static void bad_format(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_CreateTexture, ren, 0x16161804, 0, 4, 4, 0); }
static void target_access(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_CreateTexture, ren, ABGR8888, 2, 4, 4, 0); }
static void second_window(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_CreateWindow, 0, 0, 0, 1280, 720, 0); }
static void lock_twice(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_LockTexture, tex, 0, PIXELS_OUT, PITCH_OUT, 0, 0);
  call(cpu, rt_sdl_SDL_LockTexture, tex, 0, PIXELS_OUT, PITCH_OUT, 0, 0);
}
static void update_locked(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_LockTexture, tex, 0, PIXELS_OUT, PITCH_OUT, 0, 0);
  call(cpu, rt_sdl_SDL_UpdateTexture, tex, 0, PIX, 16, 0, 0);
}

/* ---- The checks */

static void setup(guest_cpu *cpu)
{
  expect(stops(cpu, second_window), "SDL_CreateWindow before SDL_Init stops");
  call(cpu, rt_sdl_SDL_Init, GARBAGE | 0x20, 0, 0, 0, 0, 0);
  expect(cpu->x[0] == 0, "SDL_Init(SDL_INIT_VIDEO), garbage in the register's upper half: returns 0");
  expect(stops(cpu, bad_window_size), "SDL_CreateWindow 640x480 stops");
  call(cpu, rt_sdl_SDL_CreateWindow, 0, 0, 0, GARBAGE | 1280, GARBAGE | 720, 0);
  win = cpu->x[0];
  expect(win != 0, "SDL_CreateWindow 1280x720: a non-null handle");
  expect(stops(cpu, second_window), "a second SDL_CreateWindow stops");
  call(cpu, rt_sdl_SDL_CreateRenderer, win, GARBAGE | 0xffffffffu, 6, 0, 0, 0);
  ren = cpu->x[0];
  expect(ren != 0 && ren != win, "SDL_CreateRenderer(win, -1, ACCELERATED | PRESENTVSYNC): a new handle");
  call(cpu, rt_sdl_SDL_GetError, 0, 0, 0, 0, 0, 0);
  const unsigned char *e = rt_ptr(cpu->x[0], 1);
  expect(e && e[0] == 0, "SDL_GetError: an empty guest string");
}

static void defaults_and_blend(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_RenderClear, ren, 0, 0, 0, 0, 0);
  present(cpu);
  expect(presents == 1 && fb_stride == 5120, "SDL_RenderPresent: the hook gets the target, stride 5120");
  expect(px(0, 0, 0, 0, 0, 255) && px(1279, 719, 0, 0, 0, 255), "default draw colour: RenderClear gives 0, 0, 0, 255");

  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, 200, 100, 50, 40, 0);
  rect(RECT_A, 10, 10, 2, 2);
  call(cpu, rt_sdl_SDL_RenderFillRect, ren, RECT_A, 0, 0, 0, 0);
  present(cpu);
  expect(px(10, 10, 200, 100, 50, 40) && px(11, 11, 200, 100, 50, 40) && px(12, 12, 0, 0, 0, 255),
         "default draw blend mode NONE: FillRect writes 200, 100, 50, 40 as it is");

  /* A colour register with bits above 8: 0x165 is 0x65 (101), 0xffffffff is 255. */
  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, GARBAGE | 0x165, GARBAGE | 0x1ff, 0x100, GARBAGE | 0xffffffffu, 0);
  call(cpu, rt_sdl_SDL_SetRenderDrawBlendMode, ren, GARBAGE | 1, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_RenderClear, ren, 0, 0, 0, 0, 0);
  present(cpu);
  expect(px(5, 5, 101, 255, 0, 255), "SetRenderDrawColor uses each Uint8's low 8 bits (0x165 -> 101)");

  clear_to(cpu, 200, 100, 50, 255);
  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, 0, 255, 100, 128, 0);
  rect(RECT_A, 0, 0, 1, 1);
  call(cpu, rt_sdl_SDL_RenderFillRect, ren, RECT_A, 0, 0, 0, 0);
  clear_to(cpu, 200, 100, 50, 40); /* BLEND is still in force: clear ignores it */
  present(cpu);
  expect(px(0, 0, 200, 100, 50, 40), "RenderClear ignores the blend mode");
  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, 0, 255, 100, 128, 0);
  call(cpu, rt_sdl_SDL_RenderFillRect, ren, RECT_A, 0, 0, 0, 0);
  present(cpu);
  /* R (0*128 + 200*127 + 127) / 255 = 100, G (255*128 + 100*127 + 127) / 255 = 178, B (100*128 + 50*127 + 127) / 255
   * = 75, A 128 + 40*127/255 = 147. */
  expect(px(0, 0, 100, 178, 75, 147) && px(1, 0, 200, 100, 50, 40),
         "BLEND fill on 200, 100, 50, 40 with 0, 255, 100, 128 gives 100, 178, 75, 147");

  clear_to(cpu, 200, 100, 50, 255);
  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, 0, 255, 100, 128, 0);
  call(cpu, rt_sdl_SDL_RenderFillRect, ren, 0, 0, 0, 0, 0);
  present(cpu);
  expect(px(0, 0, 100, 178, 75, 255) && px(1279, 719, 100, 178, 75, 255),
         "FillRect(NULL) covers the target with the blend mode in force (dst alpha 255 stays 255)");

  clear_to(cpu, 1, 2, 3, 4);
  call(cpu, rt_sdl_SDL_SetRenderDrawBlendMode, ren, 0, 0, 0, 0, 0);
  call(cpu, rt_sdl_SDL_SetRenderDrawColor, ren, 9, 9, 9, 9, 0);
  rect(RECTS, -5, -5, 7, 6);       /* clipped to (0, 0) 2x1 */
  rect(RECTS + 16, 100, 100, 0, 5); /* empty */
  rect(RECTS + 32, 1275, 715, 50, 50); /* clipped to the bottom-right 5x5 */
  call(cpu, rt_sdl_SDL_RenderFillRects, ren, RECTS, 3, 0, 0, 0);
  expect(cpu->x[0] == 0, "FillRects returns 0");
  rect(RECT_A, 200, 200, -3, 4);
  call(cpu, rt_sdl_SDL_RenderFillRect, ren, RECT_A, 0, 0, 0, 0);
  expect(cpu->x[0] == 0, "FillRect with a negative width returns 0");
  present(cpu);
  expect(px(0, 0, 9, 9, 9, 9) && px(1, 0, 9, 9, 9, 9) && px(2, 0, 1, 2, 3, 4) && px(0, 1, 1, 2, 3, 4),
         "FillRects: a rect partly off the top-left is clipped");
  expect(px(100, 100, 1, 2, 3, 4) && px(197, 200, 1, 2, 3, 4) && px(199, 201, 1, 2, 3, 4),
         "a zero-width and a negative-width rect draw nothing");
  expect(px(1275, 715, 9, 9, 9, 9) && px(1279, 719, 9, 9, 9, 9) && px(1274, 715, 1, 2, 3, 4),
         "FillRects: a rect partly off the bottom-right is clipped");
}

static void copies(guest_cpu *cpu)
{
  /* A 4x2 static ABGR8888 texture: pixel (x, y) is bytes x*16 + y, 0x10 + y, 0x20 + x, 0x80 + x + 4*y (R, G, B, A). */
  call(cpu, rt_sdl_SDL_CreateTexture, ren, GARBAGE | ABGR8888, GARBAGE | 0, 4, 2, 0);
  const uint64_t t = cpu->x[0];
  unsigned char *p = rt_ptr(PIX, 64);
  for (int y = 0; y < 2; y++)
    for (int x = 0; x < 4; x++) {
      unsigned char *q = p + y * 32 + x * 4; /* pitch 32: 16 bytes of each row are padding */
      q[0] = (unsigned char)(x * 16 + y);
      q[1] = (unsigned char)(0x10 + y);
      q[2] = (unsigned char)(0x20 + x);
      q[3] = (unsigned char)(0x80 + x + 4 * y);
      memset(p + y * 32 + 16, 0xee, 16);
    }
  call(cpu, rt_sdl_SDL_UpdateTexture, t, 0, PIX, 32, 0, 0);
  expect(cpu->x[0] == 0, "UpdateTexture(NULL rect, pitch 32) returns 0");

  clear_to(cpu, 0, 0, 0, 0);
  rect(RECT_B, -2, 0, 8, 4); /* 2x scale, 2 columns off the left */
  call(cpu, rt_sdl_SDL_RenderCopy, ren, t, 0, RECT_B, 0, 0);
  expect(cpu->x[0] == 0, "RenderCopy returns 0");
  present(cpu);
  expect(px(0, 0, 16, 0x10, 0x21, 0x81) && px(1, 0, 16, 0x10, 0x21, 0x81) && px(2, 0, 32, 0x10, 0x22, 0x82) &&
             px(5, 3, 49, 0x11, 0x23, 0x87) && px(6, 0, 0, 0, 0, 0),
         "a 2x copy clipped at the left samples as the unclipped copy; new texture: NONE and alpha mod 255");

  clear_to(cpu, 0, 0, 0, 0);
  rect(RECT_A, 2, 0, 4, 2);       /* clipped to the texture: 2, 0, 2x2 */
  rect(RECT_B, 100, 100, 4, 4);   /* the destination is not changed */
  call(cpu, rt_sdl_SDL_RenderCopy, ren, t, RECT_A, RECT_B, 0, 0);
  rect(RECT_B, 1278, 718, 8, 4);  /* clipped at the bottom-right */
  call(cpu, rt_sdl_SDL_RenderCopy, ren, t, 0, RECT_B, 0, 0);
  present(cpu);
  expect(px(100, 100, 32, 0x10, 0x22, 0x82) && px(101, 101, 32, 0x10, 0x22, 0x82) &&
             px(102, 100, 48, 0x10, 0x23, 0x83) && px(103, 103, 49, 0x11, 0x23, 0x87) && px(104, 100, 0, 0, 0, 0),
         "a source rect leaving the texture is clipped to it and stretched over the whole destination");
  expect(px(1278, 718, 0, 0x10, 0x20, 0x80) && px(1279, 719, 0, 0x10, 0x20, 0x80),
         "a copy off the bottom-right is clipped, sampling from the destination's origin");

  /* The alpha mod (with garbage above the Uint8) under NONE and BLEND. */
  clear_to(cpu, 200, 100, 50, 255);
  call(cpu, rt_sdl_SDL_SetTextureAlphaMod, t, GARBAGE | 0x180, 0, 0, 0, 0); /* 0x80 */
  rect(RECT_A, 3, 1, 1, 1); /* the pixel 49, 0x11, 0x23, 0x87 */
  rect(RECT_B, 0, 0, 1, 1);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, t, RECT_A, RECT_B, 0, 0);
  call(cpu, rt_sdl_SDL_SetTextureBlendMode, t, GARBAGE | 1, 0, 0, 0, 0);
  rect(RECT_B, 1, 0, 1, 1);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, t, RECT_A, RECT_B, 0, 0);
  present(cpu);
  /* a = 0x87 * 128 / 255 = 67; R (49*67 + 200*188 + 127) / 255 = 160, G (17*67 + 100*188 + 127) / 255 = 78,
   * B (35*67 + 50*188 + 127) / 255 = 46, A 67 + 255*188/255 = 255. */
  expect(px(0, 0, 49, 0x11, 0x23, 67), "alpha mod 128 under NONE: the written alpha is a * 128 / 255");
  expect(px(1, 0, 160, 78, 46, 255), "alpha mod 128 under BLEND: blends with a * 128 / 255");

  call(cpu, rt_sdl_SDL_DestroyTexture, t, 0, 0, 0, 0, 0);
  tex_dead = t;
  call(cpu, rt_sdl_SDL_CreateTexture, ren, ABGR8888, 0, 4, 2, 0);
  expect(cpu->x[0] != t, "a texture made after a destroy never gets the destroyed handle");
  call(cpu, rt_sdl_SDL_DestroyTexture, cpu->x[0], 0, 0, 0, 0, 0);
}

static void formats_and_locks(guest_cpu *cpu)
{
  /* ARGB8888: bytes B, G, R, A in memory. A 2x1 static texture, then a 1x1 update at (1, 0). */
  call(cpu, rt_sdl_SDL_CreateTexture, ren, ARGB8888, 0, 2, 1, 0);
  const uint64_t a = cpu->x[0];
  static const unsigned char argb[8] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
  memcpy(rt_ptr(PIX, 8), argb, 8);
  call(cpu, rt_sdl_SDL_UpdateTexture, a, 0, PIX, 8, 0, 0);
  clear_to(cpu, 0, 0, 0, 0);
  rect(RECT_B, 0, 0, 2, 1);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, a, 0, RECT_B, 0, 0);
  present(cpu);
  expect(px(0, 0, 0x03, 0x02, 0x01, 0x04) && px(1, 0, 0x07, 0x06, 0x05, 0x08),
         "ARGB8888: memory B, G, R, A becomes R, G, B, A");
  call(cpu, rt_sdl_SDL_DestroyTexture, a, 0, 0, 0, 0, 0);

  /* A 4x2 streaming ABGR8888 texture: an update of all 8 pixels, then a lock of the rect (1, 1) 2x1. */
  call(cpu, rt_sdl_SDL_CreateTexture, ren, ABGR8888, 1, 4, 2, 0);
  tex = cpu->x[0];
  unsigned char *p = rt_ptr(PIX, 32);
  for (int i = 0; i < 32; i++)
    p[i] = (unsigned char)(0x40 + i);
  call(cpu, rt_sdl_SDL_UpdateTexture, tex, 0, PIX, 16, 0, 0);
  expect(stops(cpu, lock_twice), "locking a locked texture stops");
  expect(stops(cpu, update_locked), "updating a locked texture stops");
  rect(RECT_A, 1, 1, 2, 1);
  g_st64(PIXELS_OUT, 0, 0);
  g_st32(PITCH_OUT, 0, 0);
  call(cpu, rt_sdl_SDL_LockTexture, tex, RECT_A, PIXELS_OUT, PITCH_OUT, 0, 0);
  expect(cpu->x[0] == 0, "LockTexture returns 0");
  const uint64_t lp = g_ld64(PIXELS_OUT, 0);
  const unsigned char *pp = rt_ptr(PITCH_OUT, 4);
  expect(pp[0] == 16 && pp[1] == 0 && pp[2] == 0 && pp[3] == 0, "LockTexture: *pitch is 16, a little-endian int");
  unsigned char *lb = rt_ptr(lp - 20, 32); /* the guest buffer starts 1 row and 1 pixel before *pixels */
  int zero = 1;
  for (int i = 0; i < 32; i++)
    zero = zero && lb[i] == 0;
  expect(zero, "LockTexture: *pixels is the buffer + 1 * 16 + 1 * 4; the buffer starts zeroed (updates do not write "
               "it)");
  memset(lb + 20, 0x11, 8);   /* the locked rect */
  memset(lb, 0x22, 4);        /* outside the locked rect: never read */
  call(cpu, rt_sdl_SDL_UnlockTexture, tex, 0, 0, 0, 0, 0);
  clear_to(cpu, 0, 0, 0, 0);
  rect(RECT_B, 0, 0, 4, 2);
  call(cpu, rt_sdl_SDL_RenderCopy, ren, tex, 0, RECT_B, 0, 0);
  present(cpu);
  expect(px(1, 1, 0x11, 0x11, 0x11, 0x11) && px(2, 1, 0x11, 0x11, 0x11, 0x11),
         "UnlockTexture converts the locked rect");
  expect(px(0, 0, 0x40, 0x41, 0x42, 0x43) && px(3, 0, 0x4c, 0x4d, 0x4e, 0x4f) && px(0, 1, 0x50, 0x51, 0x52, 0x53) &&
             px(3, 1, 0x5c, 0x5d, 0x5e, 0x5f),
         "UnlockTexture leaves the rest of the texture as UpdateTexture wrote it");
  call(cpu, rt_sdl_SDL_UnlockTexture, tex, 0, 0, 0, 0, 0);
  expect(1, "UnlockTexture of an unlocked texture does nothing");
}

static void stop_cases(guest_cpu *cpu)
{
  expect(stops(cpu, wrong_handle), "a texture handle passed as a renderer stops");
  expect(stops(cpu, null_handle), "a null renderer stops");
  expect(stops(cpu, after_destroy), "a texture used after SDL_DestroyTexture stops");
  expect(stops(cpu, bad_blend), "SetTextureBlendMode(SDL_BLENDMODE_ADD) stops");
  expect(stops(cpu, bad_draw_blend), "SetRenderDrawBlendMode(SDL_BLENDMODE_MOD) stops");
  expect(stops(cpu, bad_format), "CreateTexture with another pixel format stops");
  expect(stops(cpu, target_access), "CreateTexture with SDL_TEXTUREACCESS_TARGET stops");
}

static void teardown(guest_cpu *cpu)
{
  call(cpu, rt_sdl_SDL_DestroyWindow, win, 0, 0, 0, 0, 0);
  expect(sdl_find(ren)->dead && sdl_find(tex)->dead,
         "DestroyWindow destroys its renderer, and the renderer its textures");
  call(cpu, rt_sdl_SDL_Quit, 0, 0, 0, 0, 0, 0);
  expect(1, "SDL_Quit");
}

/* The guest program's main. */
static void guest_main(guest_cpu *cpu)
{
  setup(cpu);
  defaults_and_blend(cpu);
  copies(cpu);
  formats_and_locks(cpu);
  stop_cases(cpu);
  teardown(cpu);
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
  printf("the guest program:\n");
  fflush(stdout);
  rt_start(&cpu, &program); /* exits with the number of failed checks */
}
