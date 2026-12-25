/* Showing a translated program's frames with the RSX (tickets 026, 042 and 048; PS3 only): Switch Breakout's, and those of the
 * SDL programs (apps/sdlrender). A frame is either a whole 1280x720 picture (frame_upload, then frame_draw) or a small one
 * that the RSX scales (frame_picture), or that of a window of another size, up to 1920x1080 (frame_window). Pass the
 * textures in turn, with one count for all kinds: a frame's texture and
 * vertices are the ones the RSX finished reading FRAME_TEXTURES shown frames ago. */
#ifndef BREAKOUT_FRAME_H
#define BREAKOUT_FRAME_H

#include <stdint.h>

#include "guest.h" /* translator/runtime/guest.h: rt_sdl_picture */

#define FRAME_W 1280 /* the game's framebuffer: libnx's 1280x720 RGBA8888, as translator/runtime/nx.c makes it */
#define FRAME_H 720
#define FRAME_TEXTURES 2 /* textures, each with its vertex buffer, used in turn, one per colour buffer */

/* Loads the sprite programs, makes FRAME_TEXTURES linear A8R8G8B8 textures with room for 1920x1080 in RSX memory
 * and as many vertex buffers for one quad each. Call after video_init. Returns 0, or -1 after printing "breakout: error
 * <what>". */
int frame_init(void);

/* Copies the guest's frame (FRAME_H rows of stride bytes, pixels R, G, B, A) as it is into texture `texture` (0 to
 * FRAME_TEXTURES - 1), in RSX memory. */
void frame_upload(const uint8_t *rgba, uint32_t stride, int texture);

/* Queues one frame that draws texture `texture` over the whole screen (after frame_upload). The caller then calls
 * video_flip. (Two calls since ticket 027, so the profiling build can time the upload on its own.) */
void frame_draw(int texture);

/* Copies p's pixels into texture `texture` and queues one frame: p's background, and the texture scaled to p's box. The
 * caller then calls video_flip. */
void frame_picture(const rt_sdl_picture *p, int texture);

/* The same for a window's frame, height rows of stride bytes, pixels R, G, B, A: on black, where picture_window
 * (apps/sdlrender/source/picture.h) puts it. */
void frame_window(const uint8_t *rgba, uint32_t stride, uint32_t width, uint32_t height, int texture);

#endif
