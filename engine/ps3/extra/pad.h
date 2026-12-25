/* The PS3 pad back end (PS3 only; engine/ps3/extra is compiled only by apps that list it, today apps/input and
 * apps/kart): reads pads 0 to 3 through PSL1GHT's io library (-lio) into engine/include/engine/input.h's players.
 * The folder is not named io/, so this file never shadows PSL1GHT's own <io/pad.h> in apps that have engine/ps3 in
 * their include path.
 * Byte order: the pad data is PPU memory written by the system, read through PSL1GHT's named fields. */
#ifndef ENGINE_PS3_EXTRA_PAD_H
#define ENGINE_PS3_EXTRA_PAD_H

struct input_player;

/* ioPadInit(7). Returns its result (0 on success). */
int pad_init(void);

/* One sample of pads 0 to 3 into p[0] to p[3] (INPUT_PLAYERS players; higher pads are ignored): ioPadGetInfo, then
 * ioPadGetData for each connected pad. A pad whose read fails, or whose data has length 0 (PSL1GHT's "nothing
 * changed"), keeps its last raw state; a pad not connected has its raw state cleared (no buttons, sticks at 128).
 * Each player then gets one input_update with the raw state, buttons through input_from_pad(button[2], button[3])
 * and sticks from ANA_L_H, ANA_L_V, ANA_R_H and ANA_R_V. When ioPadGetInfo fails, every pad keeps its last raw
 * state. Returns the number of connected pads. */
int pad_read(struct input_player *p);

/* ioPadEnd. */
void pad_end(void);

#endif
