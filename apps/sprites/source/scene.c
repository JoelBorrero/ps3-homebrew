/* The fixed scene of Sprites and Text; see scene.h. Plain C (no PS3 headers). */
#include "scene.h"

#include <stddef.h>

static uint32_t opaque(uint32_t r, uint32_t g, uint32_t b) { return 0xff000000u | (r << 16) | (g << 8) | b; }

void scene_tile_fill(uint32_t *texels) {
  for (int ty = 0; ty < SCENE_TILE_SIZE; ty++) {
    for (int tx = 0; tx < SCENE_TILE_SIZE; tx++) {
      uint32_t c;
      const int left = tx < 8, top = ty < 8;
      if (tx == 0 || ty == 0 || tx == 15 || ty == 15)
        c = opaque(255, 255, 255); /* border ring */
      else if (tx >= 6 && tx <= 9 && ty >= 6 && ty <= 9)
        c = opaque(16, 16, 16); /* middle square */
      else if (top && left)
        c = opaque(255, 64, 64);
      else if (top)
        c = opaque(64, 200, 64);
      else if (left)
        c = opaque(64, 96, 255);
      else
        c = opaque(255, 210, 40);
      texels[ty * SCENE_TILE_SIZE + tx] = c;
    }
  }
}

typedef struct {
  float x, y, size;
  float rgba[4];
} tile_item;

static const tile_item TILES[] = {
    {0, 48, 64, {1.0f, 1.0f, 1.0f, 1.0f}},
    {80, 48, 128, {1.0f, 1.0f, 1.0f, 1.0f}},
    {224, 48, 64, {0.5f, 0.5f, 0.5f, 1.0f}}, /* dimmed */
    {304, 48, 64, {1.0f, 1.0f, 1.0f, 0.5f}}, /* half transparent */
};

static const float WHITE[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float YELLOW[4] = {1.0f, 0.86f, 0.31f, 1.0f};
static const float BLUE[4] = {0.47f, 0.86f, 1.0f, 1.0f};

/* Writes characters first to last (inclusive) into buf as a string. */
static void char_range(char *buf, int first, int last) {
  int n = 0;
  for (int c = first; c <= last; c++) buf[n++] = (char)c;
  buf[n] = 0;
}

int scene_build(sprite_vertex *out, int max, int ox, int oy, scene_ranges *ranges) {
  char line1[41], line2[41], line3[16];
  char_range(line1, 32, 71);
  char_range(line2, 72, 111);
  char_range(line3, 112, 126);
  const struct {
    const char *s;
    float x, y;
    int scale;
    const float *rgba;
  } texts[] = {
      {"SPRITES & TEXT", 0, 0, 4, WHITE},
      {line1, 0, 192, 2, YELLOW},
      {line2, 0, 212, 2, YELLOW},
      {line3, 0, 232, 2, YELLOW},
      {"0123456789", 0, 264, 3, BLUE},
  };
  int n = 0, k;
  if (out == NULL || ranges == NULL) return -1;
  for (size_t i = 0; i < sizeof TILES / sizeof TILES[0]; i++) {
    const tile_item *t = &TILES[i];
    k = sprite_quad(out + n, max - n, (float)ox + t->x, (float)oy + t->y, t->size, t->size, 0.0f, 0.0f, 1.0f, 1.0f,
                    t->rgba);
    if (k < 0) return -1;
    n += k;
  }
  ranges->tile_first = 0;
  ranges->tile_count = n;
  ranges->text_first = n;
  for (size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) {
    k = text_layout(out + n, max - n, texts[i].s, (float)ox + texts[i].x, (float)oy + texts[i].y, texts[i].scale,
                    texts[i].rgba);
    if (k < 0) return -1;
    n += k;
  }
  ranges->text_count = n - ranges->text_first;
  return n;
}
