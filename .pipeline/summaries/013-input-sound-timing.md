---
status: done
base_sha: a66f475
rounds: 1 of 3
---
# 013: Input, sound, timing

**Goal:** the engine reads up to 4 controllers, plays sound effects and runs a fixed-step game loop whose speed does
not depend on the frame rate, shown by an "Input and Sound" program (HBKR00013).

## What changed
- **Portable engine:** `engine/src/input.c` (pad state, presses and releases kept until the next logic step takes
  them), `fixedstep.c` (60 ticks a second, drops the backlog after more than 5 steps), `mixer.c` (mixing and panning of
  sound effects into 16-bit blocks, and the audio ring rule: 16 blocks, lead 14), with headers in
  `engine/include/engine`.
- **PS3 back ends:** `engine/ps3/extra/pad.c` and `audio.c`, compiled only by `apps/input` (which links `-laudio`),
  so other apps are unchanged; the folder is `extra`, not `io`, so it never hides PSL1GHT's `<io/pad.h>`.
- **`apps/input`:** four panels with each pad's state, held button names, a movable square, X and O blips, a
  frame-time and tick counter; SELECT and START together exit.
- **Tests:** host tests for input, the fixed step and the mixer; a big-endian test of the mixer's bytes; the emulator
  test `tests/ps3-emulator/input_frames`, which simulates the audio read index (RPCS3 without firmware cannot open
  the audio port).
- **Docs:** `docs/input.md`; the audio limit in `docs/rpcs3.md`; licence rows in `docs/third-party.md`.

## Decisions
- The emulator lane's build simulates audio (3 blocks a frame) and prints `input: audio simulated`; the real port is
  checked on the owner's Mac.
- Ticks lost to stalls of more than 5 steps are dropped and counted, not caught up.

## Deferred
- The four-controller check, stall drops and underruns, and sound latency (`backlog.md`).

## Lanes and results
- host, big-endian and ps3-emulator lanes passed at triage and again after merging main (host 26, big-endian 21,
  ps3-emulator 7; switch lanes 1 and 1).
- `checks.sh`: ALL CHECKS PASSED after the main session's triage changes (the `extra` rename).

## Owner's checks and results
- RPCS3 on the owner's Mac with the firmware: panels and pads pass; held button names pass (owner); sound passes
  (owner heard both blips; no underruns in that run); timing about 60 ticks a second, with ticks dropped only at
  stalls; SELECT and START exit (owner; `input: done after 51425 frames`).
- Four controllers: not done (no controllers yet), moved to 017. Real PS3: not run (HEN question).

## Plan doc update
The Claude Docs connector refused access from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`): Status board: 013 Done. "Where we are": 013 added with a sentence, 010 to 016
done; "Done": 013 closed after one round with checks in RPCS3; "In progress": nothing; "Next": 017 and 026. The
changes listed in 005's, 016's and 020's to 025's summaries are also still to make.
