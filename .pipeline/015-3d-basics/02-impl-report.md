---
status: ready-for-review
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `engine/src/mat4.c`, `engine/include/engine/mat4.h` (row-major `m[r * 4 + c]`, column vectors; identity, mul,
      translate, rotate_x, rotate_y, perspective (OpenGL), look_at (right-handed), mul_vec4; only `<math.h>` and
      `engine/mat4.h` included; no `M_PI`), `tests/host/mat4_test.c` (hand-worked values at 1e-5, look_at maps the
      eye to the origin and the target onto -z, perspective maps near/far to NDC z -1/+1). Host lane
      `host lane: 4 passed, 0 failed`. [1, 3]
- [x] `tools/host-lane.sh` links `-lm` after the sources; its header says so. [3]
- [x] `apps/basics3d/models/make-models.py`, `regenerate.sh`, `cube.gltf` (24 vertices, 36 indices),
      `pyramid.gltf` (16, 18), `apps/basics3d/source/models.h` (`cube_pmsh`, `pyramid_pmsh`). Flat-shaded, CCW from
      outside (the script asserts winding against normal and normal outwards). Both regenerate to the same bytes;
      `regenerate.sh` writes the `.pmsh` files to a `mktemp -d` folder only. [2]
- [x] `apps/basics3d/`: `Makefile` (from `apps/sprites/Makefile`; `TITLE := 3D Basics`, `APPID := HBKR00015`,
      `CONTENTID := UP0001-HBKR00015_00-0000000000000000`, `-O2 -Wall -Wextra -Werror`, `BASICS3D_TEST_FRAMES`),
      `source/main.c`, `source/scene.c`, `source/scene.h`, `shaders/basics3d.vcg`, `shaders/basics3d.fcg`. `make`
      builds `basics3d.self` with both shaders, `make pkg` both packages. Decisions 1, 4, 5, 6. [4]
- [x] `engine/ps3/video.c` and `video.h`: `video_clear_depth()` (full-screen scissor, depth write on and left on,
      `rsxSetClearDepthStencil(context, 0xffffff00)`, `rsxClearSurface(context, GCM_CLEAR_Z | GCM_CLEAR_S)`). [4]
- [x] `tests/ps3-emulator/basics3d_frames/Makefile` (`BASICS3D_TEST_FRAMES := 300`) and
      `basics3d_frames.expected`; emulator lane `ps3-emulator lane: 5 passed, 0 failed`. [3]
- [x] `tools/basics3d-reference.py` (`make [--no-depth | --cube-over] <out.png> [<w> <h>]`, `check <png>`) and
      `docs/images/basics3d-reference.png` (1280x720). `check` on the reference: 3502 passed, 0 failed; at
      960x1080: 3855 passed, 0 failed; `--no-depth`: 233 failed; `--cube-over`: 47 failed. Overlap samples where
      the pyramid wins over the cube: 47 at 1280x720, 19 at 720x480. [2]
- [x] `docs/basics3d.md` (Build, What it shows (with the image), Matrices and conventions, Depth, Models, Checking a
      screenshot, Checklist); `docs/third-party.md` PSL1GHT row names 015 (`rsxtest`'s depth, matrix and
      indexed-draw calls; nothing copied). [5]
- [x] No personal data, binaries other than the reference PNGs, or build output; only files in scope changed. [6, 7]

## Deviations from plan (and why)
- **Pyramid translation changed from (0.9, -0.2, 0.6) to (0.6, -0.2, 0.6)** (the cube's is unchanged), as decision
  4 allows. With the planned translations the pyramid covered the cube at only 7 samples at 1280x720 (need 20) and 2
  at 720x480 (need 5). Candidates tried (overlap at 1280x720 / 720x480): pyramid x 0.7: 32 / 12; cube x -0.5: 23 / 9;
  pyramid x 0.6: 47 / 19 (chosen: one number changed, a clear margin over both limits); pyramid x 0.5: 61 / 24. The
  value is the same in `apps/basics3d/source/scene.c`, `tools/basics3d-reference.py` and `docs/basics3d.md`.
- `engine/ps3/video.c`: besides the new function, the comment in `video_begin_frame` that said "nothing ever clears
  the depth buffer" was reworded (it became false). No code in the module changed other than the new function.
- The vertex shader turns the normal with `mul(model, float4(normal, 0)).xyz` instead of a `float3x3` cast of
  `model`: the same `mat3(model) * normal` (w 0 drops the translation), and avoids relying on cgcomp's matrix cast.

## Lanes run
All in the lanes container (`docker run --rm --platform linux/amd64 -v ps3dev-opt:/opt -v <scratch>:/scratch -v
"$PWD":/src -w /src ps3-homebrew-lanes bash -c '...; source tools/ps3dev-env.sh; <command>'`).
- host: `bash tools/host-lane.sh` - `host lane: 4 passed, 0 failed` (asset_test, mat4_test, segments_test,
  sprite_test).
- big-endian (regression): `bash tools/big-endian-lane.sh` - `big-endian lane: 3 passed, 0 failed`.
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` - `ps3-emulator lane: 5 passed, 0 failed` (basics3d_frames,
  hello_frames, lane_selftest, sprites_frames, triangle_frames).
- Normal build run: `make -C apps/basics3d && make -C apps/basics3d pkg && bash tools/rpcs3-run.sh
  apps/basics3d/basics3d.self 20` - TTY `basics3d: start`, `basics3d: frame 60` ... `frame 540`, no error;
  `rpcs3: timeout`.
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/015-3d-basics/checks.sh` - `ALL CHECKS PASSED` (exit 0)
- real-ps3: owner (below).

## Known gaps / doubts
- The picture itself is not seen by any agent: the container's RPCS3 uses the Null renderer. The scene was reasoned
  through (row-major upload for `mul(M, v)`, as `rsxtest` uploads its transposed column-major matrices; GL-style
  depth range from the existing viewport; `GCM_LESS` with the clear at 0xffffff) and the reference agrees with
  `mat4.c` by construction, but the first real comparison is the owner's screenshot check.
- RPCS3's log shows `RSX: FIFO error: possible desync event (last cmd = 0x0)` once or twice in a 12-second Null
  renderer run. Sprites and Text (012, unchanged) logs the same line in the same setup, so it is not new with 015.
- The `--cube-over` image fails 47 samples, equal to the overlap count: exactly the samples where the depth test
  between the objects matters.

## Owner's checklist and results
1. **Picture:** install `basics3d.pkg`, start "3D Basics" from the game list. Expected: the reference image, an
   orange cube and a blue pyramid in front of its right side, lit from the upper right, on dark blue.
   Result: OK, run by the main session in RPCS3 (Vulkan, firmware 4.93) on the owner's Mac: orange cube, blue pyramid in front of its right side, lit from the upper right, on dark blue; about 55 fps.
   Log or screenshot: RPCS3 screenshot `HBKR00015_screenshot_2026_12_17_08_58_16.png` (kept outside the repo).
2. **Screenshot check:** F12, then `python3 tools/basics3d-reference.py check <screenshot.png>`: its last line.
   Result: OK.
   Log or screenshot: `basics3d-reference: 3502 passed, 0 failed`.
3. **Exit:** START, back to the game list.
   Result: OK: START returned to the game list.
   Log or screenshot: game list shown after START.
4. **TTY:** last line `basics3d: done after <n> frames`.
   Result: OK.
   Log or screenshot: `basics3d: done after 13786 frames`, no error line.
5. **Real PS3 (only with HEN; otherwise "skipped: no HEN").**
   Result: skipped: no HEN.
   Log or screenshot: none.
