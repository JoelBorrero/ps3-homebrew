# 3D Basics

Written by ticket 015. The first 3D picture: two lit models made for this project, a cube and a pyramid, drawn
through the RSX with a perspective camera and a depth buffer, from meshes converted by the asset converter
([asset-converter.md](asset-converter.md)). The pyramid stands in front of part of the cube and is drawn first, so
only the depth test keeps the cube from covering it.

## Build

Needs the PS3 SDK (`bash tools/ps3dev-setup.sh` once, then `source tools/ps3dev-env.sh` in each shell).

```
source tools/ps3dev-env.sh
make -C apps/basics3d          # basics3d.self (compiles shaders/basics3d.vcg and basics3d.fcg with cgcomp)
make -C apps/basics3d pkg      # basics3d.pkg and basics3d.gnpdrm.pkg ("3D Basics", HBKR00015)
make -C apps/basics3d clean    # removes build/ and every output
```

Build outputs land in `apps/basics3d/` and `apps/basics3d/build/` and are not committed; run `make clean` when you
are done. The build compiles `apps/basics3d/source`, the portable engine code in `engine/src` (with `mat4.c` and
`asset.c`) and the PS3 video module in `engine/ps3`, with `-O2 -Wall -Wextra -Werror`.

The **test build** is the same source with `BASICS3D_TEST_FRAMES=300`, which stops after 300 frames. The emulator
lane builds it from `tests/ps3-emulator/basics3d_frames/Makefile`, which includes `apps/basics3d/Makefile`. The
variable left in your environment changes the build: unset it for the real one, and run `make clean` before
building with another value.

The code: `apps/basics3d/source/main.c` (programs, uniforms, meshes into RSX memory, the frame, pads, exit),
`apps/basics3d/source/scene.c` (camera, model matrices, colours, light), `apps/basics3d/source/models.h` (the
converted meshes), the two shaders in `apps/basics3d/shaders/`, and `engine/src/mat4.c` (matrices). The depth,
matrix and indexed-draw calls follow PSL1GHT's `rsxtest` sample.

## What it shows

![The reference image: an orange cube, turned and tipped towards the camera, and a blue pyramid in front of its right side, lit from the upper right, on dark blue](images/basics3d-reference.png)

World space is right-handed with y up. The background is `0xff102040`, as in the other apps.

| Item | Value |
|---|---|
| Camera | eye (0, 1.6, 5), target (0, 0, 0), up (0, 1, 0); `perspective(50 degrees, W / H, 1, 20)` |
| Pyramid (drawn first) | model = `translate(0.6, -0.2, 0.6) * rotate_y(-25 deg)`; base colour (0.30, 0.60, 0.95) |
| Cube (drawn second) | model = `translate(-0.7, 0, -0.8) * rotate_y(35 deg) * rotate_x(20 deg)`; base colour (0.90, 0.45, 0.20) |
| Light | direction to the light `L = normalize(0.4, 0.9, 0.6)` |
| Colour | `base * (0.2 + 0.8 * max(0, dot(N, L)))`, N the face normal turned by the model's rotation |

The scene is static, so a screenshot does not depend on when it is taken. Culling is off. Every face is flat (its
vertices share one normal), so each face has one colour.

It prints `basics3d: start`, `basics3d: frame <n>` every 60 frames and `basics3d: done after <n> frames` to the TTY.
It exits when START is pressed on any of up to 7 pads, or when Quit Game is chosen from the PS button menu. A setup
failure prints `basics3d: error <what>` and exits.

The image above is `docs/images/basics3d-reference.png`, made by `python3 tools/basics3d-reference.py make
docs/images/basics3d-reference.png` (1280x720).

## Matrices and conventions

`engine/include/engine/mat4.h` (portable C11, tested by `tests/host/mat4_test.c` in the host lane):

- `typedef struct { float m[16]; } mat4;` is **row-major**, element (row r, column c) at `m[r * 4 + c]`, for column
  vectors: `v' = M v`. `mat4_mul(a, b)` is `a * b`, which applies `b` first.
- `mat4_translate`, `mat4_rotate_x`, `mat4_rotate_y` (radians, counter-clockwise looking down the axis towards the
  origin), `mat4_look_at(eye, target, up)` (right-handed; the camera looks along its -z, x to the right),
  `mat4_perspective(fovy, aspect, near, far)` (OpenGL's: a point at -near on the axis lands on NDC z -1, at -far on
  +1), `mat4_mul_vec4`.
- No `M_PI` (it is hidden under `-std=c11`): constants are spelled out.

The app uploads each matrix **as is**, 16 floats row by row, with `rsxSetVertexProgramParameter` to a Cg
`float4x4` uniform; each constant register then holds one row, so `mul(M, v)` in Cg is `M v`. (`rsxtest` transposes
its column-major vectormath matrices before uploading, which gives the same row-major layout.) A transposed upload
shows a visibly wrong picture that the screenshot check fails: fix the upload or the math, never the check.

The vertex shader gets `mvp = projection * view * model`, `model`, `color` and `light` (xyz = L), and outputs
`mul(mvp, float4(position, 1))` and the lit colour (alpha 1); the normal is turned with `mul(model, float4(normal,
0))`, so translation does not apply. The models have no scaling, so no inverse-transpose is needed. The fragment
shader returns the colour.

The viewport (`engine/ps3/video.c`) is GL-style: clip x and y map to pixels with y flipped (clip y up, screen y
down), and clip z from -w to w maps to depth 0 to 1 (scale 0.5, offset 0.5).

## Depth

`video_init` allocates and binds a `Z24S8` depth buffer, and `video_begin_frame` turns depth test and write off.
Each frame 3D Basics:

1. `video_begin_frame()`, `video_clear_screen(0xff102040)`;
2. `video_clear_depth()` (new in 015): turns depth write on (as `rsxtest` clears with it on, and leaves it on),
   `rsxSetClearDepthStencil(context, 0xffffff00)` and `rsxClearSurface(context, GCM_CLEAR_Z | GCM_CLEAR_S)` over the
   whole screen: depth to the far value, stencil to 0;
3. depth test on with `GCM_LESS`, depth write on, `rsxSetZMinMaxControl(context, GCM_FALSE, GCM_TRUE, GCM_FALSE)`;
4. per mesh, pyramid then cube: its attributes bound again, the four uniforms, and
   `rsxDrawIndexArray(context, GCM_TYPE_TRIANGLES, offset, index_count, GCM_INDEX_TYPE_16B, GCM_LOCATION_RSX)`;
5. `video_flip()`.

As the pyramid is drawn first and is nearer, the cube's pixels behind it fail the `GCM_LESS` test. Without the depth
test the cube would cover it; with depth cleared between the meshes too. The reference script draws both of those
wrong pictures (`--no-depth`, `--cube-over`), and `check` fails them.

## Models

`apps/basics3d/models/make-models.py` (standard library, the same bytes every run) writes `cube.gltf` and
`pyramid.gltf`, glTF 2.0 with the data in a base64 `data:` URI (little-endian, as glTF requires):

- `cube.gltf`: side 2 centred at the origin; 6 faces, 24 vertices, 36 indices.
- `pyramid.gltf`: square base 2x2 at y = -1, apex (0, 1, 0); the base and 4 sides, 16 vertices, 18 indices.

Both are flat-shaded (each face has its own vertices carrying the face's normal) and wind counter-clockwise seen
from outside, glTF's convention; the script asserts both. They were made for this project from those numbers.

`apps/basics3d/models/regenerate.sh` converts both with `tools/assetc.py mesh` into a temporary folder and writes
`apps/basics3d/source/models.h` (`cube_pmsh`, `pyramid_pmsh`) with `tools/assetc.py header`. The `.gltf` files and
`models.h` are committed; after changing the script run both:

```
python3 apps/basics3d/models/make-models.py
bash apps/basics3d/models/regenerate.sh
```

At start the app opens each mesh with `asset_mesh_open` and copies its vertices and then its indices into one
128-byte aligned `rsxMemalign` block per mesh (the `.pmsh` data is only 16-byte aligned). Vertices are 32 bytes:
position (attribute 0, `GCM_VERTEX_ATTRIB_POS`, 3 floats at offset 0) and normal (attribute 2,
`GCM_VERTEX_ATTRIB_NORMAL`, 3 floats at offset 12); the UV is not used. **Byte order:** `.pmsh` floats and `uint16`
indices are big-endian, the PPU's and the RSX's order, so they are copied unchanged.

## Checking a screenshot

Agents run the program without a screen with `bash tools/rpcs3-run.sh apps/basics3d/basics3d.self 20`: it ends
`rpcs3: timeout` with frame lines in the TTY. The Null renderer draws nothing, so the picture needs RPCS3 with a
screen.

In RPCS3, install `basics3d.pkg` (File > Install Packages) and start "3D Basics" from the game list, with the
resolution scale at 100% so the frame is saved 1:1, and take a screenshot while it runs (F12 in the game window).
RPCS3 saves a PNG at the game's resolution, on the Mac in
`~/Library/Application Support/rpcs3/screenshots/HBKR00015/`; its log names the file. Then:

```
python3 tools/basics3d-reference.py check <screenshot.png>
```

`tools/basics3d-reference.py` (standard library) builds the same matrices with its own code, reads the meshes from
`apps/basics3d/models/*.gltf` with its own small glTF reader, and rasterises every triangle at pixel centres with a
z-buffer (NDC z, interpolated linearly in screen space; the nearer wins, ties keep the first drawn). `check` renders
at the screenshot's size, so the aspect ratio follows it. **Samples:** on a grid every 16 pixels starting at (8, 8),
a pixel is a sample when all pixels within 3 of it (a 7x7 square) belong to the same face or are all background, so
rasterisation rules and depth precision at edges do not matter; 3502 samples at 1280x720. A sample passes when R, G
and B are each within 24 of the face's lit colour (or the background). It prints `FAIL ...` for at most the first 20
failures, then `basics3d-reference: N passed, M failed`, and exits 0 only when M is 0; 2 for a file it cannot read
(anything but an 8-bit RGB or RGBA, non-interlaced PNG) or one smaller than 320x240.

`make [--no-depth | --cube-over] <out.png> [<w> <h>]` writes the reference (default 1280x720). `make` asserts that
the pyramid wins over a cube face behind it at 20 or more samples at 1280x720 and 5 or more at 720x480 (47 and 19
now), and that every face covering 400 pixels or more has a sample. `--no-depth` (no z-buffer: the cube over the
pyramid) and `--cube-over` (depth cleared between the meshes) are test-only images that must fail `check`.

## Checklist

For the owner. The main session may run checks 1 to 4 on the owner's Mac (RPCS3 with firmware is installed there)
and show the owner the screenshot. Results go into the ticket's report.

The package is made with `bash tools/package.sh basics3d` ([toolchain.md](toolchain.md), "Packages for the owner").

1. **Picture:** install `basics3d.pkg`, start "3D Basics" from the game list. Expected: the reference image above,
   an orange cube and a blue pyramid in front of its right side, lit from the upper right, on dark blue.
2. **Screenshot check:** F12, then `python3 tools/basics3d-reference.py check <screenshot.png>`. Report: its last
   line.
3. **Exit:** START. Expected: back to the game list.
4. **TTY:** the last line is `basics3d: done after <n> frames`.
5. **Real PS3 (only if it runs HEN; otherwise "skipped: no HEN"):** install the package from USB (as in
   [hello-ps3.md](hello-ps3.md)), compare the TV picture with the reference, exit with START.
