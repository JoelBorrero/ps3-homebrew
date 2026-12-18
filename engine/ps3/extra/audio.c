/* The PS3 audio back end; see audio.h. Follows the calls described in PSL1GHT's audio/audio.h (audioInit,
 * audioPortOpen, audioGetPortConfig, audioPortStart, the read index, audioPortStop, audioPortClose, audioQuit);
 * written for this project. The port's read index is polled once per frame, so no event queue is used. */
#include "audio.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <ppu-types.h>
#include <audio/audio.h>

static int is_open;
static u32 port;
static audioPortConfig config;
static struct audio_ring ring;
static struct mixer *mixer;

static void report(const char *call, s32 rc) {
  printf("input: error audio %s %08x\n", call, (unsigned)rc);
  fflush(stdout);
}

int audio_open(struct mixer *m) {
  if (m == NULL || is_open) return -1;
  s32 rc = audioInit();
  if (rc != 0) {
    report("audioInit", rc);
    return -1;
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
    return -1;
  }
  memset(&config, 0, sizeof config);
  rc = audioGetPortConfig(port, &config);
  if (rc != 0 || config.audioDataStart == 0 || config.readIndex == 0 || config.numBlocks != AUDIO_PORT_BLOCKS ||
      config.channelCount != AUDIO_PORT_2CH) {
    report("audioGetPortConfig", rc);
    audioPortClose(port);
    audioQuit();
    return -1;
  }
  memset((void *)(uintptr_t)config.audioDataStart, 0, config.portSize);
  audio_ring_init(&ring, AUDIO_PORT_BLOCKS, AUDIO_LEAD);
  mixer = m;
  rc = audioPortStart(port);
  if (rc != 0) {
    report("audioPortStart", rc);
    audioPortClose(port);
    audioQuit();
    return -1;
  }
  is_open = 1;
  audio_pump(); /* the reader is at block 0: blocks 1 to 14 now */
  return 0;
}

void audio_pump(void) {
  if (!is_open) return;
  unsigned due[AUDIO_RING_MAX_BLOCKS];
  const u64 read = *(volatile u64 *)(uintptr_t)config.readIndex;
  const unsigned n = audio_ring_due(&ring, (unsigned)(read % AUDIO_PORT_BLOCKS), due);
  float *const start = (float *)(uintptr_t)config.audioDataStart;
  for (unsigned i = 0; i < n; i++)
    mixer_render(mixer, start + (size_t)due[i] * AUDIO_PORT_2CH * AUDIO_BLOCK_SAMPLES, AUDIO_BLOCK_SAMPLES);
}

unsigned audio_underruns(void) {
  return is_open ? ring.underruns : 0;
}

void audio_close(void) {
  if (!is_open) return;
  is_open = 0;
  s32 rc = audioPortStop(port);
  if (rc != 0) report("audioPortStop", rc);
  rc = audioPortClose(port);
  if (rc != 0) report("audioPortClose", rc);
  rc = audioQuit();
  if (rc != 0) report("audioQuit", rc);
}
