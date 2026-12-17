---
verdict: APPROVE
round: 1
---
# Code review

Reviewed `git diff a3552ec -- . ':(exclude).pipeline/016-split-screen'` (`docs/third-party.md`, `engine/ps3/video.{c,h}`)
and the untracked files (`apps/split/`, `engine/{src/viewport.c,include/engine/viewport.h}`,
`tests/host/viewport_test.c`, `tests/ps3-emulator/split_frames{/Makefile,.expected}`, `tools/split-reference.py`,
`docs/split.md`, `docs/images/split-reference.png`). All runs were in the lanes container, in a copy of the
working tree at `/scratch/r016/repo`. No RPCS3 window was opened.

## Lanes run again
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/016-split-screen/checks.sh` - `ALL CHECKS PASSED`.
  This includes the lanes below, the builds and packages of all five apps, and the 20 s headless run of the normal
  `split.self`.
- host: `bash tools/host-lane.sh` (run inside checks.sh, which requires the exact last line) -
  `host lane: 22 passed, 0 failed`, with `PASS ... viewport_test`.
- big-endian: `bash tools/big-endian-lane.sh` (inside checks.sh) - `big-endian lane: 20 passed, 0 failed`.
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` (inside checks.sh) - `ps3-emulator lane: 6 passed, 0 failed`,
  with `PASS` lines for hello, triangle, sprites, basics3d and split_frames.
- extra, reference tool: `check` on the committed reference gives `2942 passed, 0 failed`. Images made with
  `--viewports 1/2/3` and checked with the same count give 3329, 3172 and 2196 passed, 0 failed.

## What I verified beyond the lanes
- **State between the passes** (`apps/split/source/main.c` `draw_frame`) follows decision 3 step by step:
  1. clears for the whole screen;
  2. depth test and write on, then the lit programs;
  3. `video_set_viewport` for each player, and attributes 0 and 2 bound for each mesh;
  4. `video_reset_viewport`;
  5. `video_clear_rect` dividers, at full-screen viewport and scissor;
  6. depth off, blend on, all sprite attributes bound, NORMAL rebound onto the counter buffer, vertex cache
     invalidated.

  `video_begin_frame` turns blending back off for the next frame. Vertex constants are uploaded again after each
  program load (light, mvp, model and colour for every draw), so the sprite's `screen` constant cannot leave a stale
  register behind.
- **Viewport and scissor arguments** (`engine/ps3/video.c` `video_set_viewport`) match decision 2 exactly:
  scale `{w/2, -h/2, .5, 0}`, offset `{x+w/2, y+h/2, .5, 0}`, a top-down scissor, and no `rsxSetViewportClip`.
  `video_reset_viewport` reproduces what `video_begin_frame` sets. In my simulation of the y-convention bug the
  reviews warned about, swapping the top and bottom rows fails `check` with 1494 of 2942 samples, and turning each
  rectangle upside down fails 2342. If the owner's RPCS3 screenshot passes, the convention is confirmed.
- **Counter vertex buffer reuse:** frame N writes `counters[N % 2]`. When frame N starts, the previous `video_flip`
  has waited for the flip of frame N-2, and that flip comes after frame N-2's draw (the last reader of that buffer)
  in the command stream. So the PPU never writes a buffer the RSX may still read. Only parity matters here, so the
  report's "in step with `current`" claim is not load-bearing. The meshes have 24 and 16 vertices, fewer than 96,
  so the stale TEX0/COLOR0 bindings stay inside a counter buffer.
- **Frame time:** measured from one return of `video_flip` to the next with the timebase and
  `sysGetTimebaseFrequency`. The rounding is right and no u64 overflows at realistic values. The value is clamped to
  99.9, and the test build is fixed to `--.-`.
- **Layout and its test:** `viewport.c` matches decision 1. The test checks pixel coverage, overlap, tiling by area
  (the divider area formula is right for counts 2 to 4) and the extra-pixel rule at five sizes and three gaps, and
  checks that a refused layout writes nothing. The reference's Python `layout` is the same arithmetic.
- **Reference faithfulness:**
  - The objects, colours, cameras, light and lighting formula match `scene.c` and `lit.vcg`.
  - The meshes are the glTFs that `models.h` regenerates from (checks.sh proves byte equality with basics3d's).
  - The normals are unit length (measured), so the unnormalised shader and the reference agree.
  - The smallest clip w over all cameras and objects is 2.33 and the smallest NDC z is 0.59. No near-plane case
    arises, which matches `rsxSetZMinMaxControl(.., cullNearFar off, clamp on)`.
  - The lit and sprite shaders equal 3D Basics' and Sprites and Text's apart from their comments.
- **Sample placement:** every 7x7 square lies inside one rectangle, is uniform in face, and stays outside the
  224x32 counter box. `FRAME 99.9 MS` is 13 glyphs of 16 px, starting at x = 8, so it ends at x = 216 and the box
  covers it.
- **Hygiene:** no debug prints or build outputs, and no `__pycache__` (checks.sh section 6). The PSL1GHT row in
  `docs/third-party.md` names 016. No commercial content: the scene is made of primitives, with colours chosen for
  this project.

## Plan conformance
- Acceptance criteria met / missed:
  - Met: `viewport_test` in the host lane (22/0), big-endian 20/0 unchanged, and `split_frames` in the emulator
    lane (6/0).
  - Met: both builds with `-Werror`; the normal run lasts until the timeout and prints the three planned lines.
  - Met: the reference check passes at 4 viewports, at 2 viewports and at 960x1080 (each with at least 100 samples),
    and fails on the blank, colour-swapped, `--swap-cameras` and `--no-scissor` images.
  - Met: `checks.sh` passes.
  - Pending: the owner's checks (see below).
- Out-of-scope changes: none. The only extra edit is the one-line header comment on `video.h`, which the report
  discloses.
- Owner's checks: the five results are empty in `02-impl-report.md`. An empty owner result keeps the ticket In
  review. It does not block the verdict.

## Findings
### [minor] `check --viewports 3` cannot tell 3 viewports from 4
- Where: `tools/split-reference.py:173` (samples only inside player rectangles).
- Failing scenario: the empty bottom-right quadrant is never sampled. So
  `check --viewports 3 docs/images/split-reference.png` (a 4-viewport picture) ends `2196 passed, 0 failed`
  (measured). Suppose an owner's check 2 screenshot is taken after D-pad to 3, and a bug still draws player 4 or
  leaves the quadrant as background. The tool says it passes, and only the eye catches it. The dividers' colour and
  position are also never checked.
- Suggested fix (optional; the plan excludes divider pixels): for 3 viewports, add samples well inside the empty
  quadrant, expecting `DIVIDER`. A few samples centred in each divider strip would also need squares that fit
  inside the 4-pixel strip, for example 1x1 with radius 0 there. Until then, docs/split.md could say that
  `--viewports 3` does not check the empty quadrant.

### [nit] `video.h` says clears are "not limited by" `video_set_viewport`
- Where: `engine/ps3/video.h:42`.
- Failing scenario: none in this app, because `draw_frame` calls `video_reset_viewport` before `draw_dividers`. The
  comment says the clears set only their own scissor and are unaffected. But they do not reset the viewport
  rectangle, and the plan review noted that whether that rectangle clips clears differs between RPCS3 and hardware.
  A later app that clears after `video_set_viewport` without resetting could see the clear cut to the last player's
  rectangle on one of them.
- Suggested fix: reword it to "call `video_reset_viewport` before clearing anything outside the rectangle".

### [nit] Picture-level properties stay unproven until the owner's RPCS3 run
- Where: the report's "Known gaps".
- Not a defect: no lane sees pixels (Null renderer). The y convention, the full-screen clips, the counter and the
  D-pad are claimed only from code reading, as the report says. No RPCS3 or real-PS3 claim is made without
  evidence.
