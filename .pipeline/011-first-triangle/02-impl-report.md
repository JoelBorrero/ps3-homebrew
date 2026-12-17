---
status: done
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `apps/triangle/`: `Makefile`, `source/main.c`, `source/video.c`, `source/video.h`, `shaders/triangle.vcg`,
      `shaders/triangle.fcg`. `make` builds `triangle.self` and compiles both shaders with `cgcomp` (log shows
      `triangle.vcg`, `triangle.fcg`, `triangle.vpo`, `triangle.fpo`); `make pkg` builds `triangle.pkg` and
      `triangle.gnpdrm.pkg` (First Triangle, `HBKR00011`); `make clean` removes `build/` and every output.
      `TRIANGLE_DIR` taken before `ppu_rules`; absolute `SOURCES`, `SHADERS`, `INCLUDES`; `TRIANGLE_TEST_FRAMES`;
      `-O2 -Wall -Wextra -Werror`; shader objects first in `OFILES`; `$(OFILES_SOURCES) : $(HFILES)` with
      `%_vpo.h: %.vpo.o` / `%_fpo.h: %.fpo.o` rules, so `make -j4` built cleanly; the headers are included after
      `<ppu-types.h>`.
- [x] Start: Hello PS3's RSX setup; ucode from `triangle_vpo` / `triangle_fpo`; fragment ucode copied to
      `rsxMemalign(64, ...)`; 3 vertices (`{float pos[3]; float color[4];}`, 28 bytes) written once to
      `rsxMemalign(128, ...)`. Every setup failure prints `triangle: error <what>` and calls `sysProcessExit(1)`.
- [x] Each frame: render target, full-screen scissor, viewport (`scale {W/2, -H/2, 0.5, 0}`,
      `offset {W/2, H/2, 0.5, 0}`, min 0 max 1) and viewport clip 0 to 7; colour mask RGBA; smooth shading; cull
      face, depth test, depth write, blend, alpha test, stencil test disabled explicitly; colour-only clear to
      `0xff102040`; `GCM_VERTEX_ATTRIB_POS` (3 F32) and `GCM_VERTEX_ATTRIB_COLOR0` (4 F32), stride 28, RSX location;
      `rsxLoadVertexProgram`, `rsxLoadFragmentProgramLocation(..., GCM_LOCATION_RSX)`;
      `rsxDrawVertexArray(GCM_TYPE_TRIANGLES, 0, 3)`; flip as Hello PS3.
- [x] TTY and exit as Hello PS3 (`triangle: start`, `frame <n>` every 60, `done after <n> frames`; START on 7 pads
      or Quit; finish, unregister, `ioPadEnd`, flush, `sysProcessExit(0)`). Byte-order comments in `main.c`.
- [x] `tests/ps3-emulator/triangle_frames/Makefile` and `triangle_frames.expected`; lane ends 3 passed.
- [x] `tools/triangle-reference.py` (`make`, `check`; 9 samples; edge-distance assertion at every size; RGB only;
      tolerance 24; PNG colour types 2 and 6, depth 8, filters 0 to 4; exit 2 with a reason otherwise).
- [x] `docs/images/triangle-reference.png` (1280x720, from `make`).
- [x] `docs/first-triangle.md` with the five headings, the image and the checklist.
- [x] `docs/third-party.md`: PSL1GHT row names `apps/triangle` (ticket 011 added to the row).
- [x] No personal data, email addresses, binaries or build output; only files in scope changed (checks 6, 7).

## Deviations from plan (and why)
- `video_init` also checks `rsxInit`'s return value (Hello PS3 does not); it fits "any setup failure prints
  `triangle: error <what>`".
- Shader-related state and drawing live in `main.c`; `video.c` exposes `video_context()` and sets the per-frame
  draw state in `video_begin_frame()`. The plan does not fix the split between the two files.
- Inside-near-corner sample points use barycentric weights 0.7 / 0.15 / 0.15: `(0.5, 0.38)`, `(0.335, 0.71)`,
  `(0.665, 0.71)`. Background points `(0.05|0.95, 0.05|0.95)`, below `(0.5, 0.9)`, centroid `(0.5, 0.6)`.

## Lanes run
All in the lanes container on the owner's Mac (`docker run --rm -v ps3dev-opt:/opt -v "$PWD":/src -w /src
ps3-homebrew-lanes bash -c '... source tools/ps3dev-env.sh; <command>'`).
- host: `bash tools/host-lane.sh` - `host lane: 1 passed, 0 failed`
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` - `PASS hello_frames`, `PASS lane_selftest`,
  `PASS triangle_frames`, `ps3-emulator lane: 3 passed, 0 failed`
- normal build: `bash tools/rpcs3-run.sh apps/triangle/triangle.self 20` - frame lines up to `triangle: frame 660`,
  then `rpcs3: timeout`; no `triangle: error`
- checks: `PRIVATE_WORDS=<list> bash .pipeline/011-first-triangle/checks.sh` - `ALL CHECKS PASSED`
- real-ps3: the owner (checklist below)

## Known gaps / doubts
- No pixel has been checked on a renderer yet: the agents' RPCS3 uses the Null renderer. The picture (orientation,
  colours, attribute 3 for `COLOR`) is untested until owner's checks 1 and 2.
- The doc says RPCS3 saves screenshots (F12 by default) under `~/Library/Application Support/rpcs3/screenshots`;
  this is from RPCS3's usual layout and was not verified on the Mac.
- The committed PNG was written on the Mac's Python; its bytes may differ from a Linux `zlib` build, but the decoded
  pixels are identical (check 2 compares decoded pixels).

## Owner's checklist and results
1. **Picture in RPCS3 on the Mac:** install `triangle.pkg` (File > Install Packages) and start "First Triangle" from
   the game list. Expected: the reference image, a triangle with red top, green bottom-left and blue bottom-right
   corners, blended smoothly, on dark blue. Report: matches or not.
   Result: passed, checked by the main session on the owner's Mac (RPCS3 0.0.44-20772-5a561078, firmware 4.93,
   Vulkan). The Mac's screen was locked, so the picture was read back instead of photographed: a probe copy of the
   app (outside the repo) printed every 4th pixel of frame 120 to the TTY, with RPCS3's "Write Color Buffers" on.
   The 320x180 image shows the triangle upright, red top, green bottom-left, blue bottom-right, smoothly blended, on
   dark blue, as in the reference. Then, with the screen unlocked: `triangle.pkg` installed (File > Install
   Packages: "First Triangle (HBKR00011, HDD Game, v.01.00)") and "First Triangle" started from the game list with
   the owner's normal settings; the window showed the same picture.
   Log or screenshot: the frame image was shown to the owner in the chat (not committed).
2. **Screenshot check:** take an RPCS3 screenshot while it runs (Utilities, or the screenshot key), then run
   `python3 tools/triangle-reference.py check <screenshot.png>`. Report: its last line.
   Result: passed on the read-back frame: `triangle-reference: 9 passed, 0 failed`; every sample within 2 of the
   expected value. Then on RPCS3's own screenshot (F12, 1280x720, saved to
   `screenshots/HBKR00011/`): `triangle-reference: 9 passed, 0 failed`, every sample exactly the expected value.
   Log or screenshot: both images shown to the owner in the chat (not committed).
3. **Exit:** press START (or the key mapped to Start). Expected: back to the game list. Report: ended or not.
   Result: passed. Return (Start on RPCS3's default keyboard pad) ended the program and RPCS3 went back to its game
   list.
   Log or screenshot:
4. **TTY:** the last line of `~/Library/Caches/rpcs3/TTY.log`. Expected: `triangle: done after <n> frames`.
   Result: passed. `triangle: done after 789 frames`, after `triangle: start` and frame lines every 60 frames.
   Log or screenshot:
5. **Real PS3 (only if it runs HEN; otherwise "skipped: no HEN"):** install the package from USB, start it, compare
   the TV picture with the reference, exit with START and with PS button > Quit Game.
   Result: skipped, not tested (HEN on the target PS3 is still an open question).
   Log or screenshot:
