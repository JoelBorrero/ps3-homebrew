---
status: done
base_sha: d6c5892
rounds: 1 of 3
---
# 011: First triangle

**Goal:** the first drawing through the RSX's shader pipeline, a smoothly shaded triangle with Cg shaders compiled
at build time, and a reference image an RPCS3 screenshot is checked against.

## What changed
- **`apps/triangle`.** "First Triangle" (`HBKR00011`): a triangle with a red top, green bottom-left and blue
  bottom-right corner, blended smoothly, on Hello PS3's dark blue (`0xff102040`). Vertex and fragment shaders in Cg
  (`apps/triangle/shaders/triangle.vcg`, `triangle.fcg`), compiled by the SDK's `cgcomp` during `make` and embedded
  (`triangle_vpo`, `triangle_fpo`). Positions and colours are big-endian `float`s (stride 28); viewport as PSL1GHT's
  `rsxtest` (negative y scale), viewport clip 0 to 7, depth, blend, alpha, stencil and culling off. TTY:
  `triangle: start`, `triangle: frame <n>` every 60 frames, `triangle: done after <n> frames`; exits on START or Quit.
  `make pkg` builds `triangle.pkg` and `triangle.gnpdrm.pkg`; `TRIANGLE_TEST_FRAMES=300` makes the test build.
- **`tools/triangle-reference.py`.** `make` writes `docs/images/triangle-reference.png` (1280x720) from the same
  numbers; `check <screenshot.png>` compares a PNG of any size at 9 sample points (RGB, tolerance 24) and ends
  `triangle-reference: 9 passed, 0 failed`.
- **PS3 emulator lane.** `tests/ps3-emulator/triangle_frames` added: `ps3-emulator lane: 3 passed, 0 failed`.
- **`docs/first-triangle.md`.** Build, what it shows, shaders and byte order, checking a screenshot, checklist.

## Decisions
- Vertex colours are `float`s, not 4 packed bytes: how the RSX orders `U8` components was not shown by the headers
  or the agent lanes. A wrong picture is fixed in the data, never in `check`.
- The geometry is in clip space and the samples are fractions of the screen, so one reference holds for 720p and
  960x1080.
- The RSX setup is a copy of Hello PS3's, extended; a shared video module waits for 012 (`backlog.md`).
- This ticket ran on the owner's Mac for the first time: the agent lanes in an x86-64 Ubuntu container (OrbStack,
  Rosetta), with the SDK's host tools run under `qemu-x86_64 -cpu max` because Rosetta lacks x86-64-v3; the
  picture in the owner's RPCS3 with a real renderer. The container recipe is not in the repo yet (`backlog.md`).

## Deferred
- `check` ends in a traceback instead of exit 2 when a sample point is too close to an edge on a tiny image
  (`backlog.md`).
- `rsxSetZMinMaxControl` and `rsxSetUserClipPlaneControl` stay at defaults; set them when depth arrives (015).

## Lanes and results
- host: `bash tools/host-lane.sh` printed `host lane: 1 passed, 0 failed`.
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` printed `ps3-emulator lane: 3 passed, 0 failed`.
- The ticket's checks script printed `ALL CHECKS PASSED` for the implementer, the adversary and the main session.
- real-ps3: not run yet (see Owner's checks).

## Owner's checks and results
Run by the main session in RPCS3 0.0.44-20772-5a561078 on the owner's Mac, with PS3 firmware 4.93 installed there
(outside the repo) and the Vulkan renderer, at the owner's request.
1. Picture: passed. `triangle.pkg` installed and "First Triangle" started from the game list; the screen matched the
   reference (upright, red top, green bottom-left, blue bottom-right, smooth blend, dark blue).
2. Screenshot check: passed. RPCS3's F12 screenshot (1280x720, `screenshots/HBKR00011/`) gave
   `triangle-reference: 9 passed, 0 failed`, every sample exactly the expected value.
3. Exit with START: passed. RPCS3 went back to its game list.
4. TTY: passed. The last line was `triangle: done after 789 frames`.
5. Real PS3: skipped, not tested (HEN on the target PS3 is still an open question).

## Plan doc update
none
