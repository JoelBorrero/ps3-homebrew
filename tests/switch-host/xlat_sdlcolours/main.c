/* xlat_sdlcolours (ticket 042): tests/switch/sdlcolours, an SDL2 program built with devkitA64 and devkitPro's SDL2 portlib
 * and translated by generate.sh into sdlcolours.c, runs on the host, as xlat_sdlrender (034) does. The software renderer
 * draws every frame here (no RT_SDL_HOST_PICTURE). At script.h's checkpoints this prints "frame <n> hash <FNV-1a 64 of the
 * frame's bytes>" (R, G, B, A per pixel), and at the end "frames <n>". The PS3's test build
 * (tests/switch-ps3-emulator/sdlcolours_frames) prints the same lines, 220 of its frames through the picture hook: so what
 * the hook gets stands for the software renderer's picture.
 * SDLCOLOURS_DUMP=<folder> (not set by the lanes) also writes each checkpoint's frame there, as <n>.rgba. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#include "../../../translator/runtime/runtime.c"

#include "../xlat_sdlrender/frames.h"
#include "script.h"

#define FRAME_HEIGHT 720u

static uint32_t frames;

static void done(void)
{
  printf("frames %u\n", (unsigned)frames);
  fflush(stdout);
}

int rt_nx_host_running(void)
{
  return sdlcolours_script_running(frames);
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
  const char *folder = getenv("SDLCOLOURS_DUMP");
  char path[512];
  if (!folder || !*folder)
    return;
  snprintf(path, sizeof path, "%s/%u.rgba", folder, (unsigned)frames);
  FILE *f = fopen(path, "wb");
  if (!f || fwrite(rgba, 1, size, f) != size || fclose(f) != 0)
    printf("cannot write a frame\n");
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  if (frames == 0)
    atexit(done);
  frames++;
  if (!sdlcolours_checkpoint(frames))
    return;
  printf("frame %u hash %016llx\n", (unsigned)frames,
         (unsigned long long)sdlrender_fnv1a64(rgba, (size_t)stride * FRAME_HEIGHT));
  dump(rgba, (size_t)stride * FRAME_HEIGHT);
}

#include "sdlcolours.c"
