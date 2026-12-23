/* The lanes' simulated sound device (ticket 038), written for this project: the timing of the runtime's default one
 * (guest.h, rt_sdl_sim_audio), and it hashes the samples it is given. Shared by tests/switch-host/xlat_sdlaudio/main.c
 * and apps/sdlrender's test build (tests/switch-ps3-emulator/sdlaudio_frames), so x86-64 and the PS3 print the same
 * lines: at each close "audio <n> frames <f> loud <k> hash <16 digits>": the close's number, from 1; the frames written;
 * those with a side over 1,000 or under -1,000; and the FNV-1a 64 of all of them, each sample as 2 little-endian bytes,
 * left then right.
 * Included after guest.h, once in a program: it defines the four rt_sdl_host_audio_* hooks. It reads the clock once in
 * open and once in each wanted, as the default does. */
#ifndef XLAT_SDLAUDIO_AUDIO_H
#define XLAT_SDLAUDIO_AUDIO_H

#include <stdint.h>
#include <stdio.h>

static rt_sdl_sim_audio sdlaudio_device;
static unsigned sdlaudio_closes, sdlaudio_frames, sdlaudio_loud;
static uint64_t sdlaudio_hash;

int rt_sdl_host_audio_open(void) {
  rt_sdl_sim_audio_open(&sdlaudio_device, rt_sdl_host_ns());
  sdlaudio_frames = sdlaudio_loud = 0;
  sdlaudio_hash = UINT64_C(14695981039346656037);
  return 1;
}

uint32_t rt_sdl_host_audio_wanted(void) {
  return rt_sdl_sim_audio_wanted(&sdlaudio_device, rt_sdl_host_ns());
}

void rt_sdl_host_audio_write(const int16_t *lr, uint32_t frames) {
  sdlaudio_device.held += frames;
  sdlaudio_frames += frames;
  for (uint32_t i = 0; i < frames; i++) {
    const int l = lr[2 * i], r = lr[2 * i + 1];
    sdlaudio_loud += l > 1000 || l < -1000 || r > 1000 || r < -1000;
    for (int side = 0; side < 2; side++) {
      const uint16_t v = (uint16_t)lr[2 * i + (uint32_t)side];
      sdlaudio_hash = (sdlaudio_hash ^ (v & 0xff)) * UINT64_C(1099511628211);
      sdlaudio_hash = (sdlaudio_hash ^ (v >> 8)) * UINT64_C(1099511628211);
    }
  }
}

void rt_sdl_host_audio_close(void) {
  sdlaudio_closes++;
  printf("audio %u frames %u loud %u hash %016llx\n", sdlaudio_closes, sdlaudio_frames, sdlaudio_loud,
         (unsigned long long)sdlaudio_hash);
  fflush(stdout);
}

#endif
