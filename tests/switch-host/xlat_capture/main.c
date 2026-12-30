/* xlat_capture (tickets 053, 056 and 059): Capture the Flag (third_party/capture, with ports/capture's patch and SDL2 part), built with
 * devkitA64 and devkitPro's SDL2 portlib and translated by generate.sh into capture.c, plays script.h's game on the host,
 * with the runtime's virtual clock and xlat_sdlaudio's simulated sound device. Its files (romfs:/) come from the folder
 * that generate.sh made, through apps/sdlrender's romfs.h, as on the PS3. At each checkpoint this prints "frame <n> hash
 * <FNV-1a 64 of the 1280x720 picture's bytes>" (R, G, B, A per pixel), at the end the "audio" line with the hash of the
 * samples (audio.h), and "frames <n>". Every frame must be a small picture that the PS3's RSX scales (042): one that
 * comes to the framebuffer hook instead is an error line. The PS3's test build
 * (tests/switch-ps3-emulator/capture_frames) prints the same lines.
 * The game runs in a process of its own, with a folder made for this run, through apps/sdlrender's saves.h, as on the PS3. It
 * leaves the music off. A second process starts with that folder: it must be silent, turns the music on, and must delete the
 * file. Then it goes through pauses, RESTART and QUIT TO TITLE, and its sound must have script.h's CAPTURE_KEPT_HASH. That
 * prints a line only when it is wrong. The first one also saves NORMAL when its match starts. The second goes one step right from
 * there, so it must save HARD. A third one starts with a broken file, which must mean EASY, and starts two
 * matches, on NORMAL and then on EASY: the second choice must be saved too.
 * ../xlat_capture_match/main.c includes this file with another script, CAPTURE_SCRIPT, whose capture_drawn says which frames'
 * copies into the game's own textures are made, when it defines CAPTURE_DRAWN. With
 * CAPTURE_SLOW_NS each file takes that long and more, and the number of gaps in the sound is printed. */
#define _XOPEN_SOURCE 700
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#define RT_SDL_HOST_AUDIO
#define RT_SDL_HOST_FILES
#define RT_SDL_HOST_PICTURE
#define RT_HOST_SAVES
#include "../../../translator/runtime/runtime.c"

#ifndef CAPTURE_SCRIPT
#define CAPTURE_SCRIPT "script.h"
#endif
#include "../../../apps/sdlrender/source/picture.c"
#include "../../../engine/src/font8x8.c" /* sprite.c uses it, and picture.c uses sprite.c */
#include "../../../engine/src/sprite.c"
#include "../../../apps/sdlrender/source/romfs.h"
#include "../../../apps/sdlrender/source/saves.h"
#define rt_sdl_host_audio_wanted device_wanted /* these are wrapped below */
#define rt_sdl_host_audio_write device_write
#define rt_sdl_host_audio_close device_close
#include "../xlat_sdlaudio/audio.h"
#undef rt_sdl_host_audio_wanted
#undef rt_sdl_host_audio_write
#undef rt_sdl_host_audio_close
#include "../xlat_sdlsave/processes.h"
#include "../xlat_sdlrender/frames.h"
#include "romfs_root.h" /* generate.sh's: ROMFS_ROOT */
#include CAPTURE_SCRIPT

#define EMPTY 3584u /* the simulated device wants this many frames when it has none left */

static uint32_t frames;
static int looks;            /* the program's sound has asked the device */
static unsigned gaps;        /* times that it asked too late, after the first */
static char save_root[600];
#ifdef CAPTURE_KEPT_FRAMES
static int kept;             /* 1: this is the second process, 2: the third */
static int early, late;      /* it heard something before the first press, and with the music on */
#endif

uint32_t rt_sdl_host_audio_wanted(void)
{
  const uint32_t n = device_wanted();
  gaps += looks && n >= EMPTY;
  looks = 1;
  return n;
}

void rt_sdl_host_audio_write(const int16_t *lr, uint32_t n)
{
#ifdef CAPTURE_KEPT_FRAMES
  for (uint32_t i = 0; i < 2 * n; i++) {
    early |= frames < CAPTURE_KEPT_PRESS && lr[i];
    late |= frames >= CAPTURE_KEPT_ON && lr[i];
  }
#endif
  device_write(lr, n);
}

void rt_sdl_host_audio_close(void)
{
#ifdef CAPTURE_KEPT_FRAMES
  if (kept)
    return; /* it prints a line */
#endif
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
#ifdef CAPTURE_KEPT_FRAMES
  if (kept == 2)
    return;
  if (kept) {
    if (early)
      printf("MUSIC OFF is not kept: the title is not silent\n");
    if (!late)
      printf("no music after MUSIC ON\n");
    if (sdlaudio_hash != CAPTURE_KEPT_HASH)
      printf("the second start's sound has hash %016llx\n", (unsigned long long)sdlaudio_hash);
    fflush(stdout);
    return;
  }
#endif
#ifdef CAPTURE_SLOW_NS
  printf("gaps %u\n", gaps);
#endif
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
#ifdef CAPTURE_KEPT_FRAMES
  if (kept)
    return kept == 1 ? capture_kept_pad(frames, index, pad) : capture_broken_pad(frames, index, pad);
#endif
  return capture_script_pad(frames, index, pad);
}

int rt_sdl_host_file(const char *path, uint8_t **data, uint32_t *size)
{
  const int rc = romfs_load(ROMFS_ROOT, path, data, size);
#ifdef CAPTURE_SLOW_NS
  if (rc == 1)
    sdl_clock += CAPTURE_SLOW_NS + *size * UINT64_C(50); /* the runtime's virtual clock */
#endif
  return rc;
}

int rt_nx_host_running(void)
{
#ifdef CAPTURE_KEPT_FRAMES
  if (kept)
    return frames < (kept == 1 ? CAPTURE_KEPT_FRAMES : CAPTURE_BROKEN_FRAMES);
#endif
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
#ifdef CAPTURE_KEPT_FRAMES
  if (kept)
    return;
#endif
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

#define main capture_guest_main
#include "capture.c"
#undef main

/* Runs the game in a process and prints what it wrote. Returns whether it ended well. */
static int run(const char *dir)
{
  char *said = NULL;
  const int status = processes_run(dir, "said", capture_guest_main, &said);
  printf("%s", said ? said : "");
  free(said);
  if (status != 0)
    printf("the game ended with %d\n", status);
  return status == 0;
}

#ifdef CAPTURE_KEPT_FRAMES
/* Whether the kept level is this digit, and nothing more. */
static int level_kept(char digit, const char *when)
{
  uint8_t *data = NULL;
  uint32_t size = 0;
  const int ok = saves_load(save_root, "capture-level", &data, &size) == 1 && size == 1 && data[0] == digit;
  if (!ok)
    printf("%s, the kept level is not %c\n", when, digit);
  free(data);
  return ok;
}
#endif

int main(void)
{
  char dir[500];
  if (!processes_folder(dir, sizeof dir))
    return 1;
  snprintf(save_root, sizeof save_root, "%s/save", dir);
  int ok = run(dir);
#ifdef CAPTURE_KEPT_FRAMES
  char file[700];
  snprintf(file, sizeof file, "%s/capture-music-off", save_root);
  kept = 1;
  ok &= level_kept('1', "after the first start");
  if (access(file, F_OK) != 0)
    ok = 0, printf("MUSIC OFF saved nothing\n");
  ok &= run(dir);
  if (access(file, F_OK) == 0)
    ok = 0, printf("MUSIC ON left the file\n");
  ok &= level_kept('0', "after the second start");
  if (saves_store(save_root, "capture-level", (const uint8_t *)"x", 1) != 0)
    ok = 0, printf("no broken level to start with\n");
  kept = 2;
  ok &= run(dir);
  ok &= level_kept('2', "after two matches from a broken file");
#endif
  if (!processes_clean(dir)) {
    printf("%s is not empty\n", dir);
    ok = 0;
  }
  return !ok;
}
