/* Host test for Kart Racer's pack reader (game/kart/src/pack.c, docs/packs.md). Opens the committed test pack
 * tests/kart/pack_test.kpk, compiled in as tests/kart/pack_test.h (both written by tools/make-pack.py from
 * tests/kart/pack_test/, whose sources tools/default-pack.py makes), and checks every field; then checks that each
 * damage in a list is refused with the right PACK_E_ code; then makes 10,000 single-byte corruptions from a fixed
 * seed, each of which must either open with every field in range or be refused. Every pack opened is first copied
 * into a malloc buffer of exactly its size, so AddressSanitizer (.pipeline/018-asset-packs/checks.sh) sees any read
 * past the end; everything allocated is freed. The big-endian lane builds this same file
 * (tests/big-endian/kart_pack.c). Prints what it checks; exits 0 only when all pass. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../engine/src/asset.c"
#include "../../game/kart/src/pack.c"

#include "../kart/pack_test.h"

#define FUZZ_RUNS 10000

static int failures;
static uint8_t *base;     /* a writable copy of the test pack */
static size_t base_size;

static void check(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

static void wr16(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 8);
  p[1] = (uint8_t)v;
}

static void wr32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)(v >> 24);
  p[1] = (uint8_t)(v >> 16);
  p[2] = (uint8_t)(v >> 8);
  p[3] = (uint8_t)v;
}

static uint32_t rd32be(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* Opens `size` bytes of `data` from an exact-size malloc copy; returns pack_open's code. */
static int open_copy(const uint8_t *data, size_t size, struct pack *out) {
  uint8_t *copy = (uint8_t *)malloc(size ? size : 1);
  if (copy == NULL) {
    printf("FAIL out of memory\n");
    exit(1);
  }
  memcpy(copy, data, size);
  struct pack tmp;
  const int rc = pack_open(copy, size, &tmp);
  free(copy); /* the pointers in tmp now dangle: only the scalar fields are copied out */
  if (out != NULL) *out = tmp;
  return rc;
}

static void expect(const uint8_t *data, size_t size, int code, const char *what) {
  const int rc = open_copy(data, size, NULL);
  char line[160];
  snprintf(line, sizeof line, "%s: %s (got %d, want %d)", what, pack_error_text(code), rc, code);
  check(rc == code, line);
}

/* A fresh writable copy of the test pack (the caller frees it). */
static uint8_t *fresh(void) {
  uint8_t *p = (uint8_t *)malloc(base_size);
  memcpy(p, base, base_size);
  return p;
}

static int entry_index(const uint8_t *p, const char *name) {
  const uint32_t count = ((uint32_t)p[6] << 8) | p[7];
  for (uint32_t i = 0; i < count; i++)
    if (strncmp((const char *)p + 32 + 24 * i, name, 16) == 0) return (int)i;
  printf("FAIL no entry %s in the test pack\n", name);
  exit(1);
}

static uint8_t *table_row(uint8_t *p, const char *name) { return p + 32 + 24 * entry_index(p, name); }

static uint8_t *entry_data(uint8_t *p, const char *name) { return p + rd32be(table_row(p, name) + 16); }

/* The test pack with entry `name`'s bytes replaced by blob (appended at a 16-byte boundary after the end, the old
 * bytes left as a gap, the header's total size updated). Returns a malloc buffer of *size bytes. */
static uint8_t *with_entry(const char *name, const void *blob, size_t len, size_t *size) {
  const size_t at = (base_size + 15) & ~(size_t)15;
  uint8_t *p = (uint8_t *)calloc(1, at + len);
  memcpy(p, base, base_size);
  memcpy(p + at, blob, len);
  wr32(table_row(p, name) + 16, (uint32_t)at);
  wr32(table_row(p, name) + 20, (uint32_t)len);
  wr32(p + 8, (uint32_t)(at + len));
  *size = at + len;
  return p;
}

static const char good_manifest[] =
    "name=Test Pack\ndrivers=2\n"
    "driver1.name=Alpha\ndriver1.mesh=mesh1.pmsh\ndriver1.texture=tex1.ptex\ndriver1.portrait=face1.ptex\n"
    "driver1.color=1fc8e0\n"
    "driver2.name=Beta\ndriver2.mesh=mesh1.pmsh\ndriver2.texture=tex2.ptex\ndriver2.portrait=face2.ptex\n"
    "driver2.color=e04fa0\n";

/* The good manifest with the first `from` replaced by `to` (from == NULL: `to` is the whole manifest). */
static void expect_manifest(const char *from, const char *to, int code, const char *what) {
  char m[8192];
  size_t size;
  if (from == NULL) {
    snprintf(m, sizeof m, "%s", to);
  } else {
    const char *at = strstr(good_manifest, from);
    if (at == NULL) {
      printf("FAIL test bug: %s not in the manifest\n", from);
      failures++;
      return;
    }
    snprintf(m, sizeof m, "%.*s%s%s", (int)(at - good_manifest), good_manifest, to, at + strlen(from));
  }
  uint8_t *p = with_entry("pack.txt", m, strlen(m), &size);
  expect(p, size, code, what);
  free(p);
}

/* A mesh blob with vc vertices (all at the origin) and ic indices (all 0), bounds 0, as assetc writes it. */
static uint8_t *zero_mesh(uint32_t vc, uint32_t ic, size_t *len) {
  const size_t ib = ((size_t)ic * 2 + 3) & ~(size_t)3;
  *len = 64 + (size_t)vc * 32 + ib;
  uint8_t *m = (uint8_t *)calloc(1, *len);
  memcpy(m, "PMSH", 4);
  wr16(m + 4, 1);
  wr16(m + 6, 1);
  wr32(m + 8, vc);
  wr32(m + 12, ic);
  wr32(m + 16, 64);
  wr32(m + 20, 64 + vc * 32);
  return m;
}

static void expect_mesh(uint32_t vc, uint32_t ic, int code, const char *what) {
  size_t len, size;
  uint8_t *m = zero_mesh(vc, ic, &len);
  uint8_t *p = with_entry("mesh1.pmsh", m, len, &size);
  expect(p, size, code, what);
  free(p);
  free(m);
}

/* The test pack with one big-endian word of mesh1.pmsh (at byte `at` of the entry) set to bits. */
static void expect_mesh_word(uint32_t at, uint32_t bits, int code, const char *what) {
  uint8_t *p = fresh();
  wr32(entry_data(p, "mesh1.pmsh") + at, bits);
  expect(p, base_size, code, what);
  free(p);
}

static void expect_tex_size(const char *name, uint32_t w, uint32_t h, int code, const char *what) {
  uint8_t *p = fresh();
  uint8_t *t = entry_data(p, name);
  wr16(t + 8, w);
  wr16(t + 10, h);
  wr32(t + 12, w * 4);
  wr32(t + 20, w * 4 * h);
  expect(p, base_size, code, what);
  free(p);
}

static void test_good(void) {
  struct pack pk;
  float v[8];
  char line[120];
  int rc = pack_open(base, base_size, &pk);
  check(rc == PACK_OK, "the test pack opens");
  if (rc != PACK_OK) return;
  check(strcmp(pk.name, "Test Pack") == 0, "pack name is Test Pack");
  check(pk.drivers == 2, "2 drivers");
  check(strcmp(pk.driver[0].name, "Alpha") == 0 && strcmp(pk.driver[1].name, "Beta") == 0, "driver names Alpha, Beta");
  check(pk.driver[0].color == 0x1fc8e0u && pk.driver[1].color == 0xe04fa0u, "colours 1fc8e0 and e04fa0");
  for (int d = 0; d < 2; d++) {
    const struct pack_driver *dr = &pk.driver[d];
    snprintf(line, sizeof line, "driver %d: mesh 24 vertices, 36 indices", d + 1);
    check(dr->mesh.vertex_count == 24 && dr->mesh.index_count == 36, line);
    snprintf(line, sizeof line, "driver %d: texture 16x16, portrait 64x64", d + 1);
    check(dr->texture.width == 16 && dr->texture.height == 16 && dr->portrait.width == 64 &&
              dr->portrait.height == 64,
          line);
    const uint32_t c = 0xFF000000u | dr->color;
    snprintf(line, sizeof line, "driver %d: texel (0, 0) and portrait border are the driver's colour", d + 1);
    check(asset_tex_texel(&dr->texture, 0, 0) == c && asset_tex_texel(&dr->portrait, 0, 0) == c, line);
    snprintf(line, sizeof line, "driver %d: texture stripe row 3 is white", d + 1);
    check(asset_tex_texel(&dr->texture, 0, 3) == 0xFFF5F5F5u, line);
  }
  check(pk.driver[0].mesh.vertices == pk.driver[1].mesh.vertices, "both drivers share one mesh entry");
  check(pk.driver[0].texture.texels != pk.driver[1].texture.texels, "each driver has its own texture entry");
  const asset_mesh *m = &pk.driver[0].mesh;
  check(m->bounds_min[0] == -1.0f && m->bounds_min[1] == 0.0f && m->bounds_min[2] == -0.5f &&
            m->bounds_max[0] == 1.0f && m->bounds_max[1] == 1.0f && m->bounds_max[2] == 0.5f,
        "mesh bounds x -1..1, y 0..1, z -0.5..0.5");
  asset_mesh_vertex(m, 0, v);
  check(v[0] == 1.0f && v[1] == 0.0f && v[2] == -0.5f && v[3] == 1.0f && v[4] == 0.0f && v[5] == 0.0f,
        "vertex 0 is (1, 0, -0.5), normal +x");
  check(asset_mesh_index(m, 35) == 23, "index 35 is 23");
  for (int code = PACK_E_SIZE; code >= PACK_E_TEXTURE; code--)
    if (strcmp(pack_error_text(code), "unknown error") == 0) check(0, "every code has a text");
}

static void test_header(void) {
  uint8_t *p;
  expect(base, 31, PACK_E_SIZE, "31 bytes");
  expect(base, 0, PACK_E_SIZE, "0 bytes");
  {
    const size_t big = PACK_MAX_SIZE + 16;
    uint8_t *b = (uint8_t *)calloc(1, big);
    memcpy(b, base, base_size);
    wr32(b + 8, (uint32_t)big);
    expect(b, big, PACK_E_SIZE, "a file over 2 MiB");
    free(b);
  }
  p = fresh(), p[0] = 'k', expect(p, base_size, PACK_E_MAGIC, "magic kPAK"), free(p);
  p = fresh(), wr16(p + 4, 0), expect(p, base_size, PACK_E_VERSION, "version 0"), free(p);
  p = fresh(), wr16(p + 4, 2), expect(p, base_size, PACK_E_VERSION, "version 2"), free(p);
  p = fresh(), wr16(p + 6, 0), expect(p, base_size, PACK_E_COUNT, "entry count 0"), free(p);
  p = fresh(), wr16(p + 6, 65), expect(p, base_size, PACK_E_COUNT, "entry count 65"), free(p);
  {
    uint8_t small[48];
    memcpy(small, base, 48);
    wr16(small + 6, 1);
    wr32(small + 8, 48);
    expect(small, 48, PACK_E_COUNT, "the entry table does not fit");
  }
  p = fresh(), wr32(p + 8, (uint32_t)base_size + 1), expect(p, base_size, PACK_E_SIZE, "total size + 1"), free(p);
  p = fresh(), wr32(p + 8, (uint32_t)base_size - 16), expect(p, base_size, PACK_E_SIZE, "total size - 16"), free(p);
  p = fresh(), p[12] = 1, expect(p, base_size, PACK_E_RESERVED, "reserved byte 12"), free(p);
  p = fresh(), p[31] = 0x80, expect(p, base_size, PACK_E_RESERVED, "reserved byte 31"), free(p);

  /* Truncation at every 16-byte boundary: the header's size no longer matches; with the size patched, the
   * entries no longer fit. */
  int bad = 0, bad_patched = 0, n = 0;
  for (size_t t = 16; t < base_size; t += 16, n++) {
    if (open_copy(base, t, NULL) != PACK_E_SIZE) bad++;
    p = fresh();
    if (t >= 12) wr32(p + 8, (uint32_t)t);
    const int rc = open_copy(p, t, NULL);
    if (rc == PACK_OK || (t >= PACK_HEADER_SIZE && rc != PACK_E_ENTRY && rc != PACK_E_COUNT)) bad_patched++;
    free(p);
  }
  char line[120];
  snprintf(line, sizeof line, "truncation at all %d 16-byte boundaries: bad size", n);
  check(bad == 0, line);
  snprintf(line, sizeof line, "truncation at all %d 16-byte boundaries with the size patched: refused", n);
  check(bad_patched == 0, line);
}

static void test_table(void) {
  uint8_t *p, *r;
  p = fresh(), table_row(p, "mesh1.pmsh")[0] = 'M';
  expect(p, base_size, PACK_E_NAME, "upper-case letter in an entry name"), free(p);
  p = fresh(), table_row(p, "mesh1.pmsh")[2] = '-';
  expect(p, base_size, PACK_E_NAME, "'-' in an entry name"), free(p);
  p = fresh(), r = table_row(p, "tex2.ptex"), memset(r, 0, 16);
  expect(p, base_size, PACK_E_NAME, "an empty entry name"), free(p);
  p = fresh(), table_row(p, "pack.txt")[10] = 'x';
  expect(p, base_size, PACK_E_NAME, "an entry name not zero-padded (pack.txt\\0x)"), free(p);
  p = fresh(), memcpy(table_row(p, "face2.ptex"), "face1.ptex", 10);
  expect(p, base_size, PACK_E_ORDER, "a duplicate entry name"), free(p);
  {
    uint8_t row[24];
    p = fresh();
    memcpy(row, p + 32, 24);
    memcpy(p + 32, p + 56, 24);
    memcpy(p + 56, row, 24);
    expect(p, base_size, PACK_E_ORDER, "entries 1 and 2 swapped"), free(p);
  }
  r = NULL;
  p = fresh(), r = table_row(p, "tex1.ptex"), wr32(r + 16, rd32be(r + 16) + 8);
  expect(p, base_size, PACK_E_ENTRY, "an offset not 16-byte aligned"), free(p);
  p = fresh(), r = table_row(p, "face1.ptex"), wr32(r + 16, 160);
  expect(p, base_size, PACK_E_ENTRY, "an offset inside the entry table"), free(p);
  p = fresh(), r = table_row(p, "face1.ptex"), wr32(r + 16, 0x10), wr32(r + 20, 0xFFFFFFF8u);
  expect(p, base_size, PACK_E_ENTRY, "offset 0x10, size 0xFFFFFFF8 (wraps in 32 bits)"), free(p);
  p = fresh(), r = table_row(p, "tex2.ptex"), wr32(r + 20, 0);
  expect(p, base_size, PACK_E_ENTRY, "size 0"), free(p);
  p = fresh(), r = table_row(p, "tex2.ptex"), wr32(r + 16, (uint32_t)((base_size + 31) & ~(size_t)15));
  expect(p, base_size, PACK_E_ENTRY, "an offset past the end"), free(p);
  p = fresh(), r = table_row(p, "tex2.ptex"), wr32(r + 20, (uint32_t)base_size - rd32be(r + 16) + 1);
  expect(p, base_size, PACK_E_ENTRY, "an entry ending one byte past the end"), free(p);
  p = fresh(), r = table_row(p, "tex2.ptex"), wr32(r + 16, 0xFFFFFFF0u);
  expect(p, base_size, PACK_E_ENTRY, "offset 0xFFFFFFF0"), free(p);
  p = fresh(), wr32(table_row(p, "face2.ptex") + 16, rd32be(table_row(p, "face1.ptex") + 16));
  expect(p, base_size, PACK_E_OVERLAP, "two entries at the same offset"), free(p);
  p = fresh(), wr32(table_row(p, "mesh1.pmsh") + 20, rd32be(table_row(p, "mesh1.pmsh") + 20) + 32);
  expect(p, base_size, PACK_E_OVERLAP, "an entry running into the next"), free(p);
  p = fresh(), table_row(p, "pack.txt")[7] = 'u';
  expect(p, base_size, PACK_E_NO_MANIFEST, "no pack.txt entry (pack.txu)"), free(p);
}

static void test_manifest(void) {
  char big[PACK_MANIFEST_MAX + 2];
  expect_manifest(NULL, good_manifest, PACK_OK, "the same manifest moved to the end opens");
  expect_manifest("e04fa0\n", "e04fa0", PACK_OK, "a last line without LF opens");
  expect_manifest("name=Test Pack\n", "name=Test Pack\r\n", PACK_E_MANIFEST, "a CR in the manifest");
  {
    char m[sizeof good_manifest];
    size_t size;
    memcpy(m, good_manifest, sizeof good_manifest);
    m[3] = 0;
    uint8_t *p = with_entry("pack.txt", m, sizeof good_manifest - 1, &size);
    expect(p, size, PACK_E_MANIFEST, "a NUL in the manifest");
    free(p);
  }
  memset(big, '#', sizeof big);
  memcpy(big, good_manifest, sizeof good_manifest - 1);
  big[PACK_MANIFEST_MAX + 1] = 0;
  expect_manifest(NULL, big, PACK_E_MANIFEST, "a manifest of 4097 bytes");
  expect_manifest("drivers=2\n", "drivers=2\n\n", PACK_E_MANIFEST, "an empty line");
  expect_manifest("drivers=2\n", "drivers=2\nhello\n", PACK_E_MANIFEST, "a line without '='");
  expect_manifest("drivers=2\n", "drivers=2\n=x\n", PACK_E_MANIFEST, "an empty key");
  expect_manifest("name=Test Pack", "name=", PACK_E_MANIFEST, "an empty value");
  expect_manifest("name=Test Pack\n", "", PACK_E_KEY, "no name key");
  expect_manifest("drivers=2\n", "", PACK_E_KEY, "no drivers key");
  expect_manifest("drivers=2\n", "drivers=2\nname=Again\n", PACK_E_KEY, "a repeated key");
  expect_manifest("drivers=2\n", "drivers=2\nspeed=9\n", PACK_E_KEY, "an unknown key (speed)");
  expect_manifest("drivers=2\n", "drivers=2\ndriver1.weight=1\n", PACK_E_KEY, "an unknown driver field");
  expect_manifest("drivers=2\n", "drivers=2\ndriver5.name=Five\n", PACK_E_KEY, "a driver5 key");
  expect_manifest("drivers=2\n", "drivers=2\nNAME=x\n", PACK_E_KEY, "keys are case-sensitive");
  expect_manifest("driver2.texture=tex2.ptex\n", "", PACK_E_KEY, "no driver2.texture");
  expect_manifest("drivers=2\n", "drivers=2\ndriver3.name=Gamma\n", PACK_E_KEY, "driver3.name with drivers=2");
  expect_manifest("drivers=2", "drivers=1", PACK_E_KEY, "drivers=1 with driver2 keys");
  expect_manifest("drivers=2", "drivers=0", PACK_E_VALUE, "drivers=0");
  expect_manifest("drivers=2", "drivers=5", PACK_E_VALUE, "drivers=5");
  expect_manifest("drivers=2", "drivers=02", PACK_E_VALUE, "drivers=02");
  expect_manifest("name=Test Pack", "name=ABCDEFGHIJKLMNOPQRSTUVWXY", PACK_E_VALUE, "a 25-character pack name");
  expect_manifest("name=Test Pack", "name=ABCDEFGHIJKLMNOPQRSTUVWX", PACK_OK, "a 24-character pack name opens");
  expect_manifest("name=Test Pack", "name=Caf\xc3\xa9", PACK_E_VALUE, "a non-ASCII pack name");
  expect_manifest("name=Test Pack", "name=Tab\there", PACK_E_VALUE, "a tab in the pack name");
  expect_manifest("driver1.name=Alpha", "driver1.name=ABCDEFGHIJKLMNOPQ", PACK_E_VALUE, "a 17-character driver name");
  expect_manifest("driver1.name=Alpha", "driver1.name=ABCDEFGHIJKLMNOP", PACK_OK, "a 16-character driver name opens");
  expect_manifest("driver1.name=Alpha", "driver1.name=A\x7f", PACK_E_VALUE, "a DEL in a driver name");
  expect_manifest("1fc8e0", "1fc8eg", PACK_E_VALUE, "a colour that is not hex");
  expect_manifest("1fc8e0", "1fc8e", PACK_E_VALUE, "a colour of 5 digits");
  expect_manifest("1fc8e0", "1fc8e00", PACK_E_VALUE, "a colour of 7 digits");
  expect_manifest("1fc8e0", "1FC8E0", PACK_OK, "an upper-case colour opens");
  expect_manifest("driver1.mesh=mesh1.pmsh", "driver1.mesh=mesh9.pmsh", PACK_E_MISSING, "a driver naming a missing entry");
  expect_manifest("driver1.mesh=mesh1.pmsh", "driver1.mesh=mesh1.pmsh.longer.name", PACK_E_MISSING,
                  "a driver naming an entry longer than 16");
  expect_manifest("driver1.mesh=mesh1.pmsh", "driver1.mesh=tex1.ptex", PACK_E_MESH, "a texture used as a mesh");
  expect_manifest("driver1.texture=tex1.ptex", "driver1.texture=mesh1.pmsh", PACK_E_TEXTURE, "a mesh used as a texture");
  expect_manifest("driver1.portrait=face1.ptex", "driver1.portrait=tex1.ptex", PACK_E_TEXTURE,
                  "a 16x16 texture used as a portrait");
  expect_manifest("driver1.texture=tex1.ptex", "driver1.texture=face2.ptex", PACK_OK, "a 64x64 portrait as a texture opens");
}

static void test_assets(void) {
  expect_tex_size("tex1.ptex", 16, 8, PACK_E_TEXTURE, "a texture 16x8 (side under 16)");
  expect_tex_size("tex1.ptex", 12, 16, PACK_E_TEXTURE, "a texture 12x16 (not a power of two)");
  expect_tex_size("tex1.ptex", 16, 16, PACK_OK, "a texture rewritten as 16x16 opens");
  expect_tex_size("face1.ptex", 64, 32, PACK_E_TEXTURE, "a portrait 64x32");
  expect_tex_size("face1.ptex", 32, 32, PACK_E_TEXTURE, "a portrait 32x32");
  expect_tex_size("tex2.ptex", 16, 17, PACK_E_TEXTURE, "a texture whose data runs past its entry");
  {
    uint8_t *p = fresh();
    memcpy(entry_data(p, "tex2.ptex"), "PTEY", 4);
    expect(p, base_size, PACK_E_TEXTURE, "a texture with a bad magic"), free(p);
    p = fresh();
    memcpy(entry_data(p, "mesh1.pmsh"), "PMSX", 4);
    expect(p, base_size, PACK_E_MESH, "a mesh with a bad magic"), free(p);
  }
  expect_mesh(4096, 12288, PACK_OK, "a mesh of exactly 4,096 vertices and 12,288 indices opens");
  expect_mesh(4097, 3, PACK_E_MESH, "a mesh of 4,097 vertices");
  expect_mesh(3, 12291, PACK_E_MESH, "a mesh of 12,291 indices");
  /* Bounds at entry bytes 24 (min x, y, z) and 36 (max x, y, z); vertex 0's position at 64. */
  expect_mesh_word(24, 0x7FC00000u, PACK_E_MODEL, "a NaN min x");
  expect_mesh_word(40, 0x7F800000u, PACK_E_MODEL, "an infinite max y");
  expect_mesh_word(36, 0x40000000u, PACK_E_MODEL, "max x 2.0 (box too long)");
  expect_mesh_word(36, 0x3FC00000u, PACK_OK, "max x 1.5 opens");
  expect_mesh_word(28, 0xBDCCCCCDu, PACK_E_MODEL, "min y -0.1 (below the ground)");
  expect_mesh_word(44, 0x3F8CCCCDu, PACK_E_MODEL, "max z 1.1 (too wide)");
  expect_mesh_word(40, 0x3FC00001u, PACK_E_MODEL, "max y just over 1.5");
  expect_mesh_word(24, 0x3F800000u, PACK_E_MODEL, "min x 1.0 above a vertex at -1 (and min x = max x)");
  expect_mesh_word(36, 0x3F000000u, PACK_E_MODEL, "max x 0.5 below a vertex at 1 (vertex outside its bounds)");
  expect_mesh_word(64, 0x3FA00000u, PACK_E_MODEL, "vertex 0 at x 1.25, outside bounds max x 1");
  expect_mesh_word(68, 0xFFC00000u, PACK_E_MODEL, "vertex 0 y NaN");
  expect_mesh_word(64, 0x80000000u, PACK_OK, "vertex 0 at x -0 opens");
  expect_mesh_word(24, 0x3F800001u, PACK_E_MODEL, "min x above max x");
}

/* Every field of an opened pack is in range and every pointer lies inside the buffer. */
static int in_range(const struct pack *pk, const uint8_t *buf, size_t size) {
  const uint8_t *end = buf + size;
  size_t n = strlen(pk->name);
  if (n < 1 || n > PACK_NAME_MAX || pk->drivers < 1 || pk->drivers > PACK_MAX_DRIVERS) return 0;
  for (size_t i = 0; i < n; i++)
    if (!printable((uint8_t)pk->name[i])) return 0;
  for (int d = 0; d < pk->drivers; d++) {
    const struct pack_driver *dr = &pk->driver[d];
    n = strlen(dr->name);
    if (n < 1 || n > PACK_DRIVER_NAME_MAX || dr->color > 0xFFFFFFu) return 0;
    for (size_t i = 0; i < n; i++)
      if (!printable((uint8_t)dr->name[i])) return 0;
    const asset_mesh *m = &dr->mesh;
    if (m->vertex_count < 1 || m->vertex_count > PACK_MESH_MAX_VERTICES || m->index_count < 3 ||
        m->index_count > PACK_MESH_MAX_INDICES || m->vertices < buf || m->indices < buf ||
        m->vertices + 32 * (size_t)m->vertex_count > end || m->indices + 2 * (size_t)m->index_count > end)
      return 0;
    for (uint32_t i = 0; i < m->index_count; i++)
      if (asset_mesh_index(m, i) >= m->vertex_count) return 0;
    const asset_tex *t[2] = {&dr->texture, &dr->portrait};
    for (int k = 0; k < 2; k++)
      if (t[k]->width < PACK_TEX_MIN || t[k]->width > PACK_TEX_MAX || t[k]->height < PACK_TEX_MIN ||
          t[k]->height > PACK_TEX_MAX || t[k]->texels < buf || t[k]->texels + (size_t)t[k]->pitch * t[k]->height > end)
        return 0;
    if (dr->portrait.width != PACK_PORTRAIT || dr->portrait.height != PACK_PORTRAIT) return 0;
  }
  return 1;
}

static void test_fuzz(void) {
  uint32_t seed = 0x018C0FFEu, opened = 0, refused = 0, out_of_range = 0;
  for (int run = 0; run < FUZZ_RUNS; run++) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    const size_t at = seed % base_size;
    const uint8_t flip = (uint8_t)(1 + (seed >> 16) % 255);
    uint8_t *copy = (uint8_t *)malloc(base_size);
    memcpy(copy, base, base_size);
    copy[at] ^= flip;
    struct pack pk;
    if (pack_open(copy, base_size, &pk) == PACK_OK) {
      opened++;
      if (!in_range(&pk, copy, base_size)) out_of_range++;
    } else {
      refused++;
    }
    free(copy);
  }
  char line[160];
  snprintf(line, sizeof line, "%d single-byte corruptions: %u opened in range, %u refused, %u out of range",
           FUZZ_RUNS, (unsigned)(opened - out_of_range), (unsigned)refused, (unsigned)out_of_range);
  check(out_of_range == 0 && opened + refused == FUZZ_RUNS && refused > 0, line);
}

int main(void) {
  base_size = pack_test_kpk_size;
  base = (uint8_t *)malloc(base_size);
  if (base == NULL) return 1;
  memcpy(base, pack_test_kpk, base_size);
  test_good();
  test_header();
  test_table();
  test_manifest();
  test_assets();
  test_fuzz();
  free(base);
  printf("%s: %d failure%s\n", failures ? "FAIL" : "ok  ", failures, failures == 1 ? "" : "s");
  return failures ? 1 : 0;
}
