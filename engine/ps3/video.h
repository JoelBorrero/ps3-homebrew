/* The PS3 video module shared by Hello PS3, First Triangle and Sprites and Text (PS3 only; portable engine code is in
 * engine/src). Video setup, double buffering, per-frame draw state and clears; follows PSL1GHT's rsxtest sample.
 * Byte order: nothing here crosses machines; the PPU and the RSX are both big-endian. */
#ifndef ENGINE_PS3_VIDEO_H
#define ENGINE_PS3_VIDEO_H

#include <stdint.h>

#include <rsx/rsx.h>

/* Picks the first available resolution of 1280x720, 960x1080, 720x480 and 720x576, sets up the RSX and two buffers.
 * Returns 0, or -1 after printing "<name>: error <what>" on failure. */
int video_init(const char *name);

int32_t video_width(void);
int32_t video_height(void);

/* The RSX command context, for loading programs and drawing. Valid after video_init. */
gcmContextData *video_context(void);

/* Starts a frame: draws into the buffer that is not on screen, with the whole screen as scissor, viewport and
 * viewport clip (clip space y up, screen y down), colour writes on, smooth shading, and culling, depth test, depth
 * write, blending, alpha test and stencil test all off. */
void video_begin_frame(void);

/* Clears the colour of the whole screen (not depth or stencil) to a 0xAARRGGBB colour. */
void video_clear_screen(uint32_t color);

/* Clears the depth (to the far value, 0xffffff) and stencil (to 0) of the whole screen. Turns depth write on to
 * clear, as rsxtest clears with it on, and leaves it on. */
void video_clear_depth(void);

/* Clears the colour of one rectangle, clipped to the screen, to a 0xAARRGGBB colour; the scissor is the whole
 * screen again afterwards. */
void video_clear_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color);

/* Shows the frame and waits for the previous flip. */
void video_flip(void);

/* Waits until the RSX has finished everything queued. */
void video_finish(void);

#endif
