/* xlat_mallard (ticket 063): Mallard (third_party/mallard, with ports/mallard's patch and SDL2 part and ports/libdragon), built with
 * devkitA64 and devkitPro's SDL2 portlib and translated by generate.sh into mallard.c, plays script.h's game on the host, with the
 * runtime's virtual clock and xlat_sdlaudio's simulated sound device. Its files (romfs:/) come from the folder that generate.sh made,
 * through apps/sdlrender's romfs.h, as on the PS3. At each checkpoint this prints "frame <n> hash <FNV-1a 64 of the 1280x720 picture's
 * bytes>" (R, G, B, A per pixel), at the end the "audio" line with the hash of the samples (audio.h), and "frames <n>". Every frame
 * must be a small picture that the PS3's RSX scales (042): one that comes to the framebuffer hook instead is an error line. The PS3's
 * test build (tests/switch-ps3-emulator/mallard_frames) prints the same lines.
 * The game runs in a process of its own, with a folder made for this run, through apps/sdlrender's saves.h, as on the PS3. It leaves the
 * music off. A second process starts with that folder: it must be silent, turns the music on, and must delete the file. That prints a
 * line only when it is wrong. */
#define _XOPEN_SOURCE 700
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#define RT_SDL_HOST_AUDIO
#define RT_SDL_HOST_FILES
#define RT_SDL_HOST_PICTURE
#define RT_HOST_SAVES
#include "../../../translator/runtime/runtime.c"

#include "../../../apps/sdlrender/source/picture.c"
#include "../../../engine/src/font8x8.c" /* sprite.c uses it, and picture.c uses sprite.c */
#include "../../../engine/src/sprite.c"
#include "../../../apps/sdlrender/source/romfs.h"
#include "../../../apps/sdlrender/source/saves.h"
#define rt_sdl_host_audio_write device_write /* these are wrapped below */
#define rt_sdl_host_audio_close device_close
#include "../xlat_sdlaudio/audio.h"
#undef rt_sdl_host_audio_write
#undef rt_sdl_host_audio_close
#include "../xlat_sdlsave/processes.h"
#include "../xlat_sdlrender/frames.h"
#include "romfs_root.h" /* generate.sh's: ROMFS_ROOT */
#include "script.h"

static uint32_t frames;
static char save_root[600];
static int kept;             /* this is the second process */
static int early, late;      /* it heard something before the first press, and with the music on */

void rt_sdl_host_audio_write(const int16_t *lr, uint32_t n)
{
  for (uint32_t i = 0; i < 2 * n; i++) {
    early |= frames < MALLARD_KEPT_PRESS && lr[i];
    late |= frames >= MALLARD_KEPT_ON && lr[i];
  }
  device_write(lr, n);
}

void rt_sdl_host_audio_close(void)
{
  if (kept)
    return; /* it prints a line */
  device_close();
}

int rt_host_save_load(const char *path, uint8_t **data, uint32_t *size)
{
  return saves_load(save_root, path, data, size);
}

int rt_host_save_store(const char *path, const uint8_t *data, uint32_t size)
{
  return saves_store(save_root, path, data, size);
}

int rt_host_save_remove(const char *path)
{
  return saves_remove(save_root, path);
}

static void done(void)
{
  if (kept) {
    if (early)
      printf("MUSIC OFF is not kept: the title is not silent\n");
    if (!late)
      printf("no music after MUSIC ON\n");
    fflush(stdout);
    return;
  }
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
  if (kept)
    return mallard_kept_pad(frames, index, pad);
  return mallard_script_pad(frames, index, pad);
}

int rt_sdl_host_file(const char *path, uint8_t **data, uint32_t *size)
{
  return romfs_load(ROMFS_ROOT, path, data, size);
}

int rt_nx_host_running(void)
{
  if (kept)
    return frames < MALLARD_KEPT_FRAMES;
  return mallard_script_running(frames);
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
  if (!mallard_checkpoint(frames))
    return;
  if (kept)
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

#define main mallard_guest_main
#include "mallard.c"
#undef main

/* Runs the game in a process and prints what it wrote. Returns whether it ended well. */
static int run(const char *dir)
{
  char *said = NULL;
  const int status = processes_run(dir, "said", mallard_guest_main, &said);
  printf("%s", said ? said : "");
  free(said);
  if (status != 0)
    printf("the game ended with %d\n", status);
  return status == 0;
}

int main(void)
{
  char dir[500];
  if (!processes_folder(dir, sizeof dir))
    return 1;
  snprintf(save_root, sizeof save_root, "%s/save", dir);
  int ok = run(dir);
  char file[700];
  snprintf(file, sizeof file, "%s/mallard-music-off", save_root);
  kept = 1;
  if (access(file, F_OK) != 0)
    ok = 0, printf("MUSIC OFF saved nothing\n");
  ok &= run(dir);
  if (access(file, F_OK) == 0)
    ok = 0, printf("MUSIC ON left the file\n");
  if (!processes_clean(dir)) {
    printf("%s is not empty\n", dir);
    ok = 0;
  }
  return !ok;
}
