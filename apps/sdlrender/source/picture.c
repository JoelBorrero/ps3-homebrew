/* What the RSX is told about a translated program's pixels; see picture.h. */
#include "picture.h"

#include <string.h>

#define SCREEN_W 1280
#define SCREEN_H 720

uint32_t picture_background(const uint8_t rgba[4]) {
  return (uint32_t)rgba[3] << 24 | (uint32_t)rgba[0] << 16 | (uint32_t)rgba[1] << 8 | (uint32_t)rgba[2];
}

uint32_t picture_pitch(uint32_t width) {
  return (width * 4 + 63) & ~63u;
}

void picture_quad(sprite_vertex out[SPRITE_QUAD_VERTICES], int32_t x, int32_t y, int32_t w, int32_t h) {
  sprite_quad(out, SPRITE_QUAD_VERTICES, (float)x, (float)y, (float)w, (float)h, 0.0f, 0.0f, 1.0f, 1.0f, NULL);
}

void picture_copy(uint8_t *out, uint32_t pitch, const uint8_t *rgba, uint32_t stride, uint32_t row, uint32_t height) {
  if (height == 0) return;
  if (pitch == stride) {
    memcpy(out, rgba, (size_t)stride * (height - 1) + row);
    return;
  }
  for (uint32_t y = 0; y < height; y++) memcpy(out + (size_t)y * pitch, rgba + (size_t)y * stride, row);
}

picture_view picture_window(uint32_t width, uint32_t height, uint32_t screen_w, uint32_t screen_h, int keep_shape) {
  picture_view v = {width, height, picture_pitch(width), 0, 0, 0, SCREEN_W, SCREEN_H};
  if (keep_shape && width * SCREEN_H > height * SCREEN_W) {
    v.h = (int32_t)(height * SCREEN_W / width);
    if (v.h < 1) v.h = 1;
  } else if (keep_shape) {
    v.w = (int32_t)(width * SCREEN_H / height);
    if (v.w < 1) v.w = 1;
  }
  v.x = (SCREEN_W - v.w) / 2;
  v.y = (SCREEN_H - v.h) / 2;
  v.linear = (uint32_t)v.w * screen_w % (SCREEN_W * width) != 0 || (uint32_t)v.h * screen_h % (SCREEN_H * height) != 0;
  return v;
}

/* Written pixel by pixel from the definition, unlike the renderer's own (sdl_settle in sdl.c). */
void picture_compose(uint8_t *out, const rt_sdl_picture *p) {
  for (int32_t y = 0; y < SCREEN_H; y++) {
    for (int32_t x = 0; x < SCREEN_W; x++, out += 4) {
      const int inside = x >= p->x && x < p->x + p->w && y >= p->y && y < p->y + p->h;
      const uint8_t *s = p->background;
      if (inside)
        s = p->pixels + (uint32_t)((y - p->y) * (int32_t)p->height / p->h) * p->stride +
            (uint32_t)((x - p->x) * (int32_t)p->width / p->w) * 4;
      memcpy(out, s, 4);
    }
  }
}
