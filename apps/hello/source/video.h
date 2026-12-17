/* Video setup, double buffering and rectangle clears for the Hello PS3 program (follows PSL1GHT's rsxtest sample).
 * Byte order: no data crosses machines here; everything stays on the PS3. */
#ifndef HELLO_VIDEO_H
#define HELLO_VIDEO_H

#include <stdint.h>

/* Picks a resolution, sets up the RSX and two buffers. Returns 0, or -1 (after printing why) on failure. */
int video_init(void);

int32_t video_width(void);
int32_t video_height(void);

/* Starts a frame: draws into the buffer that is not on screen, whole screen as the clip area. */
void video_begin_frame(void);

/* Clears the whole screen, then one rectangle, to 0xAARRGGBB colours. The rectangle is clipped to the screen. */
void video_clear_screen(uint32_t color);
void video_clear_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color);

/* Shows the frame and waits for the previous flip. */
void video_flip(void);

/* Waits until the RSX has finished everything queued. */
void video_finish(void);

#endif
