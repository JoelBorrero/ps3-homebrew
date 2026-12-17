---
status: done
base_sha: a3552ec
rounds: 1 of 3
---
# 016: Split-screen

**Goal:** draw 1 to 4 viewports, each with its own camera, at 720p, with a frame-time counter on screen; with 4
viewports the test scene should hold 30 fps on a real PS3.

## What changed
- **`engine/src/viewport.c`** (portable C11): `viewport_layout(count, w, h, gap, out)` tiles the screen into 1 (whole
  screen), 2 (top and bottom halves), 3 or 4 (quadrants; with 3 the bottom-right stays empty) rectangles with dividers
  between them, and `viewport_aspect`. `tests/host/viewport_test.c` checks every count at five screen sizes and three
  gaps, pixel by pixel (872 checks).
- **`engine/ps3/video.c`:** `video_set_viewport(x, y, w, h)` sets only the RSX viewport (y flipped, top-down
  coordinates) and the scissor; `video_reset_viewport()` restores the whole screen.
- **`apps/split`** ("Split-Screen", `HBKR00016`): 16 cubes and pyramids around a ring plus a centre cube, seen by
  four cameras from four sides; grey dividers; the counter `FRAME 17.3 MS` drawn with 012's sprite code; D-pad left
  and right change the number of viewports (wrapping 1 to 4); START exits.
- **`tools/split-reference.py`:** renders the same scene in software (reusing `tools/basics3d-reference.py` through
  `importlib`) and checks a screenshot; test-only `--swap-cameras` and `--no-scissor` images must fail.
- **Tests and docs:** `tests/ps3-emulator/split_frames` (300 frames, 4 viewports); `docs/split.md`;
  `docs/images/split-reference.png`.

## Decisions
- PSL1GHT's `rsxSetViewportClip` takes no x or y, so a clip per rectangle would hide players 2 to 4 on hardware
  (found by the plan review in `librsx.a`): the clips stay full-screen and only viewport and scissor change.
- PSL1GHT's header recipe for a flipped viewport would swap top and bottom; the plan wrote out the exact arguments.
- No scaled objects: the engine has no scale matrix and the lit shader does not normalise normals.
- The counter has one vertex buffer per colour buffer, so the CPU never rewrites vertices the RSX may still read.

## Deferred
- Sample the dividers and the 3-player empty quadrant in `split-reference.py` (`backlog.md`).
- RPCS3's keyboard pad missed key taps shorter than a frame; held presses always worked (`backlog.md`).

## Lanes and results
- host: `host lane: 22 passed, 0 failed`; big-endian (regression): `20 passed, 0 failed`; ps3-emulator:
  `ps3-emulator lane: 6 passed, 0 failed`.
- The ticket's checks script printed `ALL CHECKS PASSED` for the implementer, the adversary and the main session
  after triage.

## Owner's checks and results
Run by the main session in RPCS3 on the owner's Mac:
- Picture: four views from four sides, dividers, a live counter. Screenshot check:
  `split-reference: 2942 passed, 0 failed`.
- D-pad: 4, 3 (grey empty quadrant), 2, 1, wrapping both ways; the 2-viewport screenshot checks
  `3172 passed, 0 failed`.
- Frame time in RPCS3: about 17 ms (60 fps) with 4 viewports while the game had its own full-screen Space, 25 to
  29 ms for every count after the screen was taken over; the number of viewports made no visible difference.
- START returned to the game list; TTY `split: done after 16962 frames`.
- Real PS3 (30 fps with 4 viewports): not run, needs HEN.

## Plan doc update
The Claude Docs connector refused access from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`): Status board: 016 Done. "Where we are": 016 added to the done tickets with a
sentence; "Done": 016 closed after one round, with checks in RPCS3 on your Mac; "Next": 013 on the engine track
(017 needs 013 and 016), 024 (needs 005) on the translator track. The changes listed in 020's to 023's summaries are
also still to make.
