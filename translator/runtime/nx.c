/* nx.c: libnx by symbol (ticket 024; docs/translator.md, "libnx programs (024)"). Included at the end of runtime.c,
 * after libc.c, so it shares their includes and static helpers; it has no includes of its own.
 *
 * A libnx program translated with --nx-map starts at main through rt_start, as a C library program does (libnx's
 * start-up code is not run), and each libnx function it calls goes to an rt_nx_ wrapper here, with its arguments and
 * result as AAPCS64 passes them. The wrappers stand in for exactly what 005's hello world calls. What the platform
 * does is left to four host hooks (guest.h, ticket 025): rt_nx_host_buttons for padUpdate, rt_nx_host_running for
 * appletMainLoop, rt_nx_host_present for consoleUpdate and rt_nx_host_exit for consoleExit. Unless RT_NX_HOST_HOOKS
 * is defined they are defined here as the lanes' behaviour: the console makes no output of its own (printf and puts
 * go to libc.c's wrappers), the applet loop always runs, and the pad follows a fixed script that depends only on how
 * many times padUpdate was called, never on a clock. A program that defines RT_NX_HOST_HOOKS before including
 * runtime.c defines the hooks itself (apps/nxhello, on the PS3). Guest memory stays little-endian: guest values are
 * read and written with the g_ld and g_st helpers.
 *
 * Ticket 026 adds the framebuffer functions switch-breakout calls (docs/translator.md, "Framebuffer (026)"): one
 * linear 1280x720 RGBA8888 buffer in guest memory, handed to a fifth host hook, rt_nx_host_framebuffer, at each
 * framebufferEnd. Its default (does nothing) is defined here unless RT_NX_HOST_FRAMEBUFFER is defined, apart from
 * the other four, so a program that defines only those four (apps/nxhello) still links.
 *
 * Ticket 039 adds romfsMountSelf and romfsUnmount, which libnx's inline romfsInit and romfsExit call. The program's
 * files are read through SDL (sdl.c, SDL_RWFromFile) and, since 041, fopen (files.c, which also keeps whether romfs: can
 * be opened), from the host hook rt_sdl_host_file. */

/* libnx 4.12.0's PadState (switch/runtime/pad.h): 56 bytes, buttons_cur at 0x10 and buttons_old at 0x18. */
#define NX_PAD_STATE_SIZE 0x38
#define NX_PAD_BUTTONS_CUR 0x10
#define NX_PAD_BUTTONS_OLD 0x18
#define NX_BUTTON_PLUS (UINT64_C(1) << 10) /* HidNpadButton_Plus */
#define NX_PAD_PLUS_FROM 4                 /* + is held from the 4th padUpdate call on */
#define NX_CONSOLE_SIZE 64                 /* the guest block consoleInit returns (its contents are never read) */

static uint64_t nx_console;

/* The framebuffer (026): libnx's FB_WIDTH x FB_HEIGHT, PIXEL_FORMAT_RGBA_8888 (1), 4 bytes a pixel. */
#define NX_FB_WIDTH 1280u
#define NX_FB_HEIGHT 720u
#define NX_FB_FORMAT_RGBA_8888 1u
#define NX_FB_STRIDE (NX_FB_WIDTH * 4u)
#define NX_FB_SIZE ((uint64_t)NX_FB_STRIDE * NX_FB_HEIGHT)
#define NX_WINDOW_SIZE 64 /* the guest block nwindowGetDefault returns (its contents are never read) */

static uint64_t nx_window;
static uint64_t nx_fb;     /* the guest Framebuffer framebufferCreate was given, 0 when there is none */
static uint64_t nx_fb_buf; /* the linear buffer, 0 until framebufferMakeLinear */

#ifndef RT_NX_HOST_HOOKS
static uint64_t nx_pad_updates;

/* The scripted pad: nothing for the first NX_PAD_PLUS_FROM - 1 calls, + from then on. */
uint64_t rt_nx_host_buttons(void)
{
  if (nx_pad_updates < NX_PAD_PLUS_FROM)
    nx_pad_updates++;
  return nx_pad_updates >= NX_PAD_PLUS_FROM ? NX_BUTTON_PLUS : 0;
}

/* Always running: the program leaves its loop on +. */
int rt_nx_host_running(void)
{
  return 1;
}

/* No output of its own: the program's output is written as it is made. */
void rt_nx_host_present(void)
{
}

void rt_nx_host_exit(void)
{
}
#endif

#ifndef RT_NX_HOST_FRAMEBUFFER
/* No picture of its own: the lanes' tests that need the frames define the hook. */
void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  (void)rgba;
  (void)stride;
}
#endif

/* PrintConsole *consoleInit(PrintConsole *console): a non-zero guest pointer to a zeroed block, the same every call. */
void rt_nx_consoleInit(guest_cpu *cpu, uint64_t at)
{
  if (!nx_console) {
    nx_console = c_alloc(NX_CONSOLE_SIZE, at);
    if (!nx_console) {
      fprintf(stderr, "recomp: out of guest heap for consoleInit at 0x%llx\n", (unsigned long long)at);
      rt_fatal();
    }
    memset(c_ptr(nx_console, NX_CONSOLE_SIZE, at), 0, NX_CONSOLE_SIZE);
  }
  cpu->x[0] = nx_console;
}

/* void consoleUpdate(PrintConsole *console): the host's present hook. */
void rt_nx_consoleUpdate(guest_cpu *cpu, uint64_t at)
{
  (void)cpu;
  (void)at;
  rt_nx_host_present();
}

/* void consoleExit(PrintConsole *console): the host's exit hook. */
void rt_nx_consoleExit(guest_cpu *cpu, uint64_t at)
{
  (void)cpu;
  (void)at;
  rt_nx_host_exit();
}

/* void padConfigureInput(u32 max_players, u32 style_set): nothing to do. */
void rt_nx_padConfigureInput(guest_cpu *cpu, uint64_t at)
{
  (void)cpu;
  (void)at;
}

/* void padInitializeWithMask(PadState *pad, u64 mask): zeroes the guest PadState. */
void rt_nx_padInitializeWithMask(guest_cpu *cpu, uint64_t at)
{
  memset(c_ptr(cpu->x[0], NX_PAD_STATE_SIZE, at), 0, NX_PAD_STATE_SIZE);
}

/* void padUpdate(PadState *pad): buttons_old takes the previous buttons_cur; buttons_cur takes the host's buttons
 * (by default the scripted pad: 0 for the first NX_PAD_PLUS_FROM - 1 calls and + from then on). */
void rt_nx_padUpdate(guest_cpu *cpu, uint64_t at)
{
  uint64_t pad = cpu->x[0];
  c_ptr(pad, NX_PAD_STATE_SIZE, at);
  g_st64(pad + NX_PAD_BUTTONS_OLD, g_ld64(pad + NX_PAD_BUTTONS_CUR, at), at);
  g_st64(pad + NX_PAD_BUTTONS_CUR, rt_nx_host_buttons(), at);
}

/* bool appletMainLoop(void): the host's running hook as 1 or 0 (by default always 1: the program leaves its loop on
 * +). */
void rt_nx_appletMainLoop(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  cpu->x[0] = rt_nx_host_running() ? 1 : 0;
}

/* Stops (exit 3) at a framebuffer call the runtime does not support. */
_Noreturn static void nx_fb_fail(const char *what, uint64_t at)
{
  fprintf(stderr, "recomp: %s at 0x%llx is not supported\n", what, (unsigned long long)at);
  rt_fatal();
}

/* The Framebuffer in x0 must be the one framebufferCreate was given. */
static void nx_fb_check(guest_cpu *cpu, const char *name, uint64_t at)
{
  if (!nx_fb || cpu->x[0] != nx_fb) {
    fprintf(stderr, "recomp: %s of a framebuffer that was not created at 0x%llx\n", name, (unsigned long long)at);
    rt_fatal();
  }
}

/* NWindow *nwindowGetDefault(void): a non-zero guest pointer to a zeroed block, the same every call. */
void rt_nx_nwindowGetDefault(guest_cpu *cpu, uint64_t at)
{
  if (!nx_window) {
    nx_window = c_alloc(NX_WINDOW_SIZE, at);
    if (!nx_window) {
      fprintf(stderr, "recomp: out of guest heap for nwindowGetDefault at 0x%llx\n", (unsigned long long)at);
      rt_fatal();
    }
    memset(c_ptr(nx_window, NX_WINDOW_SIZE, at), 0, NX_WINDOW_SIZE);
  }
  cpu->x[0] = nx_window;
}

/* Result framebufferCreate(Framebuffer *fb, NWindow *win, u32 width, u32 height, u32 format, u32 num_fbs): only one
 * framebuffer at a time, 1280x720 RGBA8888 with 1 or 2 buffers, on a non-null window; anything else stops. Records
 * fb (the guest's Framebuffer is not written: the program never reads it) and returns 0. No buffer yet: libnx's
 * linear mode draws into one shadow buffer, which framebufferMakeLinear makes. */
void rt_nx_framebufferCreate(guest_cpu *cpu, uint64_t at)
{
  uint32_t width = (uint32_t)cpu->x[2], height = (uint32_t)cpu->x[3];
  uint32_t format = (uint32_t)cpu->x[4], count = (uint32_t)cpu->x[5];
  if (nx_fb)
    nx_fb_fail("a second framebufferCreate", at);
  if (!cpu->x[0] || !cpu->x[1])
    nx_fb_fail("framebufferCreate with a null framebuffer or window", at);
  if (width != NX_FB_WIDTH || height != NX_FB_HEIGHT || format != NX_FB_FORMAT_RGBA_8888 || count < 1 || count > 2) {
    fprintf(stderr, "recomp: framebufferCreate %ux%u format %u with %u buffers at 0x%llx is not supported (1280x720 "
            "RGBA_8888 with 1 or 2 buffers only)\n", (unsigned)width, (unsigned)height, (unsigned)format,
            (unsigned)count, (unsigned long long)at);
    rt_fatal();
  }
  c_ptr(cpu->x[0], 1, at);
  nx_fb = cpu->x[0];
  cpu->x[0] = 0;
}

/* Result framebufferMakeLinear(Framebuffer *fb): allocates the one linear buffer, 1280 * 720 * 4 bytes of guest
 * heap, zeroed (so a frame's bytes never depend on what the heap held). Returns 0. */
void rt_nx_framebufferMakeLinear(guest_cpu *cpu, uint64_t at)
{
  nx_fb_check(cpu, "framebufferMakeLinear", at);
  if (nx_fb_buf)
    nx_fb_fail("a second framebufferMakeLinear", at);
  nx_fb_buf = c_alloc(NX_FB_SIZE, at);
  if (!nx_fb_buf) {
    fprintf(stderr, "recomp: out of guest heap for the framebuffer at 0x%llx\n", (unsigned long long)at);
    rt_fatal();
  }
  memset(c_ptr(nx_fb_buf, NX_FB_SIZE, at), 0, (size_t)NX_FB_SIZE);
  cpu->x[0] = 0;
}

/* void *framebufferBegin(Framebuffer *fb, u32 *out_stride): the linear buffer, the same every frame, as libnx's
 * linear mode returns its shadow buffer; *out_stride (when not null) gets 5120. Needs framebufferMakeLinear first
 * (libnx's non-linear mode, block-linear buffers, is not supported). */
void rt_nx_framebufferBegin(guest_cpu *cpu, uint64_t at)
{
  nx_fb_check(cpu, "framebufferBegin", at);
  if (!nx_fb_buf)
    nx_fb_fail("framebufferBegin without framebufferMakeLinear", at);
  if (cpu->x[1])
    g_st32(cpu->x[1], NX_FB_STRIDE, at);
  cpu->x[0] = nx_fb_buf;
}

/* void framebufferEnd(Framebuffer *fb): the host's framebuffer hook with the buffer's bytes as the guest wrote them
 * (R, G, B, A for each pixel) and the stride. */
void rt_nx_framebufferEnd(guest_cpu *cpu, uint64_t at)
{
  nx_fb_check(cpu, "framebufferEnd", at);
  if (!nx_fb_buf)
    nx_fb_fail("framebufferEnd without framebufferMakeLinear", at);
  rt_nx_host_framebuffer(c_ptr(nx_fb_buf, NX_FB_SIZE, at), NX_FB_STRIDE);
}

/* void framebufferClose(Framebuffer *fb): frees the buffer and forgets the framebuffer; nothing for one that was not
 * created, as libnx does nothing for one that is not initialised. */
void rt_nx_framebufferClose(guest_cpu *cpu, uint64_t at)
{
  if (!nx_fb || cpu->x[0] != nx_fb)
    return;
  if (nx_fb_buf)
    c_release(nx_fb_buf, c_block(nx_fb_buf), at);
  nx_fb_buf = 0;
  nx_fb = 0;
}

/* ---- romfs:/ (039; docs/translator.md, "SDL2 files and images (039)") */

#define NX_ROMFS_NOT_FOUND 0x1359u /* libnx's "not found" */

static uint64_t nx_romfs_mounts; /* the mounts not unmounted yet */

/* Whether the guest string at name is "romfs". */
static int nx_is_romfs(uint64_t name, uint64_t at)
{
  return c_strnlen(name, 6, at) == 5 && memcmp(c_str(name), "romfs", 5) == 0;
}

/* Result romfsMountSelf(const char *name): "romfs" only. Returns 0, also for a program without files. */
void rt_nx_romfsMountSelf(guest_cpu *cpu, uint64_t at)
{
  if (!nx_is_romfs(cpu->x[0], at)) {
    fprintf(stderr, "recomp: romfsMountSelf of a name other than romfs at 0x%llx is not supported\n",
            (unsigned long long)at);
    rt_fatal();
  }
  nx_romfs_mounts++;
  nx_romfs_mounted = 1;
  cpu->x[0] = 0;
}

/* Result romfsUnmount(const char *name): one unmount ends romfs: whatever the number of mounts, as in libnx, where every
 * mount replaces the device of that name. */
void rt_nx_romfsUnmount(guest_cpu *cpu, uint64_t at)
{
  if (!nx_is_romfs(cpu->x[0], at) || !nx_romfs_mounts) {
    cpu->x[0] = NX_ROMFS_NOT_FOUND;
    return;
  }
  nx_romfs_mounts--;
  nx_romfs_mounted = 0;
  cpu->x[0] = 0;
}
