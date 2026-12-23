/* xlat_sdlaudio (ticket 038): tests/switch/sdlaudio, an SDL2 program built with devkitA64 and devkitPro's SDL2 portlib
 * and translated by generate.sh into sdlaudio.c, runs on the host, as xlat_sdlinput (037) does, with the same pads and
 * quit script, the runtime's virtual clock and audio.h's simulated sound device. The program prints what its audio calls
 * give; at each close of the device this prints an "audio" line with the hash of its samples (audio.h), at each
 * checkpoint of xlat_sdlrender's frames.h "frame <n> hash <FNV-1a 64 of the frame's bytes>" (R, G, B, A per pixel), and
 * at the end "frames <n>". The PS3's test build (tests/switch-ps3-emulator/sdlaudio_frames) prints the same lines. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#define RT_SDL_HOST_AUDIO
#include "../../../translator/runtime/runtime.c"

#include "../xlat_sdlinput/input.h"
#include "../xlat_sdlrender/frames.h"
#include "audio.h"

#define FRAME_HEIGHT 720u

static uint32_t frames;

static void done(void)
{
  printf("frames %u\n", (unsigned)frames);
  fflush(stdout);
}

int rt_sdl_host_pad(int index, rt_sdl_pad *pad)
{
  return sdlinput_script_pad(frames, index, pad);
}

int rt_nx_host_running(void)
{
  return sdlinput_script_running(frames);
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
  if (sdlrender_checkpoint(frames))
    printf("frame %u hash %016llx\n", (unsigned)frames,
           (unsigned long long)sdlrender_fnv1a64(rgba, (size_t)stride * FRAME_HEIGHT));
}

#include "sdlaudio.c"
