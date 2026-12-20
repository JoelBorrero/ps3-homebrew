/* Showing Switch Breakout's frames with the RSX (apps/breakout, ticket 026; PS3 only). */
#ifndef BREAKOUT_FRAME_H
#define BREAKOUT_FRAME_H

#include <stdint.h>

#define FRAME_W 1280 /* the game's framebuffer: libnx's 1280x720 RGBA8888, as translator/runtime/nx.c makes it */
#define FRAME_H 720
#define FRAME_TEXTURES 2 /* textures used in turn, one per colour buffer */

/* Loads the sprite programs, makes FRAME_TEXTURES 1280x720 linear A8R8G8B8 textures (pitch 5120) in RSX memory
 * and one vertex buffer holding a quad over the whole 1280x720 virtual screen. Call after video_init. Returns 0,
 * or -1 after printing "breakout: error <what>". */
int frame_init(void);

/* Converts the guest's frame (FRAME_H rows of stride bytes, pixels R, G, B, A; rgba.h) into texture `texture`
 * (0 to FRAME_TEXTURES - 1, which the RSX finished reading FRAME_TEXTURES shown frames ago). The PPU writes the
 * texels straight into RSX memory, so this is also the frame's upload. */
void frame_convert(const uint8_t *rgba, uint32_t stride, int texture);

/* Queues one frame that draws texture `texture` over the whole screen (after frame_convert). The caller then calls
 * video_flip. (Two calls since ticket 027, so the profiling build can time the conversion on its own.) */
void frame_draw(int texture);

#endif
