/* SDL2 render test (tickets 034 to 048; docs/sdlrender.md): tests/switch/sdlrender, or with SDLRENDER_PROGRAM
 * tests/switch/sdlview, sdlsurface, sdlinput, sdlaudio, sdlfiles, sdlsave, sdlcolours or sdlwindow, or the game Starfall (040;
 * docs/starfall.md), Capture the Flag (053; docs/capture.md), Hydra Harmonics (060; docs/hydra.md), Fjordrally (062;
 * docs/fjordrally.md) or Mallard (063; docs/mallard.md), is an SDL2 program built with devkitA64 and devkitPro's
 * SDL2 portlib. Translated to C by translator/recomp.py while the program is built (guest.c), it runs as a PSL1GHT program.
 * Its SDL calls go to the runtime's wrappers (translator/runtime/sdl.c), whose software renderer hands each
 * SDL_RenderPresent's 1280x720 picture to the framebuffer hook here, which copies it to the RSX's memory and draws it
 * over the whole screen, with Switch Breakout's frame upload (apps/breakout/source/frame.c, shared by file name in the
 * Makefile). A frame that is only a colour and one small picture comes to the picture hook instead (042), and the RSX
 * scales it. The frame of a window that is not 1280x720 comes to the window hook (048), and the RSX scales that too.
 * video_flip waits for the previous flip, so the program shows one picture per display frame. The program draws 120 frames
 * and quits; sdlinput, sdlcolours, sdlwindow and the games run until the XMB asks them to quit (or SELECT on a game's title).
 *
 * The other hooks (037; guest.h) serve SDL's events, pads and time:
 * - rt_nx_host_running, at every pump: polls the sysutil callback; 0 once the XMB asks the program to quit;
 * - rt_sdl_host_pad: pads 0 to 6, converted by padmap.h; the 8th is never plugged in;
 * - rt_sdl_host_ns and rt_sdl_host_delay: the time base in nanoseconds, and sysUsleep;
 * - rt_sdl_host_audio_*, the sound device (038): in audioport.c;
 * - rt_sdl_host_file (039): the program's romfs:/, a folder named romfs next to the program, read by romfs.h;
 * - rt_host_save_load, _store and _remove (041): what the program saves, in a folder named save next to the program,
 *   kept by saves.h;
 * - rt_nx_host_buttons, _present and _exit, which no program here needs: nothing.
 *
 * SDLRENDER_TEST_FRAMES=<n> (the emulator lane's test build, n = 120) also prints "frame <n> hash <FNV-1a 64>" at
 * tests/switch-host/xlat_sdlrender/frames.h's checkpoints, over the 1280x720 picture's bytes (made here in plain C when
 * the RSX scales the frame), and
 * "frames <n>" at exit, exactly as the switch-host test does, so the two lanes' expected outputs are the same file.
 * It takes the pads and the quit request from tests/switch-host/xlat_sdlinput/input.h's script, the time from sdl.c's
 * virtual clock and the sound device from tests/switch-host/xlat_sdlaudio/audio.h, which hashes the samples, so its
 * events and its sound are the switch-host tests' too. Its files come from the disk, and its saved files go there, as
 * the normal build's do. The normal build prints where they are when the first is asked for, every save that fails, and
 * "sdlrender: done after <n> frames" at exit instead. Starfall's test build (n = 780) takes the pads, the checkpoints
 * and the end from tests/switch-host/xlat_starfall/script.h, and prints that folder's picture.h's check after each hash;
 * sdlcolours's (n = 400) has xlat_sdlcolours/script.h, sdlwindow's (n = 90) xlat_sdlwindow/script.h, Capture the
 * Flag's (n = 889) xlat_capture/script.h, Hydra Harmonics' (n = 900) xlat_hydra/script.h, Fjordrally's (n = 785)
 * xlat_fjordrally/script.h and Mallard's (n = 420) xlat_mallard/script.h. The seven print an error at exit when the RSX scaled too few frames. The games'
 * normal builds also print, every 600 frames, how long a frame's work took (work_time below). The guest's own output (what
 * the program prints) goes to stdout, the TTY, in both.
 *
 * Byte order: the picture's bytes go to the RSX's memory as they are (R, G, B, A); picture.h says how it reads them. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* PSL1GHT's headers write inline assembly with the GNU keyword asm, which -std=c11 (needed by guest.h) does not
 * have; __asm__ means the same in every mode. */
#define asm __asm__
#include <io/pad.h>
#include <ppu-asm.h>
#include <sys/process.h>
#include <sys/systime.h>
#include <sysutil/sysutil.h>
#undef asm

#include "frame.h" /* apps/breakout/source/frame.h */
#include "guest.h" /* translator/runtime/guest.h: the host hooks (the runtime is in guest.c) */
#include "picture.h"
#include "romfs.h"
#include "saves.h"
#include "video.h" /* engine/ps3/video.h */
#ifdef SDLRENDER_TEST_FRAMES
#include "audio.h"  /* tests/switch-host/xlat_sdlaudio/audio.h: the simulated sound device */
#include "frames.h" /* tests/switch-host/xlat_sdlrender/frames.h */
#ifdef SDLRENDER_STARFALL
#include "xlat_starfall/picture.h" /* tests/switch-host/xlat_starfall/picture.h */
#include "xlat_starfall/script.h"
#define PICTURES STARFALL_FRAMES /* the frames that the picture hook must get, at least */
#define checkpoint starfall_checkpoint
#define script_pad starfall_script_pad
#define script_running starfall_script_running
#elif defined(SDLRENDER_CAPTURE)
#include "xlat_capture/script.h" /* tests/switch-host/xlat_capture/script.h */
#define PICTURES CAPTURE_FRAMES
#define checkpoint capture_checkpoint
#define script_pad capture_script_pad
#define script_running capture_script_running
#elif defined(SDLRENDER_HYDRA)
#include "xlat_hydra/script.h" /* tests/switch-host/xlat_hydra/script.h */
#define PICTURES HYDRA_FRAMES
#define checkpoint hydra_checkpoint
#define script_pad hydra_script_pad
#define script_running hydra_script_running
#elif defined(SDLRENDER_FJORDRALLY)
#include "xlat_fjordrally/script.h" /* tests/switch-host/xlat_fjordrally/script.h */
#define PICTURES FJORDRALLY_FRAMES
#define checkpoint fj_checkpoint
#define script_pad fj_script_pad
#define script_running fj_script_running
#elif defined(SDLRENDER_MALLARD)
#include "xlat_mallard/script.h" /* tests/switch-host/xlat_mallard/script.h */
#define PICTURES MALLARD_FRAMES
#define checkpoint mallard_checkpoint
#define script_pad mallard_script_pad
#define script_running mallard_script_running
#elif defined(SDLRENDER_COLOURS)
#include "xlat_sdlcolours/script.h" /* tests/switch-host/xlat_sdlcolours/script.h */
#define PICTURES SDLCOLOURS_PICTURES
#define checkpoint sdlcolours_checkpoint
#define script_pad sdlcolours_script_pad
#define script_running sdlcolours_script_running
#elif defined(SDLRENDER_WINDOW)
#include "xlat_sdlwindow/script.h" /* tests/switch-host/xlat_sdlwindow/script.h */
#define PICTURES SDLWINDOW_PICTURES
#define checkpoint sdlwindow_checkpoint
#define script_pad sdlwindow_script_pad
#define script_running sdlwindow_script_running
#else
#include "input.h" /* tests/switch-host/xlat_sdlinput/input.h */
#define checkpoint sdlrender_checkpoint
#define script_pad sdlinput_script_pad
#define script_running sdlinput_script_running
#endif
#else
#include "padmap.h"
#if defined(SDLRENDER_STARFALL)
#define WORK_TIMES "starfall"
#elif defined(SDLRENDER_CAPTURE)
#define WORK_TIMES "capture"
#elif defined(SDLRENDER_HYDRA)
#define WORK_TIMES "hydra"
#elif defined(SDLRENDER_FJORDRALLY)
#define WORK_TIMES "fjordrally"
#elif defined(SDLRENDER_MALLARD)
#define WORK_TIMES "mallard"
#endif
#endif

#define PADS 7

SYS_PROCESS_PARAM(1001, 0x100000)

/* The translated program's main (guest.c). */
int sdlrender_guest_main(void);

static int video_ready; /* video is set up and not yet finished: frames may be drawn */
static uint32_t frames; /* SDL_RenderPresent calls, through any hook; also picks the texture, so all share the turns */
static int running = 1; /* 0 once the XMB asks the program to quit */

/* The folders of the program's files (romfs) and of those it saves (save): next to the program, whose path is argv[0];
 * without one, where the package installs it. */
#define PACKAGE "/dev_hdd0/game/" SDLRENDER_APPID "/USRDIR"
static char romfs_root[1024] = PACKAGE "/romfs", save_root[1024] = PACKAGE "/save";
static int folders_assumed = 1; /* whether argv[0] gave no folder */

static void folders_find(int argc, char **argv) {
  const char *slash = argc > 0 && argv && argv[0] ? strrchr(argv[0], '/') : NULL;
  if (!slash || (size_t)(slash - argv[0]) + sizeof "/romfs" > sizeof romfs_root) return;
  const int n = (int)(slash - argv[0]);
  snprintf(romfs_root, sizeof romfs_root, "%.*s/romfs", n, argv[0]);
  snprintf(save_root, sizeof save_root, "%.*s/save", n, argv[0]);
  folders_assumed = 0;
}

/* The normal build says once where each kind of file is. */
static void say_folder(int *said, const char *what, const char *root) {
#ifdef SDLRENDER_TEST_FRAMES
  (void)what;
  (void)root;
#else
  if (!*said) {
    printf("sdlrender: %s in %s%s\n", what, root, folders_assumed ? " (assumed: argv[0] has no folder)" : "");
    fflush(stdout);
  }
#endif
  *said = 1;
}

int rt_sdl_host_file(const char *path, uint8_t **data, uint32_t *size) {
  static int said;
  say_folder(&said, "files", romfs_root);
  return romfs_load(romfs_root, path, data, size);
}

static int said_saves;

int rt_host_save_load(const char *path, uint8_t **data, uint32_t *size) {
  say_folder(&said_saves, "saves", save_root);
  return saves_load(save_root, path, data, size);
}

int rt_host_save_store(const char *path, const uint8_t *data, uint32_t size) {
  say_folder(&said_saves, "saves", save_root);
  const int rc = saves_store(save_root, path, data, size);
#ifndef SDLRENDER_TEST_FRAMES
  if (rc != 0) {
    printf("sdlrender: %s was not saved (%u bytes)\n", path, (unsigned)size);
    fflush(stdout);
  }
#endif
  return rc;
}

int rt_host_save_remove(const char *path) {
  say_folder(&said_saves, "saves", save_root);
  return saves_remove(save_root, path);
}

static void sysutil_callback(u64 status, u64 param, void *usrdata) {
  (void)param;
  (void)usrdata;
  if (status == SYSUTIL_EXIT_GAME) running = 0;
}

int rt_nx_host_running(void) {
  sysUtilCheckCallback();
#ifdef SDLRENDER_TEST_FRAMES
  if (!script_running(frames)) return 0;
#endif
  return running;
}

uint64_t rt_nx_host_buttons(void) {
  return 0;
}

void rt_nx_host_present(void) {
}

void rt_nx_host_exit(void) {
}

#ifdef SDLRENDER_TEST_FRAMES
int rt_sdl_host_pad(int index, rt_sdl_pad *pad) {
  return script_pad(frames, index, pad);
}
#else
/* Each pad's last data: PSL1GHT reports length 0 when nothing changed since the last read. */
static padmap_raw pad_raw[PADS];

int rt_sdl_host_pad(int index, rt_sdl_pad *pad) {
  padInfo info;
  padData data;
  if (index >= PADS || ioPadGetInfo(&info) != 0) return 0;
  if (!info.status[index]) {
    pad_raw[index] = PADMAP_REST;
    return 0;
  }
  if (ioPadGetData((u32)index, &data) == 0 && data.len > 0)
    pad_raw[index] = (padmap_raw){(uint8_t)data.button[2], (uint8_t)data.button[3], (uint8_t)data.ANA_L_H,
                                  (uint8_t)data.ANA_L_V,   (uint8_t)data.ANA_R_H,   (uint8_t)data.ANA_R_V};
  padmap_convert(&pad_raw[index], pad);
  return 1;
}

/* The time base in nanoseconds, in two parts: ticks * 10^9 would pass 64 bits after 4 minutes. */
uint64_t rt_sdl_host_ns(void) {
  const uint64_t freq = sysGetTimebaseFrequency();
#define asm __asm__
  const uint64_t ticks = __gettime();
#undef asm
  return ticks / freq * 1000000000u + ticks % freq * 1000000000u / freq;
}

#ifdef WORK_TIMES
#define WORK_FRAMES 600
#define WORK_LIMIT_NS 16700000u

static uint64_t idle_ns; /* slept in rt_sdl_host_delay and spent in video_flip since the last present's end */

/* At each present's end, now: a frame's work is the time since the last one's end less idle_ns, so without the wait
 * for the display and the game's own sleep. Every WORK_FRAMES frames, one line with the mean, the largest and how many
 * took more than one display frame at 60 Hz. */
static void work_time(uint64_t now) {
  static uint64_t last, sum, largest;
  static unsigned count, over;
  if (last) {
    const uint64_t work = now - last - idle_ns;
    sum += work;
    if (work > largest) largest = work;
    over += work > WORK_LIMIT_NS;
    if (++count == WORK_FRAMES) {
      printf(WORK_TIMES ": %u frames, work mean %u us, largest %u us, %u over 16.7 ms\n", count,
             (unsigned)(sum / count / 1000), (unsigned)(largest / 1000), over);
      fflush(stdout);
      sum = largest = 0;
      count = over = 0;
    }
  }
  last = now;
  idle_ns = 0;
}
#endif

/* The system gets its callback after each 100 ms slept, across calls: with a sound device open SDL_Delay comes in
 * pieces of 10 ms (038). A piece also fits sysUsleep's 32 bits of microseconds. */
void rt_sdl_host_delay(uint32_t ms) {
  static uint32_t slept; /* since the last callback */
#ifdef WORK_TIMES
  const uint64_t start = rt_sdl_host_ns();
#endif
  while (ms) {
    const uint32_t left = 100 - slept, piece = ms < left ? ms : left;
    sysUsleep(piece * 1000);
    ms -= piece;
    slept += piece;
    if (slept == 100) {
      slept = 0;
      sysUtilCheckCallback();
    }
  }
#ifdef WORK_TIMES
  idle_ns += rt_sdl_host_ns() - start;
#endif
}
#endif

#ifdef SDLRENDER_TEST_FRAMES
#ifdef PICTURES
static uint32_t pictures; /* the frames of the picture hook */
#endif

/* A checkpoint's line, for the 1280x720 picture. */
static void print_hash(const uint8_t *rgba, uint32_t stride) {
  printf("frame %u hash %016llx", (unsigned)frames,
         (unsigned long long)sdlrender_fnv1a64(rgba, (size_t)stride * FRAME_H));
#ifdef SDLRENDER_STARFALL
  printf(", %s", starfall_picture(rgba, stride));
#endif
  printf("\n");
  fflush(stdout);
}
#endif

/* Every hook starts and ends a frame with these. */
static void frame_begin(void) {
  sysUtilCheckCallback();
  frames++;
}

static void frame_end(void) {
#ifdef WORK_TIMES
  const uint64_t start = rt_sdl_host_ns();
  video_flip();
  const uint64_t end = rt_sdl_host_ns();
  idle_ns += end - start;
  work_time(end);
#else
  video_flip();
#endif
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride) {
  frame_begin();
#ifdef SDLRENDER_TEST_FRAMES
  if (checkpoint(frames)) print_hash(rgba, stride);
#endif
  if (!video_ready) return;
  const int texture = (int)(frames % FRAME_TEXTURES);
  frame_upload(rgba, stride, texture);
  frame_draw(texture);
  frame_end();
}

void rt_sdl_host_picture(const rt_sdl_picture *p) {
  frame_begin();
#ifdef SDLRENDER_TEST_FRAMES
#ifdef PICTURES
  pictures++;
#endif
  if (checkpoint(frames)) {
    static uint8_t composed[FRAME_W * FRAME_H * 4];
    picture_compose(composed, p);
    print_hash(composed, FRAME_W * 4);
  }
#endif
  if (!video_ready) return;
  frame_picture(p, (int)(frames % FRAME_TEXTURES));
  frame_end();
}

void rt_sdl_host_window(const uint8_t *rgba, uint32_t stride, uint32_t width, uint32_t height) {
  frame_begin();
#ifdef SDLRENDER_TEST_FRAMES
  if (checkpoint(frames)) {
    printf("frame %u %ux%u hash %016llx\n", (unsigned)frames, (unsigned)width, (unsigned)height,
           (unsigned long long)sdlrender_fnv1a64(rgba, (size_t)stride * height));
    fflush(stdout);
  }
#endif
  if (!video_ready) return;
  frame_window(rgba, stride, width, height, (int)(frames % FRAME_TEXTURES));
  frame_end();
}

/* At exit (the guest's main returned, or it called exit): no frame is drawn after this. */
static void done(void) {
#ifdef SDLRENDER_TEST_FRAMES
  printf("frames %u\n", (unsigned)frames);
  if (frames != (uint32_t)(SDLRENDER_TEST_FRAMES))
    printf("sdlrender: error the program drew %u frames, not %u\n", (unsigned)frames,
           (unsigned)(SDLRENDER_TEST_FRAMES));
#ifdef PICTURES
  if (pictures < PICTURES)
    printf("sdlrender: error the RSX scaled %u frames, not %u\n", (unsigned)pictures, (unsigned)PICTURES);
#endif
#else
  printf("sdlrender: done after %u frames\n", (unsigned)frames);
#endif
  fflush(stdout);
  if (video_ready) {
    video_ready = 0;
    video_finish();
  }
  sysUtilUnregisterCallback(0);
  ioPadEnd();
}

int main(int argc, char **argv) {
  folders_find(argc, argv);
  if (video_init("sdlrender") != 0 || frame_init() != 0) {
    fflush(stdout);
    sysProcessExit(1);
  }
  video_ready = 1;
  ioPadInit(PADS);
#ifndef SDLRENDER_TEST_FRAMES
  for (int i = 0; i < PADS; i++) pad_raw[i] = PADMAP_REST;
#endif
  sysUtilRegisterCallback(0, sysutil_callback, NULL);
  if (atexit(done) != 0) {
    printf("sdlrender: error atexit failed\n");
    done();
    sysProcessExit(1);
  }
  return sdlrender_guest_main();
}
