/* xlat_sdlsurface (ticket 036): tests/switch/sdlsurface, an SDL2 program built with devkitA64 and devkitPro's SDL2 portlib
 * and translated by generate.sh into sdlsurface.c, runs on the host, as xlat_sdlrender (034) does. At each checkpoint of
 * xlat_sdlrender's frames.h this prints "frame <n> hash <FNV-1a 64 of the frame's bytes>" (R, G, B, A per pixel), and
 * at the end "frames <n>"; the program itself prints the fields of two surfaces and their formats first. The PS3's test build
 * (tests/switch-ps3-emulator/sdlsurface_frames) prints the same lines. */
#define RT_NX_HOST_FRAMEBUFFER
#include "../../../translator/runtime/runtime.c"

#include "../xlat_sdlrender/frames.h"

#define FRAME_HEIGHT 720u

static uint32_t frames;

static void done(void)
{
  printf("frames %u\n", (unsigned)frames);
  fflush(stdout);
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  if (frames == 0)
    atexit(done);
  frames++;
  if (sdlrender_checkpoint(frames))
    printf("frame %u hash %016llx\n", (unsigned)frames,
           (unsigned long long)sdlrender_fnv1a64(rgba, (size_t)stride * FRAME_HEIGHT));
}

#include "sdlsurface.c"
