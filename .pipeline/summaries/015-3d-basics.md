---
status: done
base_sha: e40cc59
rounds: 1 of 3
---
# 015: 3D basics

**Goal:** the first 3D picture: lit models with a perspective camera and a depth buffer, from meshes converted by
014's tool, checked against a software reference.

## What changed
- **`engine/src/mat4.c`** (portable C11): row-major 4x4 matrices for column vectors; identity, multiply, translate,
  rotations, OpenGL-style perspective, right-handed look-at. `tests/host/mat4_test.c` checks them against hand-worked
  values. `tools/host-lane.sh` links `-lm`.
- **`apps/basics3d`** ("3D Basics", `HBKR00015`): a flat-shaded cube and pyramid made for this project
  (`models/make-models.py`, converted by `tools/assetc.py` into `source/models.h`), copied into RSX memory, drawn with
  `rsxDrawIndexArray` and 16-bit indices, per-vertex lighting in Cg, depth test `GCM_LESS`. The pyramid is drawn
  first and stays in front of the cube only through the depth test.
- **`engine/ps3/video.c`:** `video_clear_depth()` (depth write on, clear Z and stencil).
- **`tools/basics3d-reference.py`:** renders the same scene in software with its own matrices and glTF reader,
  checks a screenshot at samples away from edges, and makes the test-only `--no-depth` and `--cube-over` images that
  must fail.
- **Tests and docs:** `tests/ps3-emulator/basics3d_frames`; `docs/basics3d.md`; `docs/images/basics3d-reference.png`.

## Decisions
- Matrices are uploaded row-major for Cg's `mul(M, v)` (rsxtest's transpose of a column-major matrix gives the same).
- The pyramid moved from x 0.9 to 0.6 so that it covers the cube at 47 samples (20 needed) at 1280x720.

## Deferred
- Display aspect for non-16:9 frame sizes; an unlit-face assertion in the reference (`backlog.md`).

## Lanes and results
- host: `host lane: 4 passed, 0 failed`; big-endian (regression): `3 passed, 0 failed`; ps3-emulator:
  `ps3-emulator lane: 5 passed, 0 failed`.
- The ticket's checks script printed `ALL CHECKS PASSED` for the implementer and the adversary.

## Owner's checks and results
Run by the main session in RPCS3 (Vulkan, firmware 4.93) on the owner's Mac:
- Picture: as planned, about 55 fps. Screenshot check: `basics3d-reference: 3502 passed, 0 failed`.
- START returned to the game list; TTY `basics3d: done after 13786 frames`.
- Real PS3: skipped, no HEN.

## Plan doc update
Status board: 014 and 015 Done. "Where we are": 014 and 015 added to the done tickets with a sentence each; "Done":
014 and 015 closed after one round; "Next": 013 (needs the owner's controller and sound checks) or 016 on the engine
track, and 020 on the translator track. The connector worked again at this close, so 014's pending doc changes are
made too.
