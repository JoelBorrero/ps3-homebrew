/* The PS3 audio back end (PS3 only; engine/ps3/extra is compiled only by apps that list it, and this file needs
 * -laudio, which apps/input and apps/kart link): one 2-channel port of 16 blocks of 256 frames at 48,000 Hz, kept 14
 * blocks ahead of the hardware by engine/src/mixer.c's audio_ring and filled by its mixer. Errors print
 * "input: error audio <call> <code>" (the code in 8 hex digits), as Input and Sound's TTY.
 * Byte order: the port reads big-endian floats, the PPU's own order, so mixer_render writes them unchanged. */
#ifndef ENGINE_PS3_EXTRA_AUDIO_H
#define ENGINE_PS3_EXTRA_AUDIO_H

#include "engine/mixer.h"

#define AUDIO_RATE 48000
#define AUDIO_PORT_BLOCKS 16
#define AUDIO_LEAD 14

/* audioInit, then opens the port (AUDIO_PORT_2CH, AUDIO_BLOCK_16, AUDIO_PORT_INITLEVEL at level 1.0), reads its
 * config, zeroes the whole port buffer, sets up the ring, starts the port and fills the first blocks from m. Returns
 * 0, or -1 after printing the failing call (and undoing what was done); the app then runs without sound. m must stay
 * valid until audio_close. */
int audio_open(struct mixer *m);

/* To be called at least every 70 ms: apps/input does so once per frame, apps/kart from ticker.c's thread every 4 ms.
 * Reads the port's 64-bit read index and renders every block audio_ring_due gives into the port buffer. Does nothing
 * when the port is not open. */
void audio_pump(void);

/* The ring's underrun count (0 when the port is not open). */
unsigned audio_underruns(void);

/* Stops and closes the port and calls audioQuit (only when audio_open succeeded). */
void audio_close(void);

#endif
