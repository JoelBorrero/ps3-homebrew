---
status: done
base_sha: d446f52
rounds: 2 of 3
---
# 017: Kart racer v0.1

**Goal:** the first playable version of the project's own kart racer: one original track, kart physics, 3-lap
races with a countdown, a timer and positions for 1 to 4 players in split-screen, with deterministic race logic that
a recorded replay checks on every lane.

## What changed
- **`game/kart`** (portable, integer-only C): `track.c` (24 original control points: a straight with the finish
  line, a sweeping left, an S-bend, a hairpin, a second S, a long sweep back), `kart.c` (acceleration, drag,
  steering, grass slow-down from a whole-track asphalt check, kart-to-kart contact), `race.c` (countdown, 4 ordered
  checkpoints, laps, positions by finish order then continuous progress, local segment tracking with a resync that
  never credits checkpoints), `replay.c` (replay and a 64-bit FNV-1a race hash written field by field), a generated
  sine table and `fixed.h`.
- **Replay tooling:** `tools/kart-trig.py`, `tools/kart-replay.py` and `tests/kart/autopilot.c` (drives the real race
  code); the committed `tests/kart/replay1.h` and `replay1_hash.h` (hash `918beea687f5881f`, 4,254 ticks, 4 karts,
  3 laps each, 91 contacts).
- **Tests:** host `kart_replay_test`, `kart_laps_test` (47 checks, including cuts), `kart_trig_test`,
  `kart_track_test`; big-endian `kart_replay`; emulator `kart_frames` (8 ticks a frame, 532 frames).
- **`apps/kart`** ("Kart Racer", HBKR00017): a chase view per player in 016's layout, coloured geometry made in
  code, a HUD per view, countdown, pause, restart, SELECT+START exit, synthesised sounds; pads are fixed per race.
- **Docs:** `docs/kart.md`.

## Decisions
- Whole-number simulation and a hash written byte by byte make the replay identical on x86-64, 64-bit PowerPC, the
  PS3 and (checked by the reviewer) arm64 with clang.
- The replay and its hash are compiled in (RPCS3 has no file to read); the emulator build runs 8 ticks a frame.
- Finished karts rank first in finishing order; pads that connect during the countdown join after existing players.

## Deferred
- Four-controller and real-PS3 races, the shared audio prefix, start-up dropped ticks, driving tuning, real-PS3 speed
  (`backlog.md`).

## Lanes and results
- host 30 passed; big-endian 22 passed; ps3-emulator 8 passed. `checks.sh`: ALL CHECKS PASSED in both rounds
  (implementer, adversary).

## Owner's checks and results
- RPCS3 on the owner's Mac: the replay build showed four views with HUDs, all karts finished, the committed hash,
  19 to 29 ms a frame; the owner played a 1-player race: "Laps count fine, sounds work, SELECT+START quits"
  (finished 1st, about 23 to 25 ms a frame). Run on the round-1 build; round 2 left the replay hash unchanged.
- Four controllers: not available yet. Real PS3: not run (HEN).

## Plan doc update
The Claude Docs connector refused access from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`): Status board: 017 Done. "Where we are": 017 added with a sentence, 010 to 017
done; "Done": 017 closed after two rounds with the owner's race in RPCS3; "Next": 026, then 027. The changes listed in
005's, 013's, 016's and 020's to 025's summaries are also still to make.
