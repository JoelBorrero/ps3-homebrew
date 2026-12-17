/* Host test for engine/src/font8x8.c and engine/src/sprite.c. The expected vertices are written out by hand from
 * the rules in engine/include/engine/sprite.h. Prints what it checks; exits 0 only when every check passes. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../engine/src/font8x8.c"
#include "../../engine/src/sprite.c"

static int failures;

static void expect(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

static int near(float a, float b) {
  float d = a - b;
  return d < 1e-6f && d > -1e-6f;
}

static int vertex_is(const sprite_vertex *v, float x, float y, float u, float t, const float c[4]) {
  return near(v->x, x) && near(v->y, y) && near(v->u, u) && near(v->v, t) && near(v->r, c[0]) && near(v->g, c[1]) &&
         near(v->b, c[2]) && near(v->a, c[3]);
}

/* Whether the 6 vertices at q are the quad (x, y, size) with the atlas cell of character ch. */
static int glyph_quad_is(const sprite_vertex *q, float x, float y, float size, int ch, const float c[4]) {
  int i = ch - 32, col = i % 16, row = i / 16;
  float u0 = (float)(col * 8) / 128.0f, v0 = (float)(row * 8) / 48.0f;
  float u1 = (float)(col * 8 + 8) / 128.0f, v1 = (float)(row * 8 + 8) / 48.0f;
  return vertex_is(&q[0], x, y, u0, v0, c) && vertex_is(&q[1], x, y + size, u0, v1, c) &&
         vertex_is(&q[2], x + size, y, u1, v0, c) && vertex_is(&q[3], x + size, y, u1, v0, c) &&
         vertex_is(&q[4], x, y + size, u0, v1, c) && vertex_is(&q[5], x + size, y + size, u1, v1, c);
}

static int untouched(const sprite_vertex *v, int n) {
  const unsigned char *b = (const unsigned char *)v;
  for (size_t i = 0; i < (size_t)n * sizeof *v; i++)
    if (b[i] != 0xAB) return 0;
  return 1;
}

static void check_font(void) {
  int space_empty = 1, others_set = 1, column7_clear = 1;
  for (int r = 0; r < 8; r++)
    if (font8x8[0][r] != 0) space_empty = 0;
  for (int i = 0; i < 95; i++) {
    int any = 0;
    for (int r = 0; r < 8; r++) {
      if (font8x8[i][r]) any = 1;
      if (font8x8[i][r] & 0x01) column7_clear = 0;
    }
    if (i > 0 && !any) others_set = 0;
  }
  expect(sizeof font8x8 == 95 * 8, "font8x8 holds 95 glyphs of 8 bytes");
  expect(space_empty, "font8x8: space is empty");
  expect(others_set, "font8x8: every glyph from '!' to '~' has a pixel");
  expect(column7_clear, "font8x8: no glyph uses column 7");
}

static void check_atlas(void) {
  static uint32_t atlas[128 * 48];
  font_atlas_fill(atlas);
  int i = 'A' - 32, col = i % 16, row = i / 16, ok = 1;
  for (int y = 0; y < 8; y++) {
    for (int x = 0; x < 8; x++) {
      uint32_t want = (font8x8[i][y] & (0x80 >> x)) ? 0xFFFFFFFFu : 0x00FFFFFFu;
      if (atlas[(row * 8 + y) * 128 + col * 8 + x] != want) ok = 0;
    }
  }
  expect(ok, "font_atlas_fill: the cell of 'A' (column 1, row 2) matches font8x8");
  int values_ok = 1;
  for (int k = 0; k < 128 * 48; k++)
    if (atlas[k] != 0xFFFFFFFFu && atlas[k] != 0x00FFFFFFu) values_ok = 0;
  expect(values_ok, "font_atlas_fill: every texel is 0xFFFFFFFF or 0x00FFFFFF");
  expect(atlas[0] == 0x00FFFFFFu && atlas[7] == 0x00FFFFFFu, "font_atlas_fill: the space cell is clear");
}

static void check_quad(void) {
  static const float c[4] = {0.25f, 0.5f, 0.75f, 1.0f};
  sprite_vertex q[6];
  int n = sprite_quad(q, 6, 10.0f, 20.0f, 30.0f, 40.0f, 0.0f, 0.25f, 0.5f, 1.0f, c);
  expect(n == 6, "sprite_quad returns 6");
  expect(vertex_is(&q[0], 10, 20, 0.0f, 0.25f, c) && vertex_is(&q[1], 10, 60, 0.0f, 1.0f, c) &&
             vertex_is(&q[2], 40, 20, 0.5f, 0.25f, c),
         "sprite_quad: first triangle top-left, bottom-left, top-right");
  expect(vertex_is(&q[3], 40, 20, 0.5f, 0.25f, c) && vertex_is(&q[4], 10, 60, 0.0f, 1.0f, c) &&
             vertex_is(&q[5], 40, 60, 0.5f, 1.0f, c),
         "sprite_quad: second triangle top-right, bottom-left, bottom-right");
  memset(q, 0xAB, sizeof q);
  expect(sprite_quad(q, 5, 0, 0, 1, 1, 0, 0, 1, 1, c) == -1 && untouched(q, 6), "sprite_quad: max 5 gives -1, nothing written");
  expect(sprite_quad(NULL, 6, 0, 0, 1, 1, 0, 0, 1, 1, c) == -1, "sprite_quad: NULL out gives -1");
  expect(sizeof(sprite_vertex) == 32, "sprite_vertex is 32 bytes");
}

static void check_text(void) {
  static const float c[4] = {1.0f, 0.86f, 0.31f, 1.0f};
  sprite_vertex v[32];

  memset(v, 0xAB, sizeof v);
  int n = text_layout(v, 32, "AB C", 100.0f, 50.0f, 2, c);
  expect(n == 18, "text_layout \"AB C\" scale 2 writes 18 vertices (the space writes none)");
  expect(glyph_quad_is(&v[0], 100, 50, 16, 'A', c), "text_layout: 'A' at (100, 50), 16 px, cell of 'A'");
  expect(glyph_quad_is(&v[6], 116, 50, 16, 'B', c), "text_layout: 'B' at (116, 50)");
  expect(glyph_quad_is(&v[12], 148, 50, 16, 'C', c), "text_layout: 'C' at (148, 50), after the space");
  expect(untouched(&v[18], 14), "text_layout: nothing written past the 18 vertices");

  n = text_layout(v, 32, "A\nB", 100.0f, 50.0f, 2, c);
  expect(n == 12 && glyph_quad_is(&v[0], 100, 50, 16, 'A', c) && glyph_quad_is(&v[6], 100, 70, 16, 'B', c),
         "text_layout \"A\\nB\": 'B' back at x 100 and 20 px (10 * scale) lower");

  const char odd[] = {(char)200, 0};
  n = text_layout(v, 32, odd, 0.0f, 0.0f, 1, c);
  expect(n == 6 && glyph_quad_is(&v[0], 0, 0, 8, '?', c), "text_layout: byte 200 is drawn as '?'");
  const char ctrl[] = {'\t', 0};
  n = text_layout(v, 32, ctrl, 0.0f, 0.0f, 1, c);
  expect(n == 6 && glyph_quad_is(&v[0], 0, 0, 8, '?', c), "text_layout: a tab is drawn as '?'");

  expect(text_layout(v, 32, "", 0.0f, 0.0f, 1, c) == 0, "text_layout: an empty string gives 0");

  memset(v, 0xAB, sizeof v);
  expect(text_layout(v, 17, "AB C", 0.0f, 0.0f, 1, c) == -1 && untouched(v, 32),
         "text_layout: max 17 for 18 vertices gives -1, nothing written");
  expect(text_layout(NULL, 32, "A", 0.0f, 0.0f, 1, c) == -1, "text_layout: NULL out gives -1");
  expect(text_layout(v, 32, NULL, 0.0f, 0.0f, 1, c) == -1, "text_layout: NULL text gives -1");
  expect(text_layout(v, 32, "A", 0.0f, 0.0f, 0, c) == -1 && untouched(v, 32), "text_layout: scale 0 gives -1");
}

int main(void) {
  check_font();
  check_atlas();
  check_quad();
  check_text();
  printf("sprite_test: %s\n", failures ? "FAILED" : "all checks passed");
  return failures ? 1 : 0;
}
