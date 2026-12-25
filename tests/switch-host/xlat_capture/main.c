/* xlat_capture (ticket 053): Capture the Flag (third_party/capture, with ports/capture's patch and SDL2 part), built with
 * devkitA64 and devkitPro's SDL2 portlib and translated by generate.sh into capture.c, plays script.h's game on the host,
 * with the runtime's virtual clock and xlat_sdlaudio's simulated sound device. Its files (romfs:/) come from the folder
 * that generate.sh made, through apps/sdlrender's romfs.h, as on the PS3. At each checkpoint this prints "frame <n> hash
 * <FNV-1a 64 of the 1280x720 picture's bytes>" (R, G, B, A per pixel), at the end the "audio" line with the hash of the
 * samples (audio.h), and "frames <n>". Every frame must be a small picture that the PS3's RSX scales (042): one that
 * comes to the framebuffer hook instead is an error line. The PS3's test build
 * (tests/switch-ps3-emulator/capture_frames) prints the same lines.
 * ../xlat_capture_match/main.c includes this file with another script, CAPTURE_SCRIPT, whose capture_drawn says which frames'
 * copies into the game's own textures are made, when it defines CAPTURE_DRAWN. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#define RT_SDL_HOST_AUDIO
#define RT_SDL_HOST_FILES
#define RT_SDL_HOST_PICTURE
#include "../../../translator/runtime/runtime.c"

#ifndef CAPTURE_SCRIPT
#define CAPTURE_SCRIPT "script.h"
#endif
#include "../../../apps/sdlrender/source/picture.c"
#include "../../../engine/src/font8x8.c" /* sprite.c uses it, and picture.c uses sprite.c */
#include "../../../engine/src/sprite.c"
#include "../../../apps/sdlrender/source/romfs.h"
#include "../xlat_sdlaudio/audio.h"
#include "../xlat_sdlrender/frames.h"
#include "romfs_root.h" /* generate.sh's: ROMFS_ROOT */
#include CAPTURE_SCRIPT

static uint32_t frames;

static void done(void)
{
  printf("frames %u\n", (unsigned)frames);
  fflush(stdout);
}

static void frame_begin(void)
{
  if (frames == 0)
    atexit(done);
  frames++;
}

int rt_sdl_host_pad(int index, rt_sdl_pad *pad)
{
  return capture_script_pad(frames, index, pad);
}

int rt_sdl_host_file(const char *path, uint8_t **data, uint32_t *size)
{
  return romfs_load(ROMFS_ROOT, path, data, size);
}

int rt_nx_host_running(void)
{
  return capture_script_running(frames);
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

void rt_sdl_host_picture(const rt_sdl_picture *p)
{
  static uint8_t composed[1280 * 720 * 4];
  frame_begin();
  if (!capture_checkpoint(frames))
    return;
  picture_compose(composed, p);
  printf("frame %u hash %016llx\n", (unsigned)frames, (unsigned long long)sdlrender_fnv1a64(composed, sizeof composed));
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  (void)rgba;
  (void)stride;
  frame_begin();
  printf("frame %u: error, the RSX cannot scale it\n", (unsigned)frames);
}

#ifdef CAPTURE_DRAWN
/* Nearly all of a long game's time goes into pictures that nobody looks at. The copy to the screen is always made. */
static void render_copy(guest_cpu *cpu, uint64_t at)
{
  const sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderCopy", at);
  if (r->target && !capture_drawn(frames + 1))
    cpu->x[0] = 0;
  else
    rt_sdl_SDL_RenderCopy(cpu, at);
}
#define rt_sdl_SDL_RenderCopy render_copy
#endif

#include "capture.c"
