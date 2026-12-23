/* xlat_sdlfiles (ticket 039): tests/switch/sdlfiles, an SDL2 program built with devkitA64 and devkitPro's SDL2 portlib
 * and translated by generate.sh into sdlfiles.c, runs on the host, as xlat_sdlaudio (038) does, with the same pads, quit
 * script, virtual clock and simulated sound device. Its files (romfs:/) come from the folder generate.sh made, through
 * apps/sdlrender's romfs.h, as on the PS3. The program prints what it loads; this prints the "audio" line, the frame
 * hashes at xlat_sdlrender's checkpoints and "frames <n>". The PS3's test build
 * (tests/switch-ps3-emulator/sdlfiles_frames) prints the same lines. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#define RT_SDL_HOST_AUDIO
#define RT_SDL_HOST_FILES
#include "../../../translator/runtime/runtime.c"

#include "../../../apps/sdlrender/source/romfs.h"
#include "../xlat_sdlaudio/audio.h"
#include "../xlat_sdlinput/input.h"
#include "../xlat_sdlrender/frames.h"
#include "romfs_root.h" /* generate.sh's: ROMFS_ROOT */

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

int rt_sdl_host_file(const char *path, uint8_t **data, uint32_t *size)
{
  return romfs_load(ROMFS_ROOT, path, data, size);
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

#include "sdlfiles.c"
