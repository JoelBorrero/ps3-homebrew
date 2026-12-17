---
status: ready-for-review
round: 1
---
# Implementation report

Status `ready-for-review` as the main session asked: every agent check passes. The plan has "Checks for the owner",
so by `.pipeline/README.md` the ticket stays In review (`awaiting-owner`) until the main session fills them in below.

## Done (map to acceptance criteria)
- [x] `viewport_test` passes in the host lane (`host lane: 22 passed, 0 failed`); big-endian unchanged
      (`big-endian lane: 20 passed, 0 failed`). `engine/src/viewport.c` and `engine/include/engine/viewport.h`
      (portable C11, includes only `stdint.h`, `stddef.h` and `engine/`); the test checks every count at 1280x720,
      960x1080, 720x480, 720x576 and 721x577 with gaps 4, 0 and 3, pixel by pixel (no overlap; every uncovered pixel a
      divider or the empty quadrant; tiling by area), where each player sits, the extra pixel, `viewport_aspect`, and
      the -1 cases (writing nothing): 872 checks.
- [x] The ps3-emulator lane passes `split_frames` (`ps3-emulator lane: 6 passed, 0 failed`).
- [x] `apps/split` builds (`make`, `make pkg`) with `-Wall -Wextra -Werror`; the normal build runs in RPCS3 headless
      until `rpcs3: timeout` and prints `split: start`, `split: viewports 4`, `split: frame 60` and
      `split: frame time avg ~16600 us over 120 frames` lines (Null renderer, so about 60 fps there; not a measurement).
- [x] `split-reference.py check` (samples at 1280x720 unless noted):
      - committed reference, 4 viewports: `2942 passed, 0 failed`;
      - 2 viewports: `3172 passed, 0 failed`;
      - 960x1080: `3523 passed, 0 failed`;
      - also tried 1 viewport (`3329`), 3 viewports (`2196`) and 720x576 (`1236`), all 0 failed;
      - `--swap-cameras` fails 731 of 2942, `--no-scissor` fails 611 (the review's model: 759 and 563, with its
        scale-2 centre cube, which the plan dropped);
      - the 2-viewport image checked as 4 fails 1530; the blank, colour-swapped and text files fail as checks.sh wants.
- [x] The owner's checks 1 to 4 pass in RPCS3 (filled in by the main session); 5 (real PS3) is not run yet.
- [x] `checks.sh` ends `ALL CHECKS PASSED` (lanes container, `PRIVATE_WORDS=/scratch/private-words.txt`).

Files: `engine/src/viewport.c`, `engine/include/engine/viewport.h`, `tests/host/viewport_test.c`,
`engine/ps3/video.{c,h}` (`video_set_viewport`, `video_reset_viewport`), `apps/split/{Makefile, source/main.c,
source/scene.c, source/scene.h, source/models.h, shaders/lit.vcg, shaders/lit.fcg, shaders/sprite.vcg,
shaders/sprite.fcg, models/regenerate.sh}`, `tests/ps3-emulator/split_frames/Makefile`,
`tests/ps3-emulator/split_frames.expected`, `tools/split-reference.py`, `docs/images/split-reference.png`,
`docs/split.md`, `docs/third-party.md` (PSL1GHT row: 016).

## Deviations from plan (and why)
- none in behaviour. Choices the plan left open:
  - **Base colours:** an explicit table of 17 colours in `scene.c`, repeated in the reference. Any two differ by more
    than 40 in some channel (`make` asserts > TOLERANCE, 24).
  - **Objects:** translated only, never rotated, so the lighting needs no normal matrix.
  - **Light:** 3D Basics' light, `normalize(0.4, 0.9, 0.6)`.
  - **Counter:** pen at (8, 8). The reference never samples a square touching the top-left 224x32 box, which holds
    `FRAME 99.9 MS` at scale 2 plus a margin. The value is shown with `%llu.%llu`, so under 10 ms the string is one
    character shorter.
  - **Counter buffers:** the counter's buffer index is `frames % 2` in the app. That stays in step with
    `video.c`'s `current`, because both change once per flip. No accessor was added to `video.h`.
  - **Attributes:** in the counter pass, attribute 2 (NORMAL) is rebound onto the counter's own vertices. That way
    the stale mesh binding is never fetched past a buffer (review F5's note). The counter buffers hold 96 vertices,
    more than any mesh, so the TEX0 and COLOR0 bindings left for the next frame's meshes stay inside the buffer;
    `mesh_upload` asserts this. Meshes are allocated before the counter buffers.
  - **Vertex cache:** `rsxInvalidateVertexCache` runs before the counter draw, because the PPU rewrites those
    vertices every frame.
  - **Reference options:** `check` accepts only `--viewports`; `--swap-cameras` and `--no-scissor` are `make`-only.
    `make --swap-cameras --viewports 1` is refused.
  - **Rasterising:** the reference rasterises each player's triangles in rectangle-local coordinates with
    basics3d-reference's `raster(tri, rw, rh)` (the scissor), then offsets them. `--no-scissor` rasterises in
    screen coordinates over the whole screen.
- `video.h`'s first line now says "shared by every app" instead of listing three apps (it was already out of date
  after 015).

## Lanes run
All inside the lanes container (`ps3-homebrew-lanes`, from the repo root):
- host: `bash tools/host-lane.sh` - `PASS .../viewport_test.c`, `host lane: 22 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh` - `big-endian lane: 20 passed, 0 failed`
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` - `ps3-emulator lane: 6 passed, 0 failed` (hello_frames,
  triangle_frames, sprites_frames, basics3d_frames, split_frames, lane_selftest)
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/016-split-screen/checks.sh` - `ALL CHECKS PASSED`
- extra: `bash tools/rpcs3-run.sh <copy>/apps/split/split.self 20` - TTY `split: start`, `split: viewports 4`, frame
  lines to 720 and frame-time lines, last line `rpcs3: timeout`.

## Known gaps / doubts
- No lane sees a picture (RPCS3's Null renderer). The following are unverified until the owner's RPCS3 screenshot,
  and on hardware until HEN:
  - the per-rectangle `rsxSetViewport` y convention (top-down, as review F2 worked out);
  - the full-screen viewport clips;
  - the counter;
  - the D-pad controls.
- `rsxBindVertexArrayAttrib` of NORMAL onto the counter vertices is a defensive choice, not something a lane can
  observe.
- The 3-player empty quadrant and the dividers are never sampled by `check` (as the plan says). A wrong divider colour
  would only show in the owner's look at the picture.
- Frame time on a real PS3 with 68 draws per frame and two program switches is unknown until check 5.

## Owner's checklist and results
1. Install `split.pkg` in RPCS3 and start Split-Screen: four views of the ring from four sides, grey dividers, the
   counter in the top-left showing a number that changes (no tool checks the counter). Take an RPCS3 screenshot and
   run `python3 tools/split-reference.py check <png>`: it must end `0 failed`.
   Result: pass (main session, RPCS3 on the owner's Mac, 2026-12-17). Four views of the ring from four sides, grey
   dividers, the counter top-left changing between about 17 and 32 ms. The F12 screenshot (1280x720 RGBA) checks
   `split-reference: 2942 passed, 0 failed`.
   Log or screenshot: `HBKR00016_screenshot_2026_12_17_18_23_42.png` in RPCS3's screenshots folder (not in the repo).
2. D-pad right and left: 1, 2, 3 and 4 viewports in turn (3 shows the empty grey quadrant); the TTY prints
   `split: viewports <n>` each time.
   Result: pass. Left from 4 gave 3 (grey bottom-right quadrant), 2 (top and bottom halves), 1 (one full view), then
   wrapped to 4; right from 4 wrapped to 1, then 2, 3, 4. The 2-viewport screenshot checks `--viewports 2`:
   `3172 passed, 0 failed` (as 4 viewports: 1530 fail). Key taps shorter than a frame were sometimes missed by
   RPCS3's keyboard pad; presses held for 0.3 s always registered.
   Log or screenshot: TTY `split: viewports 3`, `2`, `1`, `4`, `1`, `2`, `3`, `4`; screenshot
   `HBKR00016_screenshot_2026_12_17_18_24_14.png`.
3. Record the counter's frame time with 4 viewports and with 1 in RPCS3 (not a pass or fail: RPCS3's speed is the
   Mac's).
   Result: recorded. 4 viewports, the first ~16,000 frames with the game in its own full-screen Space: 120-frame
   averages mostly 16.6 to 17.3 ms (60 fps), a few up to 44 ms. After the screen was taken over for the key presses,
   every count ran at 25 to 29 ms (1 viewport: 26.4 and 27.5 ms; 4: 27.2 to 29.2 ms), so on this Mac the frame time
   in RPCS3 depends on the window, not on the number of viewports.
   Log or screenshot: TTY `split: frame time avg ... us over 120 frames` lines.
4. START exits to the game list; the TTY ends `split: done after <n> frames`.
   Result: pass. Return (START) went back to the game list.
   Log or screenshot: TTY ends `split: done after 16962 frames`.
5. Real PS3: with 4 viewports the counter shows 33.3 ms or less (30 fps) after a minute.
   Result: not run: needs a PS3 with HEN, the owner's to do.
   Log or screenshot: none.
