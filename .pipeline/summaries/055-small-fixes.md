---
status: done
base_sha: 55822f1
rounds: 1 of 3
---
# 055: Small fixes in the tools

**Goal:** eight tools stop doing the wrong thing in silence, each with a test that failed before.

## What changed
- `tools/rpcs3-run.sh`: HUP, INT and TERM end the emulator too. Exit codes and last lines of a normal run are as before.
- `tools/split-reference.py`: also samples the dividers and the empty quadrant, so a picture with 4 views no longer passes as one with 3.
- `tools/build-sample.sh`: always sets the SDK's environment.
- `tools/assetc.py`: only glTF 2.0; refuses unknown critical PNG chunks, bytes after a PNG's end, and a buffer that is a link out of the folder.
- `tools/make-pack.py`: refuses links out of the pack folder.
- `tools/triangle-reference.py`: a message for a picture that is too small, not a traceback.
- `tools/rpcs3-setup.sh`: two setups at once no longer nest.
- `tools/devkitpro-volume.sh`: a whole copy of the toolchain exists at every moment.
- `tests/tools/small_tools_test.sh` is new, with a case for each. About 35 settled lines left the backlog.

## Decisions
- One switch-ps3-emulator test (`nxhello_frames`) ran in place of that lane: the script sees only a program, not its lane.
- A cropped picture with old bytes after its end is refused, with the remedy in the message: save it again.

## Deferred (backlog, "From 055")
- The bounding box check in `engine/src/asset.c` changes nearly every package. It waits for a program that needs it.

## Lanes and results
- `tools/checks.sh 055-small-fixes`, complete, ended ALL CHECKS PASSED in 21 minutes: host 68 passed, ps3-emulator 15, 0 failed; `nxhello_frames` passed as well. The switch and big-endian lanes were not run.
- 50 images and meshes, 3 packs and 4 reference pictures come out as before.
- Not tested: the real toolchain volume and the real RPCS3 install (stand-ins only), and a real screenshot with 3 views.

## Owner's checks and results
None.

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
