# Asset converter

`tools/assetc.py` turns PNG images and glTF 2.0 meshes into two small binary formats the PS3 can use as they are:
textures whose texels are the RSX's `A8R8G8B8` bytes, and meshes whose vertices are big-endian floats and whose indices
are big-endian 16-bit values. `engine/src/asset.c` (header `engine/include/engine/asset.h`) checks and opens the files.
The tool uses only Python 3's standard library, so nothing is vendored and `docs/third-party.md` has no row for it.

Every number in both formats is big-endian. The data offsets are aligned to 16 bytes only: a PS3 program copies the
data into `rsxMemalign` memory before the RSX reads it. The reader's pointers point into the caller's buffer.

## Texture files

`.ptex`:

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

PNG input: 8-bit depth; colour types 0 (grey), 2 (RGB), 3 (palette, with `tRNS` alpha when present), 4 (grey and alpha)
and 6 (RGBA); not interlaced; all five filter types; any number of `IDAT` chunks. Bytes are copied: there is no colour
or gamma conversion. Grey and RGB give alpha 255. A `tRNS` chunk on a palette image may have fewer entries than the
palette (the rest are opaque). Ancillary chunks other than `tRNS` are ignored; an unknown critical chunk is an error.

Errors: 16-bit or lower bit depths, interlace, a bad CRC, a missing `IHDR`, `IDAT` or `IEND`, size 0 or above 4096,
`tRNS` on a colour type other than 3, a palette index past the `PLTE` entries, a palette image without `PLTE`, a filter
byte above 4, and image data longer or shorter than the image needs (decompression is bounded by that length). Bytes
after `IEND` are an error too: some programs leave the rest of the old file there when they save a cropped picture over
a larger one. Open the picture and save it again as a new file.

## Mesh files

`.pmsh`:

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

glTF input (`.gltf` with `data:` or relative file buffers, and `.glb`; the kind is taken from the content, not the
extension): the first mesh only (`meshes[0]`). All its primitives, in order, are appended into one vertex list and one
index list, each primitive's indices offset by the vertices before it. Each primitive must be mode 4 (triangles, the
default) with `POSITION` and `NORMAL` as `VEC3` float accessors. `TEXCOORD_0` as `VEC2` float is optional (zeros when
absent). Indices are optional (0, 1, 2, ... when absent) and may be unsigned byte, short or int, each below the primitive's
vertex count. `byteStride` on a buffer view and `byteOffset` on both accessor and view are honoured, and every read is
checked against the view's and the buffer's length. Values are copied, not rescaled.

Errors: an `asset.version` other than `"2.0"`, or a `minVersion` other than that, an accessor without `bufferView`,
`sparse`, normalized or non-float attributes, NaN or infinite values, any `extensionsRequired`, a `uint32` index above
65535, and a buffer URI that is not `data:...;base64,` or a plain relative file name beside the input (no scheme, no
`..`, not absolute, no percent-escapes, not a link to a file outside the input's folder). A GLB must have a
little-endian header (`glTF`, version 2, total length equal to the file size), a `JSON` chunk and an optional `BIN`
chunk, each padded to 4 bytes; anything else is an error.

Ignored: node transforms, materials, skins, animations, cameras, other meshes and other attributes (colours, tangents,
more UV sets).

glTF's conventions carry over unchanged: Y up, counter-clockwise front faces, UV origin at the top-left of the image
(as in `.ptex` rows).

## Converting

```
python3 tools/assetc.py tex  in.png  out.ptex
python3 tools/assetc.py mesh in.gltf out.pmsh        # or in.glb
python3 tools/assetc.py header out.h name=file.ptex [name=file.pmsh ...]
```

`header` writes each file as `static const unsigned char <name>[]` (16-byte aligned, 16 bytes per line in lower-case hex)
with `static const unsigned long <name>_size`, so a test can embed converted files; both are marked `unused`.

Success prints nothing and exits 0. Every failure prints `assetc: <file>: <reason>` and exits 2, never a traceback. The
output is written to a temporary file beside the target and renamed on success, so a failed run leaves no output file.
The output bytes depend only on the input.

In C, `asset_tex_open` and `asset_mesh_open` check a buffer and return 0 or a negative `ASSET_E_...` code, leaving the
output untouched. `asset_mesh_vertex`, `asset_mesh_index` and `asset_tex_texel` read values on any host; on the PS3
the vertex and texel bytes can be used in place.

## Test assets

`tests/assets/make-inputs.py` writes the test inputs (`rgba.png`, `palette.png`, `grey-alpha.png`, `filters.png`,
`filters-rgb.png`, `triangle.gltf`, `quad.glb`) into its own folder, with the same bytes every run: the PNGs use stored
deflate blocks the script writes itself. `bash tests/assets/regenerate.sh` converts them and writes
`tests/assets/generated/assets.h`, which `tests/host/asset_test.c` and `tests/big-endian/asset_roundtrip.c` include.
Both are committed; the ticket's checks regenerate them and require the same bytes.

## Limits

- No other image formats, no mipmaps, no swizzled or compressed (DXT) textures, no colour conversion.
- Textures are at most 4096 x 4096; meshes at most 65535 vertices, one mesh per file.
- No scene graph, node transforms, materials, skinning or animation.
- Kart Racer (018) loads them from driver packs (`docs/packs.md`), which wrap them in a checked `.kpk` file.
