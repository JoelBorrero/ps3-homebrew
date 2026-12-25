/* xlat_sdlwindow (ticket 048): tests/switch/sdlwindow, an SDL2 program built with devkitA64 and devkitPro's SDL2 portlib and
 * translated by generate.sh into sdlwindow.c, runs on the host, as xlat_sdlcolours (042) does. The software renderer draws
 * every frame here (no RT_SDL_HOST_PICTURE). At script.h's checkpoints this prints "frame <n> hash <FNV-1a 64 of the frame's
 * bytes>" (R, G, B, A per pixel) for a 1280x720 window, with the size after <n> for any other, and at the end "frames <n>".
 * The PS3's test build (tests/switch-ps3-emulator/sdlwindow_frames) prints the same lines.
 * SDLWINDOW_DUMP=<folder> (not set by the lanes) also writes each checkpoint's frame there, as <n>.rgba. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_WINDOW
#include "../../../translator/runtime/runtime.c"

#include "../xlat_sdlrender/frames.h"
#include "script.h"

static uint32_t frames;

static void done(void)
{
  printf("frames %u\n", (unsigned)frames);
  fflush(stdout);
}

int rt_nx_host_running(void)
{
  return sdlwindow_script_running(frames);
}

/* The program calls no libnx function that needs these. */
uint64_t rt_nx_host_buttons(void)
{
  return 0;
}

void rt_nx_host_present(void)
{
}

void rt_nx_host_exit(void)
{
}

static void dump(const uint8_t *rgba, size_t size)
{
  const char *folder = getenv("SDLWINDOW_DUMP");
  char path[512];
  if (!folder || !*folder)
    return;
  snprintf(path, sizeof path, "%s/%u.rgba", folder, (unsigned)frames);
  FILE *f = fopen(path, "wb");
  if (!f || fwrite(rgba, 1, size, f) != size || fclose(f) != 0)
    printf("cannot write a frame\n");
}

/* Counts a frame; at a checkpoint prints its line, with size before "hash", and dumps it. */
static void frame(const char *size, const uint8_t *rgba, size_t bytes)
{
  if (frames == 0)
    atexit(done);
  frames++;
  if (!sdlwindow_checkpoint(frames))
    return;
  printf("frame %u %shash %016llx\n", (unsigned)frames, size, (unsigned long long)sdlrender_fnv1a64(rgba, bytes));
  dump(rgba, bytes);
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  frame("", rgba, (size_t)stride * 720);
}

void rt_sdl_host_window(const uint8_t *rgba, uint32_t stride, uint32_t width, uint32_t height)
{
  char size[24];
  snprintf(size, sizeof size, "%ux%u ", (unsigned)width, (unsigned)height);
  frame(size, rgba, (size_t)stride * height);
}

#include "sdlwindow.c"
