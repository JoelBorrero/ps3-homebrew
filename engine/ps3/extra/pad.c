/* The PS3 pad back end; see pad.h. Follows the pad calls of PSL1GHT's samples (ioPadInit, ioPadGetInfo,
 * ioPadGetData); written for this project. */
#include "pad.h"

#include <io/pad.h>

#include <string.h>

#include <ppu-types.h>

#include "engine/input.h"

#define PAD_SLOTS 7 /* ioPadInit's maximum, as the other apps use */

/* The last raw state of each pad. */
struct raw_pad {
  int connected;
  uint16_t buttons;
  uint8_t lx, ly, rx, ry;
};

static struct raw_pad raw[INPUT_PLAYERS];

static void clear(struct raw_pad *r) {
  r->connected = 0;
  r->buttons = 0;
  r->lx = r->ly = r->rx = r->ry = 128;
}

int pad_init(void) {
  for (int i = 0; i < INPUT_PLAYERS; i++) clear(&raw[i]);
  return (int)ioPadInit(PAD_SLOTS);
}

int pad_read(struct input_player *p) {
  padInfo info;
  memset(&info, 0, sizeof info);
  const int have_info = ioPadGetInfo(&info) == 0;
  int connected = 0;
  for (int i = 0; i < INPUT_PLAYERS; i++) {
    struct raw_pad *r = &raw[i];
    if (have_info) {
      if (!(info.status[i] & 1)) { /* bit 0: connected */
        clear(r);
      } else {
        padData data;
        memset(&data, 0, sizeof data);
        r->connected = 1;
        if (ioPadGetData((u32)i, &data) == 0 && data.len > 0) {
          r->buttons = input_from_pad((uint8_t)(data.button[2] & 0xff), (uint8_t)(data.button[3] & 0xff));
          r->lx = (uint8_t)data.ANA_L_H;
          r->ly = (uint8_t)data.ANA_L_V;
          r->rx = (uint8_t)data.ANA_R_H;
          r->ry = (uint8_t)data.ANA_R_V;
        }
      }
    }
    input_update(&p[i], r->connected, r->buttons, r->lx, r->ly, r->rx, r->ry);
    connected += r->connected;
  }
  return connected;
}

void pad_end(void) {
  ioPadEnd();
}
