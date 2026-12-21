/* xlat_sdlrender (ticket 034): tests/switch/sdlrender, an SDL2 program built with devkitA64 and devkitPro's SDL2
 * portlib and translated by generate.sh into sdlrender.c, runs on the host. Its SDL calls go to the runtime's
 * wrappers (translator/runtime/sdl.c), whose renderer hands each SDL_RenderPresent's picture to the framebuffer
 * hook. At each of frames.h's checkpoints this prints "frame <n> hash <FNV-1a 64 of the frame's bytes>" (R, G, B, A
 * per pixel), and at the end "frames <n>"; the program itself prints its "sdl error: [...]" line. The PS3's test
 * build (tests/switch-ps3-emulator/sdlrender_frames) prints the same lines. */
#define RT_NX_HOST_FRAMEBUFFER
#include "../../../translator/runtime/runtime.c"

#include "frames.h"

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

#include "sdlrender.c"
