---
status: awaiting-owner
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] **The level table** is the plan's. The `hard:` lines of both `kart_levels` outputs are the base's.
- [x] **Easy, `levels.c`, HAYFIELD and COPPER QUARRY, 60 races each:** the beginner is 40, 20, 0, 0 and 47, 13, 0, 0. With slips of 0.5 s 4, 41, 14, 1 and 2, 38, 20, 0. A rival is within 50 units 57 % and 42 % of the time.
- [x] **Normal, `levels.c`:** the casual model is 16, 43, 1, 0 and 27, 32, 1, 0. The beginner is not last in 17 and 25.
- [x] **`kart_levels_test`, both tracks:** the three new checks fail with the old table (seen before the table changed) and pass with the new one: 9 and 11, 10 and 11, 5 and 8.
- [x] **Older checks** of the kart tests pass natively, with their limits unchanged.
- [x] **The select:** EASY first, up and down stop at the ends, a confirmed player and 4 players change nothing. `kart_lineup_test` has the rule; `select_step` of `main.c` ran natively with simulated pads, D-pad and stick.
- [x] **The texts:** `RIVALS <level>` in every view in the countdown and the results with 1 to 3 players, not with 4. No new text overlaps another or leaves its view at 1280x720, 720x480 and 720x576, also with names of 16 letters and NORMAL.
- [x] **Low views of the select** show the level beside the portrait, inside the view.
- [x] **`kart_rivals_frames`** draws 411 frames (base 418) and prints the host's four hashes. Its expected file was not recorded from RPCS3: a native copy of the program's loop wrote it, and RPCS3 then printed the same on the first run.
  The same native program with the base's table and 48 ticks gives the base's expected file in full.

## Pictures
Drawn by `ui/run.sh`, which compiles the layout functions cut out of the final `main.c`; portraits are plain squares. In `/private/tmp/claude-501/ps3-058/ui/`: `sheet-720-1v.png`, `sheet-720-2v.png`, `sheet-720-3v.png`,
`sheet-480-1v.png`, `sheet-480-2v.png`, `sheet-480-3v.png` (select, countdown, results). Single pictures are in `ui/out/`. I looked at all six sheets. The new texts can be read in every one.
What overlaps at 720x480 did so before: `DRIVER` on the next panel, `RACE OVER` on `FINISHED`, wide results in quadrants, the last place on the frame counter.

## Planted faults
Each on a copy, then taken back.

| Fault | Caught by |
|---|---|
| 1. The old easy row | `kart_levels_test`, both tracks: the beginner's wins, and the slips |
| 2. The old normal row | `kart_levels_test`, both tracks: beginner on normal |
| 3. Swing 2.0 with 17.0 as the slowest pace | HAYFIELD: the passes. COPPER QUARRY: `every rival finished`, at once and not by a timeout |
| 4. The level goes round; ignores `ready`; works with 4 players | `kart_lineup_test`: 5, 4 and 2 failed |
| 5a. The preset NORMAL | `checks.sh` |
| 5b. No level in the countdown; 5c. none in the results | `checks.sh`, each for its own text, and the scratch program |
| 5d. No level in low views | `checks.sh` missed it at first: it looked for the text and not for the drawing call. Fixed, then caught |
| 5e. The directions read twice | `checks.sh`, and the simulated pads: the stick no longer changes the driver |

## Deviations from plan (and why)
- `kart_rivals_frames.expected` comes from the native prediction and not from a recording (above). None in the code. The findings m1 to m5 and the nits are in the plan and `checks.sh`.
- `docs/kart.md` also says what easy and normal are for, and corrects the lines the review named.

## Lanes run
### Complete run
`bash tools/lanes-container.sh --whole 'bash tools/checks.sh 058-easier-rivals'` with the word list, on `2da03bd`, 6 jobs at once: `ALL CHECKS PASSED` at the first try, 17 min 12 s. Two other containers ran on the Mac when it started.
```
tools tests: 4 passed (4 on the disk)
host: 69 passed (69 + 0), 18 by exit code only
big-endian: 46 passed (46 + 0), 7 by exit code only
ps3-emulator: 3 passed (15 + 0); left out by PS3_TESTS: basics3d_frames heap_budget hello_frames input_frames lane_selftest saves_disk split_frames sprites_frames ticker_thread triangle_frames xlat_cthreads xlat_cthreads_lse
switch-ps3-emulator: NOT RUN, the plan's lanes: line does not name it (15 tests)
switch-host: NOT RUN, the plan's lanes: line does not name it (18 tests)
ALL CHECKS PASSED
```
- Slowest jobs: `tests-tools/package_test.sh` 929 s, `tests-tools/lanes_test.sh` 684 s, `tests-tools/checks_test.sh` 543 s. The package of the kart racer took 152 s.
- Emulator jobs, side by side, build included: `kart_frames` 447 s, `kart_rivals_frames` 445 s, `kart_packs_frames` 440 s. The limit of 300 s counts the emulator alone, and none met it. All three took 191 to 287 s longer than one at a time (below), also the two whose
  program does the same work as before, so the load is the likely reason and not the ticket.

### Before the review
Kart tests only, in the lanes container on 2 processors, with two other workers on the Mac.
- host: `bash tools/host-lane.sh tests/host/kart_*_test.c tests/host/kart_default_pack` - 15 passed, 0 failed, 55 s (big-endian ran beside it)
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/kart_*.c` - 5 passed, 0 failed, 27 s
- ps3-emulator: `PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh tests/ps3-emulator/<test>`, one at a time, build included, 300 s as in `tools/checks.sh`:
  - `kart_rivals_frames` - 1 passed, 0 failed, 158 s (189 to 275 s in earlier runs, under other loads, so this is no proof of a gain)
  - `kart_frames` - 1 passed, 0 failed, 256 s
  - `kart_packs_frames` - 1 passed, 0 failed, 206 s
- The normal build, `make -C apps/kart` on a copy: exit 0, no warning, 80 s.
- `checks.sh`: `ticket_before` passes.
- Not lanes: the changed tests also pass natively with Apple clang, `-Wall -Wextra -Werror`; `kart_lineup_test` and `kart_levels_track2_test` pass with the address and undefined sanitizers.

## Round 1 fixes
The fix plan of `04-triage.md`. No limit, expected file or game code changed; `lineup.h` has a comment wrapped again.
- `docs/kart.md` and check 5: a beginner is third or last on normal, and third is usual for one who always wins on easy.
- The headers of both levels tests and check 2: another table may need new limits.
- `checks.sh`: a line for up and down, and one for the level in high views of the select. Checks 1 and 4 have the two new things to look at.
- The nits in `docs/kart.md`: the date of the thumps, `lineup.c` in the file table, 1 race in 20, and when the 139 s do not hold.

Run natively: both levels tests print their expected files, and `ticket_before` passes. Planted on a copy: "Up is easier" and "no level in high views", each caught by its new line. No lane and no complete run.

## Known gaps / doubts
- The other 12 emulator tests and the switch lanes did not run: they read no changed file.
- The texts were seen in pictures from the real layout code, not on an RSX. No lane sees them.
- The real select was compiled and its step ran with simulated pads, but nobody has used it with a real controller.
- `docs/kart.md` says that 2 of 130,872 thumps were missed in 480 races. That was measured in 052 with the old table and not again.
- The table rests on models and one measured race.

## Owner's checklist and results
RPCS3 with the keyboard is enough.
1. The first select says RIVALS EASY. Down stays on EASY, Up gives NORMAL.
   Result:
   Log or screenshot:
2. One whole race on EASY on each track, without practice: place and time. Is a rival near you, or is it lonely?
   1st or 2nd on both: the table stays. 3rd or worse on both: a slower table. A win with nobody in sight for most of the race: a milder one, paces 23.7, 21.2 and 19.0 with swing 3.0.
   Another table also means new limits in the two levels tests.
   Result:
   Log or screenshot:
3. Do the slowest rivals look like drivers, or silly?
   Result:
   Log or screenshot:
4. The level is seen in the countdown and in the results, and is not in the way. After the race the select still shows the level you chose.
   Result:
   Log or screenshot:
5. After an easy win, one race on NORMAL. A beginner is 3rd or last there, and 3rd is usual for one who always wins on EASY: neither is a sign that it is too hard. Not hopeless?
   Result:
   Log or screenshot:
