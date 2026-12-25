---
status: awaiting-owner
round: 1
---
# Implementation report

Measured on 2026-12-25. "Natively" is ARM64 code on the Mac; the lanes ran in the lanes container. The complete run came after the code review and the round 1 fixes.

## Done (map to acceptance criteria)
- [x] **Two tracks.** `track_init` takes both and refuses -1 and `TRACKS`. The largest corner is 61 degrees, the limit 62 (`kart_track_test`).
- [x] **Triangle in the select.** The rule is `lineup_next_track` in `lineup.c`. `kart_lineup_test` tries every set of ready and pressing players with 1 to 4 players and 1 to 3 tracks.
- [x] **Laps, checkpoints, wrong way, reversing, cuts:** `kart_laps_test` runs all its cases on both tracks.
- [x] **No fast cut.** `kart_cuts_test` drives 1,337 cuts on HAYFIELD and 1,904 on COPPER QUARRY, of any length. The best on the new track is 0.4 s slower than the road.
- [x] **Rivals on the new track** finish, their levels are in order, and they pass each other (`kart_bot_track2_test`, `kart_levels_track2_test`).
- [x] **Pictures.** `kart_scene_test`: vertices, colours that can be told apart, the map, also on a tall made-up track.
- [x] **The same hashes** on host, big-endian and, for the fourth race, in RPCS3: `279c9cc39f34eff1`.
- [x] **Unchanged:** `race.c`, `kart.c`, `bot.c`, the replay and its hash, all older expected outputs but two. `kart_rivals_frames.expected` keeps its first 47 lines and gets the new race.
  `kart_lineup_test.expected` has the new number of checks. The ticket's `checks.sh` compares these with the base.
- [x] **The normal build** compiles with `-Werror`, with no warnings.

## The review's findings
All are taken in: M1 (relative include), M2 (the rule, its test, a criterion and a fault), m1 (the reviewer's points), m2 (the rows below), m3 (alpha 1 and clear colours), m4 (named in plan, docs
and test), m5 (no greatest length), m6 (12 seeds for the passes), m7 (lighter asphalt, tyres in check 3), m8 (no map in a low view), and the nits. A sign for a confirmed player was not wanted.

## Deviations from plan (and why)
- **A darker sky,** 0xff3f2c68 for 0xff4a3a6a. The lighter asphalt of m7 came too close to the old one; the scene test said so. The plan has the new value. Calculated contrast: white text on the sky 11.9
  (HAYFIELD 2.5), Basalt's name 2.4 (2.0), tyres on the asphalt 2.0 (2.4; the first plan had 1.6).
- **`TRIANGLE COPPER QUARRY` without the colon in a low view.** With it the line is 368 pixels wide, and a quadrant at 720x480 has 358.
- The cuts test starts each cut from a saved race and gives up when it is a second behind. Driving whole laps took 4 s natively, too close to the lane's 10 s in the container. Now it takes 1.5 s there.

## Tables
| | HAYFIELD | COPPER QUARRY |
|---|---|---|
| Lap, units | 626.8 | 739.8 |
| Closest parts (over 16) | 21.5 | 17.5 |
| Tightest radius | 22.7 | 19.3 |
| Lap with a radius under 32 | 26 % | 22 % |
| Scripted lap | 18.7 s | 22.6 s |
| Vertices (of 8,192) | 4,026 | 4,734 |
| Rivals, easy: 1st, 2nd, 3rd | 73.0, 79.5, 90.5 s | 86.9, 94.2, 107.2 s |
| Rivals, normal | 62.0, 65.1, 69.0 s | 74.3, 77.5, 81.9 s |
| Rivals, hard | 59.0, 60.0, 61.4 s | 71.0, 72.0, 73.4 s |
| Passes in 60 races: easy, normal, hard | 84, 112, 106 | 89, 107, 184 |
| Dropped anywhere: cut off by the 60 s rule, of 5,600 | 0 | 4, all on easy |
| The same with that rule off: stuck | 0 | 0 |

Places 1 to 4 of the models in 60 races, and races that they did not finish:

| Model | Track | Easy | Normal | Hard | Not finished: easy, normal, hard |
|---|---|---|---|---|---|
| Casual | HAYFIELD | 60, 0, 0, 0 | 5, 37, 16, 2 | 0, 0, 1, 59 | 0, 0, 0 |
| | COPPER QUARRY | 60, 0, 0, 0 | 6, 39, 14, 1 | 0, 0, 3, 57 | 0, 0, 0 |
| Beginner | HAYFIELD | 7, 44, 9, 0 | 0, 0, 0, 60 | 0, 0, 0, 60 | 0, 0, 0 |
| | COPPER QUARRY | 8, 44, 8, 0 | 0, 0, 0, 60 | 0, 0, 0, 60 | 0, 0, 0 |
| Beginner, slips of 0.5 s | HAYFIELD | 0, 4, 43, 13 | 0, 0, 0, 60 | 0, 0, 0, 60 | 0, 0, 0 |
| | COPPER QUARRY | 0, 3, 44, 13 | 0, 0, 0, 60 | 0, 0, 0, 60 | 0, 0, 0 |
| Beginner, slips of 0.75 s | HAYFIELD | 0, 0, 0, 60 | 0, 0, 0, 60 | 0, 0, 0, 60 | 1, 6, 12 |
| | COPPER QUARRY | 0, 0, 0, 60 | 0, 0, 0, 60 | 0, 0, 0, 60 | 1, 20, 29 |

## Planted faults
Each was the only change in a copy. All ten kart tests of the race, the select and the picture ran natively. A copy without a fault passed them all.

| Fault | Caught by |
|---|---|
| `track_init` ignores the number | `kart_laps_test`, both `_track2` tests |
| `track_init` does not refuse a number too high | only the UBSan build of `kart_track_test` in `checks.sh`; a plain build passes, since the points past the table break other rules |
| Point 13 at {53,94}, against the 16-unit rule | all six tests that load the new track |
| A corner over 62 degrees (point 11 at {49,122}) | `kart_track_test`, both `_track2` tests |
| The dropped shape with stacked hairpins | `kart_cuts_test`, `kart_laps_test`, both `_track2` tests |
| `ready` not asked | `kart_lineup_test` |
| The new number does not wrap | `kart_lineup_test` |
| An empty row of colours (asphalt) | `kart_scene_test` |
| The first plan's sky | `kart_scene_test` |
| The map scaled by its width only | `kart_scene_test` |
| The rivals' line from the other track | the hash, tried while planning, natively |
| `main.c` starts the race on the wrong track | `kart_rivals_frames` in RPCS3: other times and hash `1c3f6ef996ce1da2` in race 4, the first three races unchanged |

## Lanes run
**The complete run**, on commit `a3dcba6` (with 048 from `main`): `bash tools/lanes-container.sh --whole 'bash tools/checks.sh 049-second-track'`, with the private words. It passed the first time, in about 18 minutes. Its last lines:

```
slowest: tests-tools 987 s, ps3-emulator/kart_frames 258 s, ps3-emulator/kart_rivals_frames 257 s
host: 63 passed (59 + 4), 18 by exit code only
big-endian: 43 passed (42 + 1), 7 by exit code only
ps3-emulator: 3 passed (14 + 0); left out by PS3_TESTS: basics3d_frames heap_budget hello_frames input_frames lane_selftest saves_disk split_frames sprites_frames triangle_frames xlat_cthreads xlat_cthreads_lse
switch-ps3-emulator: NOT RUN, the plan's lanes: line does not name it (12 tests)
switch-host: NOT RUN, the plan's lanes: line does not name it (14 tests)
ALL CHECKS PASSED
```

**Before it, while building the ticket.** Through `tools/lanes-container.sh` with 3 processors, emulator tests one at a time with the lane's own limit of 60 s. Only the kart racer's tests: no other test reads a changed file.
- host: `bash tools/host-lane.sh <tests/host/kart_*>` - 13 passed, 0 failed, each inside the lane's 10 s
- big-endian: `bash tools/big-endian-lane.sh <tests/big-endian/kart_*.c>` - 4 passed, 0 failed
- ps3-emulator: `bash tools/ps3-emulator-lane.sh tests/ps3-emulator/<test>` - `kart_rivals_frames`, `kart_frames` and `kart_packs_frames` passed. The first run of `kart_rivals_frames` failed as expected: it had
  no recorded fourth race yet. Its output was recorded after its hash was the host's, and the next run passed.
- normal build: `make pkg` in a temporary folder - built, no warnings
- `ticket_before` of the ticket's `checks.sh` - no failure. `ticket_after` and `tools/checks.sh` itself were not run then: they belong to the complete run.

**By hand, outside the lanes.** The select's own code from `main.c`, built natively with simulated pads: 2,000 selects with 1 to 4 pads, pads that join, and random presses. 20,813 presses of Triangle counted,
1,991 races started, and the track was always the right one. `add_text` never ran out of room: at most 574 characters of 1,200.

## Known gaps / doubts
- Nobody has seen the new pictures on a PS3 or in RPCS3: headless RPCS3 draws nothing. The pictures for the owner are drawn on the Mac, from the code of `scene.c` and `main.c` and the default pack's karts.
- No lane runs the select or the main loop of the normal build (backlog, "From 047"). Only the rule for the track is tested in a lane; that `main.c` asks it is checked by its text.
- The frame time is not measured. COPPER QUARRY draws 18 % more track vertices a view.
- At 720x480 with 3 or 4 views the lines below the track's name lie over the panel under them, as before, and the last player's track name lies partly under the frame counter, as the pack's name did.
- The 60 s rule cuts off slow players more often on the new track (table above). For the backlog.
- `docs/plan.md`, the backlog and the version are left to the coordinator.

## Round 1 fixes
The fix plan of `04-triage.md`, and nothing else. No expected output and no race hash changed; the game's code changed only in one comment.
- `kart_scene_test` has 46 checks now. New: the ground reaches every corner of the track's world; the kerbs lie on the asphalt and along its edges; the finish line lies across the track at point 0;
  dot 0 of the map is at the right x and y, on the tall copies of the tracks too.
- The head comment of `kart_cuts_test` says that cuts over the finish line are left out. The reviewer tried them: none is faster than the road.
- The comment above `layout_select`, the low views in `docs/kart.md` (720x480 and 720x576) and the long comment line in the rivals' test Makefile are put right.

The review's four faults, planted again one at a time in copies, with the ten kart host tests run natively. A copy without a fault passed them all.

| Fault | Caught by |
|---|---|
| The map upside down | `kart_scene_test`: dot 0 |
| The finish line drawn at point 1 | `kart_scene_test`: the finish line |
| The kerbs outside the asphalt | `kart_scene_test`: the kerbs lie on the asphalt |
| The ground smaller than the track's world (by 5 units a side) | `kart_scene_test`: the ground |

Run again, in one container with 3 processors:
- host: `kart_scene_test` and `kart_cuts_test` - 2 passed, 0 failed
- ps3-emulator: `kart_rivals_frames`, `kart_frames` and `kart_packs_frames`, one at a time - each passed with the lane's own limit
- normal build: `make pkg` in a temporary folder - built, no warnings
- `ticket_before` - no failure
- Not run: the big-endian lane, since none of its tests reads a changed file, and the complete run with `ticket_after`, which came after the commit ("Lanes run").

## Owner's checklist and results
RPCS3 with the keyboard is enough for 1 to 4. Triangle is V in RPCS3's default keyboard setup (from memory, not checked).
1. In the select, Triangle changes the track, and the name and the map can be read (the map's dots are 2 pixels wide).
   Result:
   Log or screenshot:
2. One race on COPPER QUARRY: does it feel different from the first track? Are the two tight parts fun, or too hard with a keyboard? Is the rest dull?
   Result:
   Log or screenshot:
3. The colours: can the road, the kerbs, all four karts with their dark tyres, and the white and yellow text be seen well?
   Result:
   Log or screenshot:
4. After the race START goes to the select with the same track. Change to HAYFIELD: it looks and drives as before. Write down the frame time on both tracks.
   Result:
   Log or screenshot:
5. Real PS3 (HEN), when it is used next: one race on the new track.
   Result:
   Log or screenshot:
