#include "engine/segments.h"

#include <stddef.h>

/* Bit i is segment a + i. */
static const uint8_t DIGIT_SEGS[10] = {
    0x3f, /* 0 abcdef */
    0x06, /* 1 bc */
    0x5b, /* 2 abdeg */
    0x4f, /* 3 abcdg */
    0x66, /* 4 bcfg */
    0x6d, /* 5 acdfg */
    0x7d, /* 6 acdefg */
    0x07, /* 7 abc */
    0x7f, /* 8 abcdefg */
    0x6f, /* 9 abcdfg */
};

int seg_layout(uint32_t value, int32_t cx, int32_t cy, int32_t digit_h, seg_rect *out, int max) {
  uint8_t digits[10];
  int n = 0, count = 0;

  if (out == NULL || digit_h < 10 || digit_h > 10000) return -1;

  /* Digits, least significant first; 0 is one digit. */
  uint32_t v = value;
  do {
    digits[n++] = (uint8_t)(v % 10u);
    v /= 10u;
  } while (v != 0);
  for (int i = 0; i < n; i++) {
    uint8_t bits = DIGIT_SEGS[digits[i]];
    for (int s = 0; s < 7; s++) count += (bits >> s) & 1;
  }
  if (max < count) return -1;

  const int32_t h = digit_h, w = h / 2, g = h / 4;
  const int32_t t = (h / 10) < 1 ? 1 : h / 10;
  const int32_t m = (h - t) / 2;
  const int32_t total_w = n * w + (n - 1) * g;
  const int32_t x0 = cx - total_w / 2, y0 = cy - h / 2;

  int k = 0;
  for (int i = 0; i < n; i++) {
    const int32_t x = x0 + i * (w + g);
    const uint8_t bits = DIGIT_SEGS[digits[n - 1 - i]]; /* most significant first */
    for (int s = 0; s < 7; s++) {
      if (!((bits >> s) & 1)) continue;
      seg_rect r;
      switch (s) {
        case 0: r = (seg_rect){x, y0, w, t}; break;
        case 1: r = (seg_rect){x + w - t, y0, t, m + t}; break;
        case 2: r = (seg_rect){x + w - t, y0 + m, t, h - m}; break;
        case 3: r = (seg_rect){x, y0 + h - t, w, t}; break;
        case 4: r = (seg_rect){x, y0 + m, t, h - m}; break;
        case 5: r = (seg_rect){x, y0, t, m + t}; break;
        default: r = (seg_rect){x, y0 + m, w, t}; break;
      }
      out[k++] = r;
    }
  }
  return k;
}
