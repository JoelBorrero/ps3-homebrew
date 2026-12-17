/* Video setup, double buffering and per-frame draw state for the First Triangle program. Starts as a copy of
 * apps/hello/source/video.c, extended for drawing (viewport, fixed render state); follows PSL1GHT's rsxtest sample.
 * Byte order: nothing here crosses machines; the PPU and the RSX are both big-endian. */
#ifndef TRIANGLE_VIDEO_H
#define TRIANGLE_VIDEO_H

#include <stdint.h>

#include <rsx/rsx.h>

/* Picks a resolution, sets up the RSX and two buffers. Returns 0, or -1 (after printing why) on failure. */
int video_init(void);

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

/* Shows the frame and waits for the previous flip. */
void video_flip(void);

/* Waits until the RSX has finished everything queued. */
void video_finish(void);

#endif
