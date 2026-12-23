/* xlat_sdlsave (ticket 041): tests/switch/sdlsave, an SDL2 program that saves files, built with devkitA64 and devkitPro's
 * SDL2 portlib and translated by generate.sh into sdlsave.c, runs on the host, as xlat_sdlfiles (039) does, with the same
 * pads and quit script. Its files go to a folder made for this run, through apps/sdlrender's saves.h, as on the PS3.
 * The program runs in a child process; this prints what it wrote, with the frame hashes at xlat_sdlrender's checkpoints
 * and "frames <n>", the same lines as the PS3's test build (tests/switch-ps3-emulator/sdlsave_frames). Then a second process
 * runs on the same folder. Its "found" lines must be the first one's "saved" lines, and its frames, drawn from a saved
 * file, the first one's; when they are, nothing more is printed. */
#define _XOPEN_SOURCE 700
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#define RT_HOST_SAVES
#include "../../../translator/runtime/runtime.c"

#include <sys/wait.h>

#include "../../../apps/sdlrender/source/saves.h"
#include "../xlat_sdlinput/input.h"
#include "../xlat_sdlrender/frames.h"
#include "../xlat_sdlsave/processes.h"

#define FRAME_HEIGHT 720u

static uint32_t frames;
static char save_root[600];

static void done(void)
{
  printf("frames %u\n", (unsigned)frames);
  fflush(stdout);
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

#define main sdlsave_guest_main
#include "sdlsave.c"
#undef main

/* The next line of s that starts with word, or with "frame"; its text after the word. */
static const char *next_line(const char **s, const char *word)
{
  while (*s && **s) {
    const char *line = *s;
    const char *end = strchr(line, '\n');
    *s = end ? end + 1 : NULL;
    if (!strncmp(line, word, strlen(word)))
      return line + strlen(word);
    if (!strncmp(line, "frame", 5))
      return line;
  }
  return NULL;
}

int main(void)
{
  int failed = 1, lines = 0;
  char dir[500], *first = NULL, *second = NULL;
  if (!processes_folder(dir, sizeof dir))
    return 1;
  snprintf(save_root, sizeof save_root, "%s/save", dir);
  const int status = processes_run(dir, "first", sdlsave_guest_main, &first);
  printf("%s", first ? first : "");
  if (status != 0) {
    printf("the first process ended with %d\n", status);
  } else if (processes_run(dir, "second", sdlsave_guest_main, &second) != 0) {
    printf("the second process failed:\n%s", second ? second : "");
  } else {
    const char *a = first, *b = second, *x, *y;
    do {
      x = next_line(&a, "saved ");
      y = next_line(&b, "found ");
      lines++;
    } while (x && y && strcspn(x, "\n") == strcspn(y, "\n") && !strncmp(x, y, strcspn(x, "\n")));
    failed = x || y || lines != 12; /* 5 files, 5 frames, "frames 120", and the end */
    if (failed)
      printf("the second process does not find what the first one saved:\n%s", second);
  }
  free(first);
  free(second);
  if (!processes_clean(dir)) {
    printf("%s is not empty\n", dir);
    failed = 1;
  }
  return failed;
}
