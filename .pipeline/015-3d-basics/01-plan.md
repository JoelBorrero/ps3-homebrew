---
status: approved
ticket: 015
base_sha: e40cc59
lanes: host, ps3-emulator, real-ps3
round: 1
---
# 015: 3D basics

## Goal
The first 3D picture: two lit models, a cube and a pyramid made for this project, drawn through the RSX with a
perspective camera and a depth buffer, from meshes converted by 014's `tools/assetc.py`. The pyramid stands in front
of part of the cube and is drawn first, so only the depth test keeps the cube from covering it. A host script renders
the same scene in software and checks an RPCS3 screenshot against it.

## Found while planning (verified in this session)
- **`rsxtest`** (PSL1GHT, MIT) draws indexed meshes in 3D: `rsxSetDepthTestEnable(GCM_TRUE)`,
  `rsxSetDepthFunc(GCM_LESS)`, `rsxSetDepthWriteEnable(1)`, `rsxSetFrontFace(GCM_FRONTFACE_CCW)` (no culling);
  per frame `rsxSetClearDepthStencil(context, 0xffffff00)` and `rsxClearSurface(... | GCM_CLEAR_S | GCM_CLEAR_Z)`,
  `rsxSetZMinMaxControl(context, GCM_FALSE, GCM_TRUE, GCM_FALSE)`; matrices go to Cg as
  `rsxSetVertexProgramParameter(context, vpo, param, (float *)&M)` after `transpose()` of a column-major vectormath
  matrix, i.e. **row-major, 16 floats, row by row**, for `mul(M, v)` in Cg; the draw is
  `rsxDrawIndexArray(context, GCM_TYPE_TRIANGLES, offset, count, GCM_INDEX_TYPE_16B, GCM_LOCATION_RSX)`.
- The SDK has `GCM_VERTEX_ATTRIB_NORMAL` (2), `GCM_INDEX_TYPE_16B`, `GCM_LESS`, `GCM_CLEAR_Z`, `GCM_CLEAR_S`.
- `engine/ps3/video.c` already allocates and binds a `Z24S8` depth buffer, but nothing clears it, and
  `video_begin_frame` turns depth test and write off (an app turns on what it uses after that call, as 012 does for
  blending).
- The viewport is GL-style: clip z in -w..w maps to depth 0..1 (scale 0.5, offset 0.5); clip y up is screen y down.
- `tools/host-lane.sh` does not link `-lm`, which `sinf`, `cosf` and `tanf` need on glibc.
- `.pmsh` (014) gives 32-byte vertices (position, normal, UV), big-endian `uint16` indices and a 16-byte aligned data
  offset only; the data must be copied into `rsxMemalign` memory.

## Decisions (planner)
1. **A new app, `apps/basics3d`** ("3D Basics", `HBKR00015`), built like `apps/sprites` (test build by
   `BASICS3D_TEST_FRAMES`), TTY `basics3d: start`, `basics3d: frame <n>` every 60 frames,
   `basics3d: done after <n> frames`, exit on START or Quit, errors `basics3d: error <what>` and `sysProcessExit(1)`.
2. **`engine/src/mat4.c`, `engine/include/engine/mat4.h`** (portable C11, `<math.h>` allowed): `typedef struct {
   float m[16]; } mat4;` row-major (`m[r * 4 + c]`), for column vectors (`v' = M v`). Functions: `mat4_identity`,
   `mat4_mul(a, b)` (a then applied after b: `a * b`), `mat4_translate(x, y, z)`, `mat4_rotate_x(rad)`,
   `mat4_rotate_y(rad)`, `mat4_perspective(fovy_rad, aspect, near, far)` (OpenGL convention: clip z -w..w),
   `mat4_look_at(eye, target, up)` (right-handed, camera looks along -z), `mat4_mul_vec4(m, v, out)`. All return by
   value except `mat4_mul_vec4`; angles and scalars are `float`, points `const float[3]`, `v` and `out` `float[4]`.
   No `M_PI` (hidden under `-std=c11`): any constant is spelled out in the file. `tests/host/mat4_test.c` checks each against hand-worked values (tolerance 1e-5),
   that `look_at` maps the eye to the origin and the target onto -z, and that `perspective` maps points at `near`
   and `far` on the axis to NDC z -1 and +1.
3. **Models made for this project**, by `apps/basics3d/models/make-models.py` (standard library, same bytes every
   run), written as `.gltf` with a `data:` buffer, flat-shaded (each face has its own 3 or 4 vertices sharing the
   face's normal):
   - `cube.gltf`: side 2 centred at the origin; 6 faces, 24 vertices, 36 indices.
   - `pyramid.gltf`: square base 2x2 at y = -1, apex (0, 1, 0); the base and 4 sides; 16 vertices, 18 indices.
   Faces wind counter-clockwise seen from outside (glTF's convention). `apps/basics3d/models/regenerate.sh` converts
   both with `tools/assetc.py mesh` and writes `apps/basics3d/source/models.h` with `tools/assetc.py header`
   (`cube_pmsh`, `pyramid_pmsh`). The `.gltf` files and `models.h` are committed; a check regenerates both.
4. **The scene** (world space, right-handed, y up):
   - Camera: eye (0, 1.6, 5), target (0, 0, 0), up (0, 1, 0); `perspective(50 degrees, W / H, 1, 20)`.
   - Cube: model = `translate(-0.7, 0, -0.8) * rotate_y(35 deg) * rotate_x(20 deg)`, base colour (0.90, 0.45, 0.20).
   - Pyramid: model = `translate(0.9, -0.2, 0.6) * rotate_y(-25 deg)`, base colour (0.30, 0.60, 0.95).
   - Light: direction to the light `L = normalize(0.4, 0.9, 0.6)`; colour = base * (0.2 + 0.8 * max(0, dot(N, L)))
     with N the world normal (`mat3(model) * normal`: rotations and translation only, so no inverse-transpose).
   - Background `0xff102040`. Drawing order: pyramid, then cube. Culling stays off.
   The pyramid must cover part of the cube with at least 20 samples (decision 8) inside that overlap at 1280x720, and
   at least 5 at 720x480; if not, the implementer changes only the two translations (and records them) until it does.
5. **Shaders, written for this project:** `basics3d.vcg` inputs `float3 position : POSITION`, `float3 normal :
   NORMAL`; uniforms `float4x4 mvp`, `float4x4 model`, `float4 color`, `float4 light` (xyz = L); computes the
   lighting per vertex as decision 4 and outputs `mul(mvp, float4(position, 1))` as `POSITION` and the lit colour
   (alpha 1) as `COLOR`. `basics3d.fcg` outputs its `COLOR` input. Matrices are uploaded row-major (decision 2's
   `m`, as is) with `rsxSetVertexProgramParameter`. As every face is flat, each face's colour is constant, so
   perspective-correct interpolation cannot change it.
6. **RSX:** at start each mesh is opened with `asset_mesh_open` from `models.h`, and its vertices and indices are
   copied into 128-byte aligned `rsxMemalign` memory (one block per mesh). Before each mesh's draw its attributes are
   bound again to that mesh's block (binding once draws the cube with the pyramid's vertices). Bindings: `GCM_VERTEX_ATTRIB_POS` (3
   `F32`, offset 0) and `GCM_VERTEX_ATTRIB_NORMAL` (3 `F32`, offset 12), stride 32. Each frame: `video_begin_frame`,
   `video_clear_screen(0xff102040)`, the new `video_clear_depth()`, then depth test on, `GCM_LESS`, depth write on,
   `rsxSetZMinMaxControl(context, GCM_FALSE, GCM_TRUE, GCM_FALSE)`; programs; per mesh the four uniforms and
   `rsxDrawIndexArray(..., GCM_TYPE_TRIANGLES, offset, index_count, GCM_INDEX_TYPE_16B, GCM_LOCATION_RSX)`;
   `video_flip`. The scene is static (the screenshot must not depend on time).
7. **`engine/ps3/video.c`**: add `void video_clear_depth(void)`: depth write on (`rsxSetDepthWriteEnable(context,
   GCM_TRUE)`, as rsxtest clears with it on), `rsxSetClearDepthStencil(context, 0xffffff00)` and
   `rsxClearSurface(context, GCM_CLEAR_Z | GCM_CLEAR_S)` over the whole screen; the comment says depth write is left on. Nothing else in the module changes.
8. **Reference, `tools/basics3d-reference.py`** (standard library), `make [--no-depth | --cube-over] <out.png> [<w>
   <h>]` and `check <png>`:
   builds the same matrices in Python (its own code, following decision 2's formulas), reads the meshes from
   `apps/basics3d/models/*.gltf` with its own small glTF reader, projects and rasterises every triangle at pixel
   centres with a z-buffer (NDC z, interpolated linearly in screen space; nearest wins), and colours each pixel by its
   face's lit colour (decision 4, rounded to 0..255) or the background. Samples: on a grid every 16 pixels starting
   at (8, 8), a pixel is a sample when all pixels within 3 of it (a 7x7 square) belong to the same face or are all
   background. `make` also asserts the overlap of decision 4 (samples where the pyramid's face wins over a cube face
   behind it) and that each face covering at least 400 pixels has at least one sample. Test-only images for the checks:
   `--no-depth` draws pyramid then cube with no z-buffer at all; `--cube-over` uses a z-buffer inside each object but
   paints the cube over the pyramid wherever they overlap (what an app that cleared depth between meshes would show).
   Both must fail `check`. `check` renders at the screenshot's size, compares R, G, B within 24 at every sample, prints `FAIL ...`
   for at most 20, then `basics3d-reference: N passed, M failed`; exit 0 only when M is 0, 2 on an unreadable PNG or
   one smaller than 320x240.
9. **`tools/host-lane.sh`** links `-lm` (after the sources), and its header says so.

## Non-goals
- No textures on the models, no animation, camera control, culling, MSAA, shadows or per-pixel lighting; no frame-time
  counter (012 has one); no scene format.
- No change to Hello PS3, First Triangle or Sprites and Text beyond the shared module's new function.

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`.
- [ ] `engine/src/mat4.c`, `engine/include/engine/mat4.h`, `tests/host/mat4_test.c` as decision 2; host lane
      `host lane: 4 passed, 0 failed`. [1, 3]
- [ ] `tools/host-lane.sh` links `-lm`. [3]
- [ ] `apps/basics3d/models/make-models.py`, `regenerate.sh`, `cube.gltf`, `pyramid.gltf` and
      `apps/basics3d/source/models.h` as decision 3; both regenerate to the same bytes. [2]
- [ ] `apps/basics3d/`: `Makefile`, `source/main.c`, `source/scene.c`, `source/scene.h`, `source/models.h`,
      `shaders/basics3d.vcg`, `shaders/basics3d.fcg`; `make` builds `basics3d.self` with both shaders compiled;
      `make pkg` builds `basics3d.pkg` and `basics3d.gnpdrm.pkg` with `TITLE := 3D Basics`, `APPID := HBKR00015`,
      `CONTENTID := UP0001-HBKR00015_00-0000000000000000`; `-O2 -Wall -Wextra -Werror`. Decisions 1, 4, 5, 6. [4]
- [ ] `engine/ps3/video.c` and `video.h` gain `video_clear_depth` (decision 7). [4]
- [ ] `tests/ps3-emulator/basics3d_frames/Makefile` (exports `BASICS3D_TEST_FRAMES := 300`) and
      `basics3d_frames.expected` (`basics3d: start`, 5 frame lines, `basics3d: done after 300 frames`); emulator lane
      `ps3-emulator lane: 5 passed, 0 failed`. [3]
- [ ] `tools/basics3d-reference.py` and `docs/images/basics3d-reference.png` (1280x720) as decision 8. [2]
- [ ] `docs/basics3d.md`: build, what it shows (with the image), matrices and conventions, depth, models, checking a
      screenshot, checklist; `docs/third-party.md` PSL1GHT row adds 015 (`rsxtest`'s depth, matrix and indexed-draw
      calls; nothing copied). [5]
- [ ] No personal data, binaries other than the reference PNGs and 014's test inputs, or build output; only files in
      scope changed. [6, 7]

## Files in scope
- New: `engine/src/mat4.c`, `engine/include/engine/mat4.h`, `tests/host/mat4_test.c`, `apps/basics3d/Makefile`,
  `apps/basics3d/source/main.c`, `apps/basics3d/source/scene.c`, `apps/basics3d/source/scene.h`,
  `apps/basics3d/source/models.h`, `apps/basics3d/shaders/basics3d.vcg`, `apps/basics3d/shaders/basics3d.fcg`,
  `apps/basics3d/models/make-models.py`, `apps/basics3d/models/regenerate.sh`, `apps/basics3d/models/cube.gltf`,
  `apps/basics3d/models/pyramid.gltf`, `tests/ps3-emulator/basics3d_frames/Makefile`,
  `tests/ps3-emulator/basics3d_frames.expected`, `tools/basics3d-reference.py`, `docs/images/basics3d-reference.png`,
  `docs/basics3d.md`
- Changed: `engine/ps3/video.c`, `engine/ps3/video.h`, `tools/host-lane.sh`, `docs/third-party.md`
- `.pipeline/015-3d-basics/02-impl-report.md`

## Steps
1. `mat4` and its host test (with `-lm` in the host lane).
2. The models, `regenerate.sh`, `models.h`.
3. `tools/basics3d-reference.py` and the reference image (adjust translations only if the overlap fails).
4. `video_clear_depth`, `apps/basics3d`, its emulator test, a normal-build run with `tools/rpcs3-run.sh ... 20`.
5. Docs; `checks.sh` until `ALL CHECKS PASSED`; `make clean` in every app; the report.

## Edge cases
- Matrix layout: row-major upload for Cg's `mul(M, v)`; a transposed upload gives a visibly wrong picture that
  `check` fails. The fix is in the upload or the math, never in `check`.
- Byte order: vertices and indices come from `.pmsh` in the PS3's order and are copied unchanged.
- Depth: cleared every frame; the near object drawn first must stay in front.
- Resolution: the aspect ratio follows W / H, and `check` renders at the screenshot's size.
- Samples stay 3 pixels from every edge, so rasterisation rules and depth precision at edges do not matter.

## Lanes and checks
`lanes: host, ps3-emulator, real-ps3`. Agents run lanes and `checks.sh` in the lanes container (`docker run --rm
--platform linux/amd64 -v ps3dev-opt:/opt -v "$PWD":/src -w /src ps3-homebrew-lanes bash -c '<command>'`), with
`PRIVATE_WORDS` set; the implementer and the adversary both get `ALL CHECKS PASSED`. Its checks:
1. New files exist; Python compiles.
2. Models and `models.h` regenerate to the same bytes; `make` writes the committed reference pixels twice; `check`
   passes on it and on one made at 960x1080 with at least 100 samples each; fails on an all-background image, on one
   with red and blue swapped, and on the reference with the cube's and pyramid's draw order reversed without depth
   (`make --no-depth`) and on the `make --cube-over` image with at least 20 FAIL-counted samples; exits 2 on a
   non-PNG.
3. Lanes: host `4 passed`, big-endian `3 passed` (regression only), emulator `5 passed`, with `basics3d_frames` as planned and the older tests passing.
4. The app builds (normal and package) in a copy with both shaders; the normal build runs until the timeout with
   `basics3d: start` and `basics3d: frame 60` and no error; the source uses the calls of decisions 5 to 7.
5. Docs headings and the PSL1GHT row.
6. No personal data, email addresses, binaries or build output beyond those allowed.
7. Only files in scope changed since `base_sha` (this folder excluded).

## Checks for the owner
The main session may run 1 to 4 on the owner's Mac.
1. **Picture:** install `basics3d.pkg`, start "3D Basics" from the game list. Expected: the reference image, an orange
   cube and a blue pyramid in front of its right side, lit from the upper right, on dark blue.
2. **Screenshot check:** F12, then `python3 tools/basics3d-reference.py check <screenshot.png>`: its last line.
3. **Exit:** START, back to the game list.
4. **TTY:** last line `basics3d: done after <n> frames`.
5. **Real PS3 (only with HEN; otherwise "skipped: no HEN").**

## Plan review triage
The review (`00-plan-review.md`) gave PLAN_CHANGES: 1 major, 4 minor, 5 nits. All accepted and folded in; approved by
the main session, as the owner asked.
- Major: the depth proof now needs at least 20 overlap samples where the pyramid wins, and a `--cube-over` image
  (depth inside each object, none between them) must fail `check` with at least 20 failed samples.
- Minors: `video_clear_depth` turns depth write on before clearing; the `.pmsh` leak check lists untracked files one
  by one; attributes are bound again per mesh; no `M_PI`.
- Nits: the `-lm` check looks at the compile line, not a comment; `make`'s usage names both flags; the face-sample
  rule applies to faces of 400 pixels or more; `mat4` argument types given; the big-endian lane runs as a regression.
