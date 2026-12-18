---
status: ready-for-review
round: 2
---
# Implementation report

## Round 2 (fix plan of 04-triage.md)
1. **Whole-track `on_track`, tracker resync with no checkpoints** (`game/kart`):
   - New `track_on_asphalt` in `track.c` checks every segment and gives the nearest one.
   - In `race_update_progress`, the local search (±2) still runs first. If the kart is off that window's asphalt but
     on another segment's asphalt, the tracker is moved there with `track_locate`. That move sets only `seg`,
     `dist` and `quarter`: no checkpoint is marked and no lap is counted, so a cut earns nothing.
   - `on_track`, which the physics reads, is therefore on any segment's asphalt.
   - The jump cannot cross the infield: segments that share no point are more than 16 apart and the track is 12
     wide. A resync backwards over the line counts as behind the line, so the next forward crossing gains nothing.
   - The replay's hash did not change (`918beea687f5881f`): the autopilot never needs a resync.
     `tools/kart-replay.py` writes byte-identical `replay1.h` and `replay1_hash.h`, so the headers and
     `kart_frames.expected` are unchanged.
2. **Off-line cases in `kart_laps_test`** (47 checks, 35 before): the hairpin cut from point 9 to 14 and the cut from
   point 1 to 15, in half-unit steps across the grass. Each checks:
   - no lap, checkpoint or event during the cut;
   - `on_track` is 1 and the distance is right at the end of the cut, and at every step along the centre line to the
     finish line;
   - the first crossing after the cut counts nothing;
   - the next full lap counts exactly once.

   Mutation checks:
   - with the resync turned off, 4 checks fail (on the asphalt);
   - with the resync allowed to count checkpoints and laps, 3 checks fail (the cut gains).
3. **`apps/kart/source/main.c`:** `pad_of` changes only in `start_race`. `choose_players(map)` fills a local array,
   and a new `join_players(map)` builds the countdown's list.
   - Countdown joins keep the current players' pads in order and append newly connected pads after them, so a late
     lower-numbered pad no longer reorders the players. This goes a little past the triage's wording, which covers
     only the local array; it closes the reordering half of the same finding.
   - A pad that drops during the countdown changes nothing until the next race.
   - With no pad at the start, pad 1 stands in for player 1 and the first pad to connect replaces it.
   - Comments and `docs/kart.md` updated, including the laps-test row and the grass/resync rule.
4. The replay headers and `kart_frames.expected` were not regenerated, since the hash is the same.
5. Packages rebuilt from the fixed code: `/scratch/impl017/kart.pkg` and `/scratch/impl017/kart-replay.pkg`. The
   owner's round-1 RPCS3 results (below) were made with the round-1 build.
6. Not changed: the `input:` audio prefix, deferred by the triage.

Round 2 lanes, in the lanes container:
- `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/017-kart-racer/checks.sh`: `ALL CHECKS PASSED`. This run
  includes the ps3-emulator lane with `kart_frames` PASS, UBSan, `-mgeneral-regs-only` and the regenerated replay.
- `bash tools/host-lane.sh`: `host lane: 30 passed, 0 failed`.
- `bash tools/big-endian-lane.sh`: `big-endian lane: 22 passed, 0 failed`.
- `kart_laps_test` under UBSan: 47 checks, 0 failed.
- `git status --ignored`: only the ticket's new files and this report; no build outputs.

The sections below are from round 1, except the results the main session added at the end.

## Done (map to acceptance criteria)
- [x] host: `kart_replay_test`, `kart_laps_test`, `kart_trig_test` pass (plus `kart_track_test`); big-endian:
      `kart_replay` passes with the same hash, `918beea687f5881f` (4,254 ticks, 2,690 input changes, 91 contacts).
- [x] ps3-emulator: `kart_frames` prints the committed hash and exits after 532 frames (about 18 s in the container,
      start-up included).
- [x] Every existing test in every lane still passes (counts under "Lanes run").
- [ ] RPCS3 on the owner's Mac: for the main session. Packages left at `/scratch/impl017/kart.pkg` (normal) and
      `/scratch/impl017/kart-replay.pkg` (`KART_REPLAY=1`, 4 views, no pads needed) in the container's scratch
      mount, that is the session scratchpad's `impl017/` folder on the Mac.
- [x] No float or libm in `game/kart/src` (grep, and every file builds with `gcc -mgeneral-regs-only`); no personal
      data; nothing built in the repo.
- [x] `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/017-kart-racer/checks.sh` in the lanes container ends
      `ALL CHECKS PASSED` (7.5 minutes).

What was built:
- `game/kart/include/kart/{fixed,trig,track,kart,race,replay}.h`, `game/kart/src/{track,kart,race,replay}.c` and
  the generated `trig_table.c`. The track has 24 control points written for this project: a straight with the line,
  a sweeping left, an S-bend, a hairpin, a second S and a long sweep back. It is about 627 units a lap and 12 wide.
  `track_init` refuses any two segments that share no point and are 16 units or closer (the smallest such gap is
  about 21.5). Lap rule, local search, grid and progress follow the triage (see `race.h`). Contact goes pair by pair
  in index order, along +x when two karts are at the same point. Positions are clamped to the points' bounds plus 40
  units.
- `tools/kart-trig.py`, `tools/kart-replay.py` and `tests/kart/autopilot.c`, a C driver that runs the real race.
  Each kart has its own look-ahead (9/11/13/10), line (-1/1/0/-2) and top speed (30/28/27/29). It decides every 4
  ticks, with steer in steps of 16. The committed `tests/kart/replay1.h` and `replay1_hash.h` are its output.
- `apps/kart` ("Kart Racer", HBKR00017):
  - one view per player with a chase camera
  - ground, asphalt, red and white kerb stripes and a chequered finish line in one vertex buffer, drawn as 6
    `lit` draws per view with no depth test (painter's order, so nothing on the ground can z-fight)
  - each kart is two boxes (a body and a darker top) drawn with depth: 8 draws per view
  - the HUD (`P1  LAP 1/3`, `TIME m:ss.cc`, `POS 1ST`), the countdown, GO, PAUSED and RACE OVER in one text buffer
    per colour buffer, with colours per vertex, plus the frame time at the bottom right
  - sounds made with `synth_blip`
  - the pads, pause, restart and SELECT+START exit
- `tests/ps3-emulator/kart_frames` (Makefile and `.expected`), `docs/kart.md`.

## Deviations from plan (and why)
- **Positions: finished karts rank first, in finishing order, then by progress, then by index.** The plan says
  progress then index. Without this, a finished kart that rolls on (or is pushed back over the line) could lose a
  place it has already won.
- **`lap` counts line crossings.** The kart's `lap` field is 0 on the grid, 1 after the first crossing and 4 when
  finished. Progress is `(lap - 1) * lap length + distance since the line`, so it is negative on the grid and after
  reversing over the line, as the triage asks.
- **"Behind the line" is decided from the checkpoints.** A kart is behind the line when its quarter is above its
  checkpoint count. Only a kart that went backwards over the line can be in that state.
- **An extra host test, `tests/host/kart_track_test.c`:** the integer square root, segment separation, contact, and
  4 runs of 10 minutes at full throttle checking the world clamp. The name matches the allowed pattern
  `tests/host/kart_*_test.c`. Also an extra header, `fixed.h` (the Q16.16 helpers).
- **Pads that connect during the countdown join the race.** RPCS3 may report pads a few frames late, so "connected
  at the start" covers the countdown. Pads that connect after GO wait for the next race, as planned.
- **The replay build shows the frame time only on screen** (`FRAME 16.7 MS`, bottom right), so its TTY stays
  deterministic for the lane. The 4-view frame time on the Mac is read from the screen.
- **The replay package keeps APPID HBKR00017.** Its title is "Kart Racer Replay", so installing one package replaces
  the other in RPCS3. No second APPID was needed.
- **The replay TTY has a few extra deterministic lines:** go, lap, finish, race over, `replay ended after <ticks>
  ticks` and `sounds finished <n>` (all 20 sounds were played; 16 had ended before the exit).

## Lanes run
All in the lanes container from the repo root (`docker run ... ps3-homebrew-lanes`):
- host: `bash tools/host-lane.sh`: `host lane: 30 passed, 0 failed` (26 before plus 4 kart tests).
- big-endian: `bash tools/big-endian-lane.sh`: `big-endian lane: 22 passed, 0 failed` (21 before plus
  `kart_replay`).
- ps3-emulator: `bash tools/ps3-emulator-lane.sh`: `ps3-emulator lane: 8 passed, 0 failed` (7 before plus
  `kart_frames`).
- UBSan, as in checks.sh (`gcc -O1 -fsanitize=undefined -fno-sanitize-recover`): `kart_replay_test`,
  `kart_laps_test` and also `kart_track_test` run clean.
- checks.sh: `ALL CHECKS PASSED`.
- Mutation check of `kart_laps_test`:
  - dropping the "all checkpoints" condition makes 9 checks fail;
  - dropping the "behind the line" progress makes 6 checks fail.
- Normal build smoke run, `bash tools/rpcs3-run.sh kart.self 25` (Null renderer, no firmware), ended
  `rpcs3: timeout` as expected:
  - `kart: players 1` and `kart: go`;
  - frame time about 16.7 ms with 1 view;
  - `dropped 30`, all in the first 120 frames, while starting up;
  - `input: error audio audioInit 80010002`, as expected without firmware.

## Known gaps / doubts
- **Nothing visual has been seen yet.** RPCS3 headless uses the Null renderer, so the picture, the camera, the HUD
  layout, the kerbs and the colours are unchecked until the main session runs the packages on the Mac. Owner check
  1 covers this.
- **The audio error line says `input:`, not `kart:`.** That prefix is fixed inside the shared
  `engine/ps3/extra/audio.c` (013), which this ticket may not touch. Backlog: make the prefix a parameter.
- **Driving feel was tuned for the autopilot, not by a person.** The numbers are: top speed 30 units/s,
  acceleration 18, turning 120 degrees/s, and 8 units/s on grass. They may want tuning after the owner drives it.
- **`dropped 30` at start in the normal build** comes from the slow first frames after setup. It is counted and does
  not affect the race, because nothing moves during the countdown.
- **The hairpin is wide (radius about 20 units).** The track rule that segments sharing no point must be more than
  16 units apart limits how tight a turn can be with 24 points.
- **checks.sh:** no problems found.

## Owner's checklist and results
1. RPCS3 on the Mac (the main session runs this, the owner may watch): play a 1-player race with the keyboard pad.
   Also: does the sound feel late; record the frame time and `kart: dropped <n>`. Install `kart-replay.pkg` to see 4
   views and read their frame time on screen.
   Result:
   Log or screenshot:
2. Four controllers (from 013's backlog), when the owner has them: a 4-player race in RPCS3; each view follows its
   own kart; the TTY prints the pad count (`kart: players 4`); frame time recorded.
   Result:
   Log or screenshot:
3. Real PS3 (HEN): a 4-player race; fill in: did it hold 30 fps, did laps count right, did any kart get stuck.
   Result:
   Log or screenshot:

### Owner's and main session's results in RPCS3 on the Mac (2026-12-18, round 1 build)
- Replay build (`kart-replay.pkg`, 4 views without pads): installed; four views with their HUDs, karts, kerbs and
  finish line drawn; frame time on screen 19 to 29 ms; all 4 karts finished 3 laps; `kart: hash 918beea687f5881f`
  (the committed hash) and `kart: done after 532 frames`.
- Normal build (`kart.pkg`), played by the owner with the keyboard pad: "Laps count fine, sounds work, SELECT+START
  quits". TTY: `player 1 finished 1ST 9:52.41`, `race over`, `done after 25381 frames`; frame time 23 to 25 ms
  with one view; `dropped` rose to 230 in the first minute (start-up and shader compiling), then stayed flat.
- Four controllers: not available to the owner (013's backlog item stays open). Real PS3: not run (HEN).
