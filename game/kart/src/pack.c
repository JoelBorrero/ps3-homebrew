/* Kart Racer's pack reader; see ../include/kart/pack.h and docs/packs.md. Portable C11, no float operations (float
 * bounds are compared as ordered integers made from their bit patterns), no file I/O, no allocation.
 * Byte order: header and table numbers are big-endian and assembled from single bytes; the meshes and textures are
 * opened with engine/src/asset.c's checked readers (linked, never included here, since asset.c uses floats). */
#include "../include/kart/pack.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define MANIFEST_NAME "pack.txt"
#define DRIVER_FIELDS 5 /* name, mesh, texture, portrait, color */
#define KEY_NAME 0
#define KEY_DRIVERS 1
#define KEY_DRIVER0 2 /* driver N field f is KEY_DRIVER0 + (N - 1) * DRIVER_FIELDS + f */
#define KEYS (KEY_DRIVER0 + PACK_MAX_DRIVERS * DRIVER_FIELDS)

enum { FIELD_NAME, FIELD_MESH, FIELD_TEXTURE, FIELD_PORTRAIT, FIELD_COLOR };
static const char *const field_names[DRIVER_FIELDS] = {"name", "mesh", "texture", "portrait", "color"};

/* The bits of 1.5f and 1.0f: the kart space is x -1.5..1.5, y 0..1.5, z -1..1. */
#define F_1_5 0x3FC00000
#define F_1_0 0x3F800000
static const int32_t space_lo[3] = {-F_1_5, 0, -F_1_0};
static const int32_t space_hi[3] = {F_1_5, F_1_5, F_1_0};

struct entry {
  const uint8_t *name; /* 16 bytes in the table */
  uint32_t name_len, offset, size;
};

struct value {
  const uint8_t *p;
  uint32_t len;
};

static uint32_t rd16(const uint8_t *p) { return ((uint32_t)p[0] << 8) | p[1]; }

static uint32_t rd32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static int name_byte(uint8_t c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.'; }

static int printable(uint8_t c) { return c >= 0x20 && c <= 0x7E; }

/* An entry name's length (1 to 16), or -1 when it is empty, has a byte outside [a-z0-9_.] or is not zero-padded. */
static int entry_name_len(const uint8_t *n) {
  int len = 0;
  while (len < PACK_ENTRY_NAME && n[len] != 0) {
    if (!name_byte(n[len])) return -1;
    len++;
  }
  if (len == 0) return -1;
  for (int i = len; i < PACK_ENTRY_NAME; i++)
    if (n[i] != 0) return -1;
  return len;
}

/* Byte order of two zero-padded 16-byte names: <0, 0 or >0. */
static int name_cmp(const uint8_t *a, const uint8_t *b) { return memcmp(a, b, PACK_ENTRY_NAME); }

static int find_entry(const struct entry *e, uint32_t count, const uint8_t *s, uint32_t len) {
  for (uint32_t i = 0; i < count; i++)
    if (e[i].name_len == len && memcmp(e[i].name, s, len) == 0) return (int)i;
  return -1;
}

/* An ordered integer for a float's bits (sign-magnitude to two's complement; -0 and +0 both 0); -1 when the float is
 * a NaN or infinite. */
static int ordered(uint32_t bits, int32_t *out) {
  if (((bits >> 23) & 0xFFu) == 0xFFu) return -1;
  *out = (bits & 0x80000000u) ? -(int32_t)(bits & 0x7FFFFFFFu) : (int32_t)bits;
  return 0;
}

static int key_is(const uint8_t *k, uint32_t len, const char *s) {
  const size_t n = strlen(s);
  return len == n && memcmp(k, s, n) == 0;
}

/* The key's index (KEY_ ...), or -1 for an unknown key. */
static int key_index(const uint8_t *k, uint32_t len) {
  if (key_is(k, len, "name")) return KEY_NAME;
  if (key_is(k, len, "drivers")) return KEY_DRIVERS;
  if (len > 8 && memcmp(k, "driver", 6) == 0 && k[6] >= '1' && k[6] <= '0' + PACK_MAX_DRIVERS && k[7] == '.') {
    for (int f = 0; f < DRIVER_FIELDS; f++)
      if (key_is(k + 8, len - 8, field_names[f])) return KEY_DRIVER0 + (k[6] - '1') * DRIVER_FIELDS + f;
  }
  return -1;
}

/* Splits the manifest into values[KEYS] (len 0 = absent). */
static int parse_manifest(const uint8_t *m, uint32_t size, struct value values[KEYS]) {
  uint32_t pos = 0;
  if (size > PACK_MANIFEST_MAX) return PACK_E_MANIFEST;
  for (uint32_t i = 0; i < size; i++)
    if (m[i] == '\r' || m[i] == 0) return PACK_E_MANIFEST;
  for (int k = 0; k < KEYS; k++) values[k].p = NULL, values[k].len = 0;
  while (pos < size) {
    uint32_t end = pos, eq = size;
    while (end < size && m[end] != '\n') end++;
    for (uint32_t i = pos; i < end; i++)
      if (m[i] == '=') {
        eq = i;
        break;
      }
    if (eq == size || eq == pos || eq + 1 == end) return PACK_E_MANIFEST; /* no '=', empty key or empty value */
    const int k = key_index(m + pos, eq - pos);
    if (k < 0 || values[k].p != NULL) return PACK_E_KEY;
    values[k].p = m + eq + 1;
    values[k].len = end - eq - 1;
    pos = end + 1; /* past the LF; the last line may have none */
  }
  return PACK_OK;
}

static int text_value(const struct value *v, uint32_t max, char *out) {
  if (v->len < 1 || v->len > max) return PACK_E_VALUE;
  for (uint32_t i = 0; i < v->len; i++) {
    if (!printable(v->p[i])) return PACK_E_VALUE;
    out[i] = (char)v->p[i];
  }
  out[v->len] = 0;
  return PACK_OK;
}

static int hex_digit(uint8_t c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

static int power_of_two_side(uint32_t v) { return v >= PACK_TEX_MIN && v <= PACK_TEX_MAX && (v & (v - 1)) == 0; }

/* Opens and checks a kart mesh: limits, finite bounds inside the kart space, every vertex inside the bounds. */
static int open_mesh(const uint8_t *p, uint32_t size, asset_mesh *out) {
  int32_t lo[3], hi[3];
  if (asset_mesh_open(p, size, out) != ASSET_OK) return PACK_E_MESH;
  if (out->vertex_count > PACK_MESH_MAX_VERTICES || out->index_count > PACK_MESH_MAX_INDICES) return PACK_E_MESH;
  for (int i = 0; i < 3; i++) {
    if (ordered(rd32(p + 24 + 4 * i), &lo[i]) != 0 || ordered(rd32(p + 36 + 4 * i), &hi[i]) != 0) return PACK_E_MODEL;
    if (lo[i] > hi[i] || lo[i] < space_lo[i] || hi[i] > space_hi[i]) return PACK_E_MODEL;
  }
  for (uint32_t v = 0; v < out->vertex_count; v++) {
    const uint8_t *q = out->vertices + 32 * (size_t)v;
    for (int i = 0; i < 3; i++) {
      int32_t c;
      if (ordered(rd32(q + 4 * i), &c) != 0 || c < lo[i] || c > hi[i]) return PACK_E_MODEL;
    }
  }
  return PACK_OK;
}

static int open_texture(const uint8_t *p, uint32_t size, int portrait, asset_tex *out) {
  if (asset_tex_open(p, size, out) != ASSET_OK) return PACK_E_TEXTURE;
  if (portrait) return out->width == PACK_PORTRAIT && out->height == PACK_PORTRAIT ? PACK_OK : PACK_E_TEXTURE;
  return power_of_two_side(out->width) && power_of_two_side(out->height) ? PACK_OK : PACK_E_TEXTURE;
}

int pack_open(const void *data, size_t size, struct pack *out) {
  const uint8_t *p = (const uint8_t *)data;
  struct entry e[PACK_MAX_ENTRIES];
  struct value values[KEYS];
  struct pack pk;
  uint32_t count, table_end, data_start, i, j;
  int rc;

  if (p == NULL || out == NULL || size < PACK_HEADER_SIZE || size > PACK_MAX_SIZE) return PACK_E_SIZE;
  if (memcmp(p, "KPAK", 4) != 0) return PACK_E_MAGIC;
  if (rd16(p + 4) != 1) return PACK_E_VERSION;
  count = rd16(p + 6);
  if (count < 1 || count > PACK_MAX_ENTRIES) return PACK_E_COUNT;
  if (rd32(p + 8) != size) return PACK_E_SIZE;
  for (i = 12; i < PACK_HEADER_SIZE; i++)
    if (p[i] != 0) return PACK_E_RESERVED;
  table_end = PACK_HEADER_SIZE + PACK_ENTRY_SIZE * count;
  data_start = (table_end + 15u) & ~15u;
  if (data_start > size) return PACK_E_COUNT;

  for (i = 0; i < count; i++) {
    const uint8_t *t = p + PACK_HEADER_SIZE + PACK_ENTRY_SIZE * i;
    const int len = entry_name_len(t);
    if (len < 0) return PACK_E_NAME;
    if (i > 0 && name_cmp(e[i - 1].name, t) >= 0) return PACK_E_ORDER;
    e[i].name = t;
    e[i].name_len = (uint32_t)len;
    e[i].offset = rd32(t + 16);
    e[i].size = rd32(t + 20);
    /* size is at most 2 MiB here, so offset <= size makes size - offset safe from wrapping. */
    if (e[i].offset % 16 != 0 || e[i].offset < data_start || e[i].size == 0 || e[i].offset > size ||
        e[i].size > size - e[i].offset)
      return PACK_E_ENTRY;
  }
  for (i = 0; i < count; i++)
    for (j = i + 1; j < count; j++)
      if (e[i].offset < e[j].offset + e[j].size && e[j].offset < e[i].offset + e[i].size) return PACK_E_OVERLAP;

  const int mi = find_entry(e, count, (const uint8_t *)MANIFEST_NAME, (uint32_t)strlen(MANIFEST_NAME));
  if (mi < 0) return PACK_E_NO_MANIFEST;
  rc = parse_manifest(p + e[mi].offset, e[mi].size, values);
  if (rc != PACK_OK) return rc;
  if (values[KEY_NAME].p == NULL || values[KEY_DRIVERS].p == NULL) return PACK_E_KEY;
  if (values[KEY_DRIVERS].len != 1 || values[KEY_DRIVERS].p[0] < '1' || values[KEY_DRIVERS].p[0] > '0' + PACK_MAX_DRIVERS)
    return PACK_E_VALUE;
  memset(&pk, 0, sizeof pk);
  pk.drivers = values[KEY_DRIVERS].p[0] - '0';
  for (int n = 0; n < PACK_MAX_DRIVERS; n++)
    for (int f = 0; f < DRIVER_FIELDS; f++)
      if ((values[KEY_DRIVER0 + n * DRIVER_FIELDS + f].p != NULL) != (n < pk.drivers)) return PACK_E_KEY;
  rc = text_value(&values[KEY_NAME], PACK_NAME_MAX, pk.name);
  if (rc != PACK_OK) return rc;

  for (int n = 0; n < pk.drivers; n++) {
    const struct value *v = &values[KEY_DRIVER0 + n * DRIVER_FIELDS];
    struct pack_driver *d = &pk.driver[n];
    int idx[3];
    rc = text_value(&v[FIELD_NAME], PACK_DRIVER_NAME_MAX, d->name);
    if (rc != PACK_OK) return rc;
    if (v[FIELD_COLOR].len != 6) return PACK_E_VALUE;
    d->color = 0;
    for (int k = 0; k < 6; k++) {
      const int h = hex_digit(v[FIELD_COLOR].p[k]);
      if (h < 0) return PACK_E_VALUE;
      d->color = (d->color << 4) | (uint32_t)h;
    }
    for (int k = 0; k < 3; k++) {
      const struct value *r = &v[FIELD_MESH + k];
      idx[k] = r->len <= PACK_ENTRY_NAME ? find_entry(e, count, r->p, r->len) : -1;
      if (idx[k] < 0) return PACK_E_MISSING;
    }
    rc = open_mesh(p + e[idx[0]].offset, e[idx[0]].size, &d->mesh);
    if (rc != PACK_OK) return rc;
    rc = open_texture(p + e[idx[1]].offset, e[idx[1]].size, 0, &d->texture);
    if (rc != PACK_OK) return rc;
    rc = open_texture(p + e[idx[2]].offset, e[idx[2]].size, 1, &d->portrait);
    if (rc != PACK_OK) return rc;
  }
  *out = pk;
  return PACK_OK;
}

const char *pack_error_text(int code) {
  static const char *const texts[] = {
      "ok",
      "bad size",
      "bad magic",
      "bad version",
      "bad entry count",
      "reserved bytes not zero",
      "bad entry name",
      "entry names out of order",
      "bad entry offset or size",
      "entries overlap",
      "no pack.txt",
      "bad pack.txt",
      "bad key in pack.txt",
      "bad value in pack.txt",
      "missing entry",
      "bad mesh",
      "mesh outside the kart space",
      "bad texture",
  };
  if (code > 0 || code < -(int)(sizeof texts / sizeof texts[0] - 1)) return "unknown error";
  return texts[-code];
}
