/* xlat_starfall (ticket 040): Starfall (third_party/starfall, with ports/starfall/starfall.patch), an SDL2 game built
 * with devkitA64 and devkitPro's SDL2 portlib and translated by generate.sh into starfall.c, plays script.h's game on
 * the host, with the runtime's virtual clock and xlat_sdlaudio's simulated sound device. The game prints a line at a new
 * wave, a hit and a power-up; at each checkpoint this prints "frame <n> hash <FNV-1a 64 of the frame's bytes>" (R, G, B,
 * A per pixel) and picture.h's check, at the end the "audio" line with the hash of the samples (audio.h), and "frames
 * <n>". The PS3's test build (tests/switch-ps3-emulator/starfall_frames) prints the same lines.
 * What the game saves stays in host memory here (guest.h, RT_HOST_SAVES): this script ends before it saves anything.
 * xlat_starfall_boss/main.c includes this file with another script, STARFALL_SCRIPT, whose starfall_shown sees every frame
 * when it defines STARFALL_SHOWN. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#define RT_SDL_HOST_AUDIO
#include "../../../translator/runtime/runtime.c"

#ifndef STARFALL_SCRIPT
#define STARFALL_SCRIPT "script.h"
#endif
#include "../xlat_sdlaudio/audio.h"
#include "../xlat_sdlrender/frames.h"
#include "picture.h"
#include STARFALL_SCRIPT

#define FRAME_HEIGHT 720u

static uint32_t frames;

static void done(void)
{
  printf("frames %u\n", (unsigned)frames);
  fflush(stdout);
}

int rt_sdl_host_pad(int index, rt_sdl_pad *pad)
{
  return starfall_script_pad(frames, index, pad);
}

int rt_nx_host_running(void)
{
  return starfall_script_running(frames);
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

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  if (frames == 0)
    atexit(done);
  frames++;
  if (starfall_checkpoint(frames))
    printf("frame %u hash %016llx, %s\n", (unsigned)frames,
           (unsigned long long)sdlrender_fnv1a64(rgba, (size_t)stride * FRAME_HEIGHT), starfall_picture(rgba, stride));
#ifdef STARFALL_SHOWN
  starfall_shown(frames, rgba, stride);
#endif
}

#include "starfall.c"
