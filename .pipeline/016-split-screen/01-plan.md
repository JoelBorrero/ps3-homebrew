---
status: approved
ticket: 016
base_sha: a3552ec
lanes: host, big-endian, ps3-emulator
round: 1
---
# 016: Split-screen

## Goal
The engine draws 1 to 4 viewports at 720p, each with its own camera, as a 4-player kart race will need. A new app,
Split-Screen, shows a test scene from up to four cameras with an on-screen frame-time counter; its picture is
checked against a software reference, and its frame time is recorded in RPCS3. On a real PS3, 4 viewports should
hold 30 fps by that counter (the owner's check, waiting for HEN like 010 to 015).

## Found while planning (verified in this session)
- `engine/ps3/video.c` sets the whole screen as scissor, viewport and viewport clip in `video_begin_frame`;
  `video_clear_rect` clears one rectangle and restores the full-screen scissor. There is no per-viewport call.
- 3D Basics (`apps/basics3d`) has one camera built in `scene.c` with `mat4_perspective` and `mat4_look_at`, the
  meshes in `source/models.h` (cube and pyramid, from `tools/assetc.py`), lit flat-shaded shaders, and
  `tools/basics3d-reference.py`, a software renderer and screenshot checker with test-only failing images.
- Sprites and Text (`apps/sprites`) draws text with `engine/sprite.c` (`text_layout`, the 8x8 font atlas) and its own
  `sprite.vcg`/`sprite.fcg`, and measures frame time with `__gettime` (TTY only).

## Decisions (planner)
1. **Layout in portable engine code.** New `engine/src/viewport.c` and `engine/include/engine/viewport.h`:
   `int viewport_layout(int count, int32_t screen_w, int32_t screen_h, int32_t gap, viewport_rect out[4])` fills
   `count` rectangles `{x, y, w, h}` (pixels, origin top-left, y down) and returns `count`, or -1 for a count outside
   1 to 4, a gap below 0, or a screen too small. Layouts: 1 = the whole screen; 2 = top and bottom halves; 3 and 4 =
   quadrants, player 1 top-left, 2 top-right, 3 bottom-left, 4 bottom-right (with 3 players the bottom-right quadrant
   stays empty). Rectangles are separated by `gap` pixels (the divider) and together with the dividers tile the
   screen exactly, also for odd sizes (the extra pixel goes to the right or bottom rectangle). `viewport_aspect(rect)`
   gives `w / h` for the projection. `tests/host/viewport_test.c` checks every count at 1280x720, 960x1080, 720x480 and
   an odd size: no overlap, full coverage with the gaps, the rules above, and -1 cases. Portable C11, no PS3 headers.
2. **Per-viewport drawing on the PS3.** `engine/ps3/video.c` gains `video_set_viewport(x, y, w, h)` (y counted down
   from the top of the screen, as `video_clear_rect` does), which sets only the viewport and the scissor:
   `rsxSetViewport(context, x, y, w, h, 0.0f, 1.0f, {w/2, -h/2, 0.5, 0}, {x + w/2, y + h/2, 0.5, 0})` and
   `rsxSetScissor(context, x, y, w, h)`. It never calls `rsxSetViewportClip`: PSL1GHT's version takes no x or y and
   always clips to `[0, w-1] x [0, h-1]`, so a clip per rectangle would hide players 2 to 4 on hardware (the plan
   review read this from `librsx.a`); the clips stay full-screen as `video_begin_frame` sets them. PSL1GHT's header
   recipe for a flipped viewport (`y = H - Y - h`) would swap top and bottom here and is not used.
   `video_reset_viewport()` restores exactly what `video_begin_frame` sets today. Depth is cleared once per frame for the whole screen; each viewport is drawn after
   `video_set_viewport`, so nothing drawn for one player lands in another's rectangle.
3. **The app** `apps/split` ("Split-Screen", `HBKR00016`), built like 3D Basics (`engine/src` with `mat4.c`,
   `asset.c`, `viewport.c`, `sprite.c`, `font8x8.c`, and `engine/ps3`):
   - **Scene** (`source/scene.c`, plain C): the cube and pyramid meshes of 3D Basics (the same `models.h`, regenerated
     by `apps/split/models/regenerate.sh` from `apps/basics3d/models/*.gltf`), placed as 16 objects around a ring of
     radius 6 (cubes and pyramids alternating), plus one cube at the centre, all at the meshes' own size (no scale:
     `mat4` has none and the lit shader does not normalise normals). The 17 base colours differ from each other by
     more than the reference check's tolerance in at least one channel. Static: no
     animation, so a screenshot is the same at any frame.
   - **Cameras:** player k (0 to 3) looks from angle 90° × k around the ring, at height 2.5 and radius 9, towards the
     centre; 55° vertical field of view, near 0.5, far 40; aspect from the player's rectangle.
   - **Frame,** in this order: (1) `video_begin_frame`, clear colour, clear depth; (2) depth test and write on, load
     the lit programs; (3) for each active player, `video_set_viewport` to its rectangle and draw every object with
     its view-projection, binding the vertex attributes for each mesh; (4) `video_reset_viewport()`; (5) the dividers
     (4 pixels, `video_clear_rect`, grey `0xff404040`) and, with 3 players, the empty quadrant in the same grey;
     (6) depth test and write off, blending on, bind the sprite program, texture and attributes, draw the counter.
   - **Counter:** text in the top-left of the whole screen, `FRAME 16.7 MS` (the average frame time over the last 30
     frames, one decimal, from `__gettime`, measured flip to flip as Sprites and Text does), drawn with
     `engine/sprite.c` and the app's own copies of `sprite.vcg`/`sprite.fcg` (written for this project in 012), scale
     2, white. The shown value is clamped at 99.9. Its vertices live in one buffer per colour buffer, so the CPU never
     rewrites vertices the RSX may still be reading. The test build shows `FRAME --.- MS` so its screenshot is fixed.
   - **Controls:** D-pad left and right change the number of viewports (1 to 4, wrapping), on the press only; START
     or Quit from the PS button menu exits. The count starts at 4.
   - **TTY:** `split: start`, `split: viewports <n>` at start and on each change, `split: frame <n>` every 60 frames,
     and (normal build) `split: frame time avg <us> us over 120 frames` every 120 frames; `split: done after <n>
     frames`. The test build (`SPLIT_TEST_FRAMES=<n>`, `SPLIT_TEST_VIEWPORTS=<1-4>`) prints no timing numbers.
4. **Reference** `tools/split-reference.py`: `make [options] <out.png> [w h]` and `check [options] <png>`, where
   the options `--viewports N` (default 4), `--swap-cameras` and `--no-scissor` may come anywhere on the line;
   `make` renders the same scene in
   software (it imports the renderer and glTF reader of `tools/basics3d-reference.py` with `importlib` rather than
   copying them, after `sys.dont_write_bytecode = True`, so no `__pycache__` is written in `tools/`), and the layout rules of decision 1 written again in Python), with the counter area and divider
   pixels marked as not sampled; `check <png> [--viewports N]` compares samples away from edges, the counter and
   the dividers, prints `FAIL x y` lines (at most 20) and ends `split-reference: <n> passed, <m> failed`, exit 0, 1 on
   any failure, 2 on a bad file. Each sample's 7x7 square lies inside one player's rectangle. Test-only failing
   images: `make --swap-cameras` (players 1 and 2 exchanged) and `make --no-scissor` (each player's objects drawn with
   that player's viewport transform but not clipped to its rectangle, players in order 1 to 4, so they spill into
   their neighbours) must fail at least 20 samples each (the review's model: 759 and 563 of 2,865).
   `docs/images/split-reference.png` is the 4-viewport image at 1280x720.
5. **Emulator lane test** `tests/ps3-emulator/split_frames`: the test build with `SPLIT_TEST_FRAMES := 300` and
   `SPLIT_TEST_VIEWPORTS := 4`, expected TTY `split: start`, `split: viewports 4`, `split: frame 60` to `300`,
   `split: done after 300 frames`.
6. **Docs:** `docs/split.md` (build, what it shows with the reference image, layout rules, cameras, counter,
   controls, checking a screenshot, the owner's checklist).

## Non-goals
- Karts, tracks, input per player (013), sound, a HUD beyond the counter, rendering optimisation beyond what 30 fps
  on 4 viewports needs.
- Display aspect for non-16:9 frame sizes (still in the backlog from 015): the projection uses each rectangle's pixel
  aspect.
- Changing Hello PS3, First Triangle, Sprites and Text or 3D Basics.

## Acceptance criteria (testable)
- [ ] `viewport_test` passes in the host lane (`host lane: 22 passed, 0 failed`); the big-endian lane still passes
      (`big-endian lane: 20 passed, 0 failed`, unchanged).
- [ ] The ps3-emulator lane passes `split_frames` (`ps3-emulator lane: 6 passed, 0 failed`).
- [ ] `apps/split` builds (`make`, `make pkg`) with `-Wall -Wextra -Werror`; the normal build runs in RPCS3 headless
      until the timeout and prints `split: start`, `split: viewports 4` and `split: frame 60`.
- [ ] `split-reference.py check` passes on the committed reference, on a 2-viewport reference and at 960x1080, with at
      least 100 samples each, and fails on a blank image, a colour-swapped image and the two test-only images.
- [ ] The owner's checks below have results in the report.
- [ ] Every check in `checks.sh` passes.

## Files in scope
- `engine/src/viewport.c`, `engine/include/engine/viewport.h`, `tests/host/viewport_test.c`
- `engine/ps3/video.c`, `engine/ps3/video.h`
- `apps/split/` (`Makefile`, `source/{main,scene}.c`, `source/scene.h`, `source/models.h`, `shaders/*`,
  `models/regenerate.sh`)
- `tools/split-reference.py`, `docs/images/split-reference.png`, `docs/split.md`, `docs/third-party.md` (PSL1GHT
  row: 016)
- `tests/ps3-emulator/split_frames/Makefile`, `tests/ps3-emulator/split_frames.expected`

## Steps
1. `viewport.c` and its host test.
2. `video_set_viewport` and the app with one viewport, then four.
3. Counter, controls, TTY.
4. Reference tool and image; emulator lane test; docs.

## Edge cases
- Odd screen sizes (720x576, 960x1080): exact tiling, no 1-pixel gaps or overlaps.
- The y flip: a rectangle at the top of the screen must map to the top of the viewport.
- Byte order: matrices and colours are PPU floats (big-endian, the RSX's order); vertices copied unchanged.
- Viewport count changes mid-run: no stale pixels (the whole screen is cleared every frame).

## Lanes and checks
- host: `bash tools/host-lane.sh` ends `host lane: 22 passed, 0 failed`.
- big-endian: `bash tools/big-endian-lane.sh` ends `big-endian lane: 20 passed, 0 failed`.
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` ends `ps3-emulator lane: 6 passed, 0 failed`.
- `PRIVATE_WORDS=<list> bash .pipeline/016-split-screen/checks.sh` ends `ALL CHECKS PASSED` (in the lanes container
  on the owner's Mac).

## Checks for the owner
The main session may run checks 1 to 4 in RPCS3 on the owner's Mac (as for 015); 5 needs a PS3 with HEN.
1. Install `split.pkg` in RPCS3 and start Split-Screen: four views of the ring from four sides, grey dividers, the
   counter in the top-left showing a number that changes (no tool checks the counter). Take an RPCS3 screenshot and run `python3 tools/split-reference.py check <png>`: it must
   end `0 failed`.
2. D-pad right and left: 1, 2, 3 and 4 viewports in turn (3 shows the empty grey quadrant); the TTY prints
   `split: viewports <n>` each time.
3. Record the counter's frame time with 4 viewports and with 1 in RPCS3 (not a pass or fail: RPCS3's speed is the
   Mac's).
4. START exits to the game list; the TTY ends `split: done after <n> frames`.
5. Real PS3: with 4 viewports the counter shows 33.3 ms or less (30 fps) after a minute.

## Plan review triage
The adversary's review (`00-plan-review.md`, verdict PLAN_CHANGES) was accepted in full:
- **F1 (blocker), viewport clip:** `video_set_viewport` sets only viewport and scissor (decision 2); `checks.sh`
  rejects `rsxSetViewportClip` in it.
- **F2 (major), y flip:** the exact `rsxSetViewport` and `rsxSetScissor` arguments are in decision 2.
- **F3 (major), scaled centre cube:** dropped; every object keeps the meshes' size, and the colours must differ by
  more than the tolerance.
- **F4 (major), `__pycache__`:** `sys.dont_write_bytecode` before the import; `checks.sh` checks for `__pycache__`.
- **F5 (major), state between passes:** the frame order is spelled out in decision 3.
- **Minor and nit:** a counter buffer per colour buffer and a 99.9 clamp; one argument grammar; `--no-scissor`
  defined; samples inside one rectangle; the counter is an owner's check; the weak greps replaced by a check on
  `video_set_viewport`'s body.
