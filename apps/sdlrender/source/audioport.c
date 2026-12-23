/* The SDL2 wrappers' sound device on the PS3 (ticket 038; docs/sdlrender.md, "Sound"): the runtime's four
 * rt_sdl_host_audio_* hooks (translator/runtime/guest.h) on one 2-channel port of 16 blocks of 256 frames at 48,000 Hz.
 * It makes engine/ps3/extra/audio.c's calls in the same order; that file is not used because it renders the engine's
 * mixer, a whole block at a time. Which blocks to write, and where, is in audioblocks.h.
 *
 * The test build (SDLRENDER_TEST_FRAMES) compiles nothing here: main.c includes the lanes' simulated device,
 * tests/switch-host/xlat_sdlaudio/audio.h. Headless RPCS3 has no audio port.
 *
 * TTY lines: "sdlrender: error audio <call> <code>" (8 hex digits) for a call that fails, and at each close
 * "sdlrender: audio closed after <n> gaps". */
#ifndef SDLRENDER_TEST_FRAMES

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* PSL1GHT's headers use the GNU keyword asm, which -std=c11 does not have. */
#define asm __asm__
#include <ppu-types.h>
#include <audio/audio.h>
#undef asm

#include "audioblocks.h"
#include "guest.h" /* translator/runtime/guest.h: the host hooks */

static int is_open;
static u32 port;
static audioPortConfig config;
static audioblocks blocks;

static void report(const char *call, s32 rc) {
  printf("sdlrender: error audio %s %08x\n", call, (unsigned)rc);
  fflush(stdout);
}

/* Stops and closes the port, at once: the runtime has let it play to its end, except at an exit. */
static void close_port(void) {
  if (!is_open) return;
  is_open = 0;
  s32 rc = audioPortStop(port);
  if (rc != 0) report("audioPortStop", rc);
  rc = audioPortClose(port);
  if (rc != 0) report("audioPortClose", rc);
  rc = audioQuit();
  if (rc != 0) report("audioQuit", rc);
  printf("sdlrender: audio closed after %u gaps\n", blocks.restarts);
  fflush(stdout);
}

int rt_sdl_host_audio_open(void) {
  static int registered;
  s32 rc = audioInit();
  if (rc != 0) {
    report("audioInit", rc);
    return 0;
  }
  audioPortParam param;
  memset(&param, 0, sizeof param);
  param.numChannels = AUDIO_PORT_2CH;
  param.numBlocks = AUDIO_BLOCK_16;
  param.attrib = AUDIO_PORT_INITLEVEL;
  param.level = 1.0f;
  rc = audioPortOpen(&param, &port);
  if (rc != 0) {
    report("audioPortOpen", rc);
    audioQuit();
    return 0;
  }
  memset(&config, 0, sizeof config);
  rc = audioGetPortConfig(port, &config);
  if (rc != 0 || config.audioDataStart == 0 || config.readIndex == 0 || config.numBlocks != AUDIOBLOCKS_BLOCKS ||
      config.channelCount != AUDIO_PORT_2CH) {
    report("audioGetPortConfig", rc);
    audioPortClose(port);
    audioQuit();
    return 0;
  }
  memset((void *)(uintptr_t)config.audioDataStart, 0, config.portSize);
  audioblocks_init(&blocks);
  rc = audioPortStart(port);
  if (rc != 0) {
    report("audioPortStart", rc);
    audioPortClose(port);
    audioQuit();
    return 0;
  }
  is_open = 1;
  /* A program may end without closing its device; the port would go on playing what it holds. */
  if (!registered) {
    registered = 1;
    if (atexit(close_port) != 0) {
      printf("sdlrender: error audio atexit failed\n");
      fflush(stdout);
    }
  }
  return 1;
}

uint32_t rt_sdl_host_audio_wanted(void) {
  return audioblocks_wanted(&blocks, *(volatile u64 *)(uintptr_t)config.readIndex, rt_sdl_host_ns());
}

void rt_sdl_host_audio_write(const int16_t *lr, uint32_t frames) {
  audioblocks_write(&blocks, (float *)(uintptr_t)config.audioDataStart, lr, frames);
}

void rt_sdl_host_audio_close(void) {
  close_port();
}

#endif
