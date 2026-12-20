/* xlat_breakout (ticket 026): switch-breakout, patched (ports/breakout/breakout.patch), built with devkitA64 and
 * translated by generate.sh into breakout.c, runs on the host for BREAKOUT_SCRIPT_FRAMES frames with input.h's
 * scripted pad. At each of input.h's checkpoints it prints "frame <n> hash <FNV-1a 64 of the frame's bytes>", the
 * bytes as the guest wrote them (R, G, B, A per pixel), so the PS3's test build (tests/switch-ps3-emulator/
 * breakout_frames) can print the same lines. When BREAKOUT_DUMP names a file, frame BREAKOUT_DUMP_FRAME's bytes are
 * also written there (1280 * 720 * 4 bytes, rows top to bottom), for tools/breakout-reference.py; without it no file
 * is written. It defines all five host hooks: the scripted pad, running until the last frame is shown, no console
 * output, and the framebuffer hook that hashes. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#include "../../../translator/runtime/runtime.c"

#include "input.h"

#define FRAME_HEIGHT 720u

static uint64_t pad_calls;
static uint32_t frames;

uint64_t rt_nx_host_buttons(void)
{
  return breakout_script_buttons(pad_calls++);
}

int rt_nx_host_running(void)
{
  return frames < BREAKOUT_SCRIPT_FRAMES;
}

void rt_nx_host_present(void)
{
}

void rt_nx_host_exit(void)
{
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  const size_t size = (size_t)stride * FRAME_HEIGHT;
  const char *dump = getenv("BREAKOUT_DUMP");
  frames++;
  if (breakout_checkpoint(frames))
    printf("frame %u hash %016llx\n", (unsigned)frames, (unsigned long long)breakout_fnv1a64(rgba, size));
  if (frames == BREAKOUT_DUMP_FRAME && dump && *dump) {
    FILE *f = fopen(dump, "wb");
    if (!f || fwrite(rgba, 1, size, f) != size || fclose(f) != 0) {
      fprintf(stderr, "xlat_breakout: cannot write %s\n", dump);
      exit(1);
    }
  }
}

#include "breakout.c"
