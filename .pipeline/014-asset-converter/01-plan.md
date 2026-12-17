---
status: approved
ticket: 014
base_sha: c500818
lanes: host, big-endian
round: 1
---
# 014: Asset converter

## Goal
A host tool turns PNG images and glTF 2.0 meshes into two small binary formats the PS3 can use as they are:
textures whose texels are the RSX's `A8R8G8B8` bytes and meshes whose vertices are big-endian floats and whose indices
are big-endian 16-bit values. A portable engine reader checks and opens those files. Round-trip tests convert fixed
inputs and read them back, in the host lane and in the big-endian lane, where the data must also be usable in place.

## Found while planning
- No third-party code is needed: Python 3's standard library has `zlib`, `struct`, `json` and `base64`, enough for
  8-bit PNG and glTF 2.0 (`.gltf` with `data:` or file URIs, and `.glb`). Downloading `stb_image` or `cgltf` would
  add vendored code and licence rows for no gain at this size.
- The RSX takes linear `A8R8G8B8` textures with any pitch that is a multiple of 4 (012 used 128x48); its largest 2D
  texture is 4096x4096.
- Host and big-endian lane tests are `.c` files that `#include` the engine `.c` they test; since 012 both lanes add
  `-I engine/include`. A test may include other repo files by a quoted path relative to itself.
- Neither lane runs Python, so the converted files reach the C tests as generated C headers.

## Decisions (planner)
1. **`tools/assetc.py`** (Python 3 standard library only), commands:
   - `tex <in.png> <out.ptex>`: PNG to texture.
   - `mesh <in.gltf|in.glb> <out.pmsh>`: glTF to mesh.
   - `header <out.h> <name>=<file> [<name>=<file> ...]`: each file as `static const unsigned char <name>[]` with
     `<name>_size`, 16 bytes per line in lower-case hex, so tests can embed converted files.
   Errors print `assetc: <file>: <reason>` and exit 2; success prints nothing and exits 0. Every failure, including
   malformed JSON, missing keys, out-of-range accessor or view bounds, bad base64, `zlib.error` and any other
   exception, ends that way: one catch-all turns it into `assetc: <file>: <reason>`, never a traceback. Output is
   written to a temporary file beside the target and renamed only on success, so a failed run leaves no output file.
   Output bytes depend only on the input (no time, no paths, no dictionary order). The input kind is taken from its
   content (PNG signature, `glTF` magic for GLB, else JSON), not its extension.
   `header` writes each array as `static const unsigned char <name>[] __attribute__((aligned(16), unused))` and
   `static const unsigned long <name>_size __attribute__((unused))`, so a test that uses only some of them still
   builds under `-Werror` with GCC (both lanes' compilers).
2. **Texture file `.ptex`**, every number big-endian:

   | Offset | Size | Field |
   |---|---|---|
   | 0 | 4 | magic `PTEX` |
   | 4 | 2 | version 1 |
   | 6 | 2 | format 1 = `A8R8G8B8` linear |
   | 8 | 2 | width (1 to 4096) |
   | 10 | 2 | height (1 to 4096) |
   | 12 | 4 | pitch = width * 4 |
   | 16 | 4 | data offset = 32 |
   | 20 | 4 | data size = pitch * height |
   | 24 | 8 | zero |
   | 32 | ... | texels, rows top to bottom, each texel the bytes A, R, G, B |

   PNG input: 8-bit depth only; colour types 0 (grey), 2 (RGB), 3 (palette, with `tRNS` alpha when present), 4 (grey
   and alpha) and 6 (RGBA); non-interlaced; all five filter types; several `IDAT` chunks. Anything else (16-bit, bit
   depths below 8, interlace, bad CRC, a missing chunk, size 0 or above 4096) is an error. Ancillary chunks other than
   `tRNS` are ignored. `tRNS` on a palette image may have fewer entries than the palette (the rest are opaque); `tRNS`
   on any other colour type is an error, as are a palette index past the `PLTE` entries, a palette image without
   `PLTE`, a missing `IEND`, a filter byte above 4, and decompressed data longer or shorter than the image needs
   (decompression is bounded by that length). No colour or gamma conversion: bytes are copied.
3. **Mesh file `.pmsh`**, every number big-endian:

   | Offset | Size | Field |
   |---|---|---|
   | 0 | 4 | magic `PMSH` |
   | 4 | 2 | version 1 |
   | 6 | 2 | vertex format 1 = position 3, normal 3, UV 2 floats (32 bytes) |
   | 8 | 4 | vertex count (1 to 65535) |
   | 12 | 4 | index count (a multiple of 3, at least 3) |
   | 16 | 4 | vertex data offset = 64 |
   | 20 | 4 | index data offset = 64 + vertex count * 32 |
   | 24 | 24 | bounding box: min x, y, z, then max x, y, z (floats, over all positions) |
   | 48 | 16 | zero |
   | 64 | ... | vertices (IEEE 754 single floats), then indices (`uint16`), then zero bytes to a multiple of 4 |

   glTF input: the first mesh only (`meshes[0]`); all its primitives, in order, appended into one vertex and one index
   list (each primitive's indices offset by the vertices before it). Each primitive must be mode 4 (triangles, the
   default) with `POSITION` and `NORMAL` as `VEC3` float accessors; `TEXCOORD_0` as `VEC2` float is optional (zeros
   when absent); indices are optional (0, 1, 2 ... when absent) and may be unsigned byte, short or int, each below the
   vertex count. Interleaved data (`byteStride` on the buffer view) and `byteOffset` on both accessor and view
   are read correctly, with every read checked against the view's and buffer's length. Errors: an accessor without
   `bufferView`, `sparse`, normalized or non-float attributes, NaN or infinite values, any `extensionsRequired`, a
   `uint32` index above 65535, and a buffer URI that is not `data:...;base64,` or a plain relative file name beside
   the `.gltf` (no scheme, no `..`, not absolute). GLB: little-endian header (`glTF`, version 2, total length equal to
   the file size), a `JSON` chunk then an optional `BIN` chunk, each padded to 4 bytes; anything else is an error.
   Node transforms, materials, skins and animations are ignored (documented). Values are copied, not rescaled. glTF's
   conventions carry over unchanged and are documented for 015: Y up, counter-clockwise front faces, UV origin at the
   top-left of the image (as in `.ptex` rows).
4. **Engine reader, `engine/src/asset.c` and `engine/include/engine/asset.h`** (portable C11; includes `<stdint.h>`,
   `<stddef.h>`, `<string.h>` only):
   - `typedef struct { uint16_t width, height; uint32_t pitch; const uint8_t *texels; } asset_tex;`
     `int asset_tex_open(const void *data, size_t size, asset_tex *out)`.
   - `typedef struct { uint32_t vertex_count, index_count; const uint8_t *vertices; const uint8_t *indices; }
     asset_mesh;` `int asset_mesh_open(const void *data, size_t size, asset_mesh *out)`.
   - Both return 0, or a negative `ASSET_E...` code (bad size, magic, version, format, field out of range, offsets or
     sizes that do not fit inside `size`, non-zero reserved bytes, an index at or above the vertex count) and then
     leave `out` untouched. Every offset must equal the value in its table (other values are errors), the index count
     must be a multiple of 3 and at least 3, and every index below the vertex count; with at most 65535 vertices and
     4096x4096 texels no size overflows 32 bits. They read header fields byte by byte, so they work on any host; the data pointers point
     into the caller's buffer (no copy), which must stay alive.
   - `void asset_mesh_vertex(const asset_mesh *m, uint32_t i, float out[8])`, `uint16_t asset_mesh_index(const
     asset_mesh *m, uint32_t i)`, `uint32_t asset_tex_texel(const asset_tex *t, uint32_t x, uint32_t y)` (as
     `0xAARRGGBB`): byte-order-independent accessors for host code and tests.
   - `asset_mesh` also holds `float bounds_min[3], bounds_max[3]` from the header.
   - On the PS3 (big-endian) the vertex and texel bytes are already in the RSX's byte order: the comment says so, and
     the big-endian test proves it. The data offsets are aligned to 16 bytes only; a PS3 program copies the data into
     `rsxMemalign` memory before the RSX reads it (015).
5. **Test inputs, made by `tests/assets/make-inputs.py`** (standard library; writes the same bytes every run) and
   committed. Its PNGs use stored (uncompressed) deflate blocks written by the script itself (zlib header `78 01`,
   blocks of at most 65535 bytes, Adler-32), so the bytes do not depend on the zlib build. Inputs:
   `tests/assets/rgba.png` (4x2 RGBA, the 8 texels below, its data split over two `IDAT` chunks),
   `tests/assets/palette.png` (4x1, palette red, green, blue, white; `tRNS` with 3 entries 255, 128, 0, so white is
   opaque), `tests/assets/grey-alpha.png` (2x1
   grey and alpha, `(0, 255)` and `(200, 100)`), `tests/assets/filters-rgb.png` (3x5 RGB, row y uses filter type y, pixel
   `(x, y)` = `(200 + 20x - 10y, 30x + 40y + 10, 255 - 60x - 25y)`, so Sub, Average and Paeth see 3-byte pixels and
   Average sums past 255), `tests/assets/triangle.gltf` (one triangle, `data:` buffer, separate views, no `mode`,
   `uint16` indices, positions `(0,1,0) (-1,-1,0) (1,-1,0)`, normals `(0,0,1)`, UVs `(0.5,0) (0,1) (1,1)`) and
   `tests/assets/quad.glb` (two primitives of one triangle each, interleaved position and normal with `byteStride`
   24, no UVs, `uint8` indices in the first and `uint32` in the second, positions `(-1,-1,0) (1,-1,0) (1,1,0)` and `(-1,-1,0) (1,1,0) (-1,1,0)`). The rgba
   texels, row 0 then row 1, as `(R,G,B,A)`: `(255,0,0,255) (0,255,0,255) (0,0,255,255) (255,255,255,255)`,
   `(0,0,0,0) (255,128,0,128) (1,2,3,4) (250,251,252,253)`. The rgba PNG's two rows
   use filter types 1 and 4; `tests/assets/filters.png` (1x5 grey) uses filter types 0, 1, 2, 3, 4 on its rows, with
   grey values 10, 20, 30, 40, 50.
6. **Generated headers:** `tests/assets/generated/assets.h`, made by `bash tests/assets/regenerate.sh` (converts
   every input with `tools/assetc.py` into a temporary folder, then `header` with the names `rgba_ptex`,
   `palette_ptex`, `grey_alpha_ptex`, `filters_ptex`, `filters_rgb_ptex`, `triangle_pmsh`, `quad_pmsh`). Committed; a check regenerates it
   and requires the same bytes.
7. **Round-trip tests**, `tests/host/asset_test.c` and `tests/big-endian/asset_roundtrip.c`, both include
   `engine/src/asset.c` and `../assets/generated/assets.h`, and check every value of decision 5 through the accessors
   (texels exactly; floats exactly, as all inputs are exactly representable; indices) and that each open succeeds.
   Error cases built in the test from a valid file: size 0 and every size below the header, wrong magic, version 2,
   pitch not width * 4, data size past the end, a reserved byte set, an index equal to the vertex count, an odd index
   count not a multiple of 3, an offset other than the table's. Expected values are literals or the formulas of
   decision 5, never read from the converter. Bounds: triangle and quad `(-1,-1,0)` to `(1,1,0)`. The big-endian
   test also checks the data in its native representation, with `memcpy` (no pointer casts): the 32 bytes of the
   triangle's first vertex copied into `float[8]` equal its values, the 4 bytes of rgba's texel 1 copied into a
   `uint32_t` equal `0xFF00FF00`, and the vertex and texel pointers are 16-byte aligned. Each test prints a
   line per group and `<name>: N passed, 0 failed`; exit 0 only when all pass.
8. **Docs:** `docs/asset-converter.md` with the two format tables, the accepted inputs, the commands, how to
   regenerate the test headers, what is ignored, glTF's conventions (decision 3) and that data must be copied into
   RSX memory before drawing.

## Non-goals
- No other image formats, no mipmaps, no swizzled or compressed (DXT) textures, no colour conversion.
- No scene graph, node transforms, materials, skinning or animation; one mesh per file.
- No PS3 program uses the files yet (015 does). No asset loading from disk on the PS3 (files are embedded for now).

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`.
- [ ] `tools/assetc.py` as decisions 1 to 3. [1, 2]
- [ ] `engine/src/asset.c`, `engine/include/engine/asset.h` as decision 4. [1, 3]
- [ ] `tests/assets/make-inputs.py` and the six inputs of decision 5; running it again gives the same bytes. [2]
- [ ] `tests/assets/regenerate.sh` and `tests/assets/generated/assets.h` as decision 6; regenerating gives the same
      bytes. [2]
- [ ] `tests/host/asset_test.c` and `tests/big-endian/asset_roundtrip.c` as decision 7: host lane
      `host lane: 3 passed, 0 failed`, big-endian lane `big-endian lane: 3 passed, 0 failed`. [3]
- [ ] Error handling of `assetc.py`: each error input in check 2 exits 2 with a line starting `assetc: `, prints no
      traceback and leaves no output file. [2]
- [ ] `docs/asset-converter.md` as decision 8. [4]
- [ ] No personal data, binaries other than the committed PNG and GLB test inputs, or build output; only files in
      scope changed. [5, 6]

## Files in scope
- New: `tools/assetc.py`, `engine/src/asset.c`, `engine/include/engine/asset.h`, `tests/assets/make-inputs.py`,
  `tests/assets/regenerate.sh`, `tests/assets/rgba.png`, `tests/assets/palette.png`, `tests/assets/grey-alpha.png`,
  `tests/assets/filters.png`, `tests/assets/filters-rgb.png`, `tests/assets/triangle.gltf`, `tests/assets/quad.glb`,
  `tests/assets/generated/assets.h`, `tests/host/asset_test.c`, `tests/big-endian/asset_roundtrip.c`,
  `docs/asset-converter.md`
- `.pipeline/014-asset-converter/02-impl-report.md`

## Steps
1. `assetc.py` with `tex` and `header`; the PNG inputs; check by hand.
2. `mesh`; the glTF inputs.
3. `asset.c`/`asset.h`, `regenerate.sh`, the generated header, both tests; both lanes.
4. Docs; `checks.sh` until `ALL CHECKS PASSED`; the report.

## Edge cases
- Byte order: every header field and value is written big-endian by `struct.pack('>...')`; the reader assembles
  fields from bytes; the big-endian lane reads data in place.
- Alignment: data offsets are 32 (texture) and 64 (mesh); the generated arrays are 16-byte aligned; tests read
  native values with `memcpy` only.
- glTF: interleaved views, accessor offsets, several primitives, missing UVs and indices, `uint8`/`uint16`/`uint32`
  indices; a `uint32` index above 65535 is an error.
- Determinism: no timestamps; `json` output is not used for binary data; zlib is only used for decoding.

## Lanes and checks
`lanes: host, big-endian`. On the Mac, agents run the lanes and `checks.sh` in the lanes container:
`docker run --rm --platform linux/amd64 -v ps3dev-opt:/opt -v "$PWD":/src -w /src ps3-homebrew-lanes bash -c
'<command>'` (the image has the cross compilers). The implementer runs `checks.sh` (with `PRIVATE_WORDS` set) and the
adversary runs it again; it must end `ALL CHECKS PASSED`. Its checks:
1. New files exist and are not empty; the Python files compile; the engine files include only the allowed headers.
2. Tool: inputs and the generated header regenerate to the same bytes; the converted rgba texture, triangle mesh and
  quad mesh match bytes the checks script builds itself from decisions 2, 3 and 5 (an independent writer); every
   error input (PNG: 16-bit, interlaced, bad CRC, 4097 wide, filter byte 5, palette without `PLTE`, palette index past
   `PLTE`, no `IEND`, `tRNS` on RGB; glTF: mode 1, no `NORMAL`, index equal to the vertex count, `uint32` index 70000,
   `http:` URI, `../` URI, accessor without `bufferView`, `sparse`, a NaN position, an accessor past its view; GLB: bad
   version, length not the file size; a text file) exits 2 with `assetc: `, no `Traceback` and no output file.
3. Lanes: host `host lane: 3 passed, 0 failed`, big-endian `big-endian lane: 3 passed, 0 failed`.
4. `docs/asset-converter.md` has `## ` headings `Texture files`, `Mesh files`, `Converting`, `Test assets`, `Limits`.
5. No personal data or email address; no binaries except the PNG/GLB inputs under `tests/assets/` and the PNGs under
   `docs/images/`; no build output.
6. Only files in scope changed since `base_sha` (this folder excluded).

## Checks for the owner
none (no PS3 program changes; 015 shows these files on screen).

## Plan review triage
The review (`00-plan-review.md`) gave PLAN_CHANGES: 6 major, several minor, and format points for 015. All accepted
and folded in; approved by the main session, as the owner asked.
- Majors: `memcpy` instead of pointer casts in the big-endian test; generated arrays marked `unused` and aligned;
  stored-deflate PNG inputs (no zlib build dependence); a 3x5 RGB filter image with formula pixels; fixtures for
  multiple `IDAT`, partial `tRNS`, `uint32` indices, absent `mode`, and errors for every listed PNG, glTF and GLB case;
  a catch-all so no input ends in a traceback, and no partial output file.
- Minors: `byteStride` on the view, GLB detected by magic, safe relative URIs only, NaN and infinity rejected, exact
  offsets and index-count rules in the reader, independent bytes for the quad too.
- For 015: a bounding box in the mesh header (now 64 bytes), glTF conventions documented, and the copy into RSX
  memory stated.
