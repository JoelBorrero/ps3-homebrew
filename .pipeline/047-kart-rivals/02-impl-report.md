---
status: awaiting-owner
round: 1
---
# Implementation report

Every race now has 4 karts. `game/kart/src/bot.c` drives those without a player, `lineup.c` decides who drives which kart, and `main.c` has the
level in the select, joining, the seconds left, the results and the early START. All findings of the plan review are folded into the plan.

## Done (map to acceptance criteria)
- [x] 4 karts for 1 to 4 players: `race_init(..., RACE_MAX_KARTS)` is the only call in `main.c`, and `tick` has the only `bots_drive(&rivals, ...)`
      (`checks.sh` counts it). `kart_bot` checks that inputs below `first` stay, for `first` 0 to 4. The emulator test fails on
      both faults of M3 (last rows of the fault table).
- [x] Rivals always finish: `kart_bot`, 5 kinds of odd players, 1 to 3 players, 3 levels; 12 starts of 4 karts from any place (one on a single point, one exactly
      backwards at full speed); 3 races with a push and a turn every 1.5 s. None failed.
- [x] Levels (`kart_levels`, seeds 0 to 11, casual model): means 82.0, 66.0 and 60.4 s, so 16.0 and 5.6 s apart. Fastest rival 57.6 s. The order among rivals
      changes 1.6, 1.6 and 1.8 times a race with a parked player. 160 contacts a race. The same seed gives the same expected output in every run.
- [x] A rival just behind the line steers round a kart just past it: `kart_bot`, both ways across the line.
- [x] `kart.c`, `race.c`, `track.c`, `replay.c`, `trig_table.c` and their headers are the base's (`checks.sh` compares them).
- [x] The three hashes are equal in `kart_bot` on x86-64 and big-endian PowerPC and in `kart_rivals_frames` in RPCS3 (also native on ARM64):
      `7a3becfe23b20413`, `ca11f7d19631ca81`, `8173dcdb95b4bc66`.
- [x] The replay, its hash and the two older expected outputs are the base's. `kart_frames` and `kart_packs_frames` pass.
- [x] `lineup.c`: `kart_lineup`, 33,324 checks: every set of pads before and after, in the select and in the countdown; every number of players with every choice
      among 6 drivers; a diagonal push is one press.
- [x] Three rivals: **855 instructions a tick** on average, at most about 1,170 (limit 2,000). The command is the `cost` part of `checks.sh`: `powerpc64-linux-gnu-gcc -std=c11 -O2
      -mcpu=cell -static`, then `qemu-ppc64 -one-insn-per-tb -d exec`, counting `Trace` lines. It runs 600 ticks with `bots_drive` called once and
      twice a tick; both races are the same, so the difference is the rule alone. The start of a race costs about 385,000 once (the same way,
      with and without `bots_init`).

## The levels, with times and places
60 races for each number, printed by `tests/kart/levels.c`. Seconds.

| Level | Paces | 1st, 2nd, 3rd rival, mean | Fastest to slowest | Flying laps |
|---|---|---|---|---|
| Easy | 24.5, 22.5, 20 | 73.0, 79.5, 90.5 | 67.7 to 99.5 | 21.5 to 34.5 |
| Normal | 28.5, 27.2, 26 | 62.0, 65.1, 69.0 | 59.4 to 74.1 | 19.2 to 25.3 |
| Hard | 30.5, 29.8, 29 | 59.0, 60.0, 61.4 | 57.6 to 64.1 | 18.9 to 21.7 |

| Model of a player | Its race on easy | Places 1 to 4 on easy | on normal | on hard | A rival within 50 units in laps 2 and 3, on easy |
|---|---|---|---|---|---|
| Expert | 57.9 | 60, 0, 0, 0 | 60, 0, 0, 0 | 60, 0, 0, 0 | 0 % |
| Good | 60.0 | 60, 0, 0, 0 | 58, 2, 0, 0 | 15, 28, 15, 2 | 0 % |
| Casual | 64.3 | 60, 0, 0, 0 | 5, 37, 16, 2 | 0, 0, 1, 59 | 5 % |
| Beginner | 76.7 | 7, 44, 9, 0 | 0, 0, 0, 60 | 0, 0, 0, 60 | 74 % |
| Beginner, slips of 0.5 s every 8 s | 86.5 | 0, 4, 43, 13 | 0, 0, 0, 60 | 0, 0, 0, 60 | 56 % |
| Beginner, slips of 0.75 s every 5 s | 110.7 | 0, 0, 0, 60 | 0, 0, 0, 60 | 0, 0, 0, 60 | 7 % |

- My slips cost the models more than the review's did (86.5 and 110.7 s, there 83 and 94), so the places are worse too. Both rates are guesses.
- The race ends 60 s after the first finisher. That cut off the last model in 1 of 60 races on easy, 6 on normal and 12 on hard.
- The review's count of passes takes every change of order. Counting only a new leader who gets 2 units ahead, it is 0.7, 1.0 and 0.9 a race (60 seeds, parked
  player). So about half of the changes are two karts side by side.

## Planted faults
Each alone, in a copy. All but the last two rows ran natively with the three new host tests, the last two in RPCS3. "Hash" means that only the expected output differed.

| Fault | Caught by |
|---|---|
| Steers to the wrong side | `kart_bot` (nobody finishes), `kart_levels` |
| One level for all | `kart_levels` (easy and normal not apart) |
| No pace limit | `kart_levels` (not apart, no passes) |
| Seed ignored | `kart_levels` (passes, contacts) |
| Does not steer round karts | `kart_bot` (all three steering checks), `kart_levels` (contacts, passes) |
| A taken side counts as free, or a free one as taken | `kart_bot` (steering checks), `kart_levels` |
| The cost of a taken side with the wrong sign | hash only at first; the check "the free side, not the nearer one" was added for this kind of fault |
| No wrap at the line, ahead; the same behind | `kart_bot` (just across the line; just behind the line) |
| A decision every 8 ticks | `kart_levels` (passes), hash |
| No part of the pace per lap (M1) | `kart_levels` (passes) |
| `bots_drive` writes from kart 0 on | `kart_bot` (players' inputs) |
| `bots_drive` starts one kart late | `kart_bot` |
| Aims up to 7 units from the centre | `kart_bot` (nobody finishes) |
| A rival gets a player's driver; rivals get fixed drivers | `kart_lineup` |
| A join moves players to other pads | `kart_lineup` |
| A join does not change the number of players | `kart_lineup` |
| A joining player takes a driver that another kart has | `kart_lineup` |
| "All players finished" also waits for rivals | `kart_lineup` |
| The seconds left rounded down | `kart_lineup` |
| A diagonal push counts as sideways and as up | `kart_lineup` |
| The start changes the choice of players who left | `kart_lineup` |
| `tick` in `main.c` calls `bots_drive` with `first` 0 (M3) | `kart_rivals_frames`: all three hashes differ |
| A pad that joins the countdown does not change the number of players (M3) | `kart_rivals_frames`: `kart: players`, and the hash of race 2 |


## Deviations from plan (and why)
- **The test build's players have another seed than the rivals.** The review expected the same rule and unchanged hashes. Then `first` 0 in `tick` would give the
  same inputs, and no test could see it. The hashes are therefore new. The plan says so.
- **`kart_levels`** is a second host test, as m6 allows. Passes are counted with a parked player, as the review did. With the casual model, 12 seeds give 0.9 on easy.
- **`tests/kart/levels.c` and `tests/kart/models.h`** are new files that the draft did not list: the level table must be printed again after each tuning.
- **Byte order:** no fault was planted that reads the noise through bytes. `bot.c` never looks at a number's bytes; the big-endian lane compares the hashes.
- **m4:** documented, not changed. Leaving out the padding would not help a pack whose driver has a name of 16 characters.

## Lanes run
While working, in the lanes container; the emulator tests one at a time.
- host: `bash tools/host-lane.sh tests/host/kart_{bot,levels,lineup,replay,laps,track,trig,pack}_test.c` - 8 passed, 0 failed. The three new ones take 0.5, 0.5
  and 0.04 s.
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/kart_{bot,replay}.c` - 2 passed, 0 failed.
- `ticket_before` of `checks.sh` - no failure (UBSan, no float registers, equal hashes, cost).
- Builds with `-Werror`: the normal one, `KART_RIVALS_TEST=1`, `KART_REPLAY=1` and `KART_PACKS_TEST=1` - all four built.
- ps3-emulator: `bash tools/ps3-emulator-lane.sh tests/ps3-emulator/<test>`, with the lane's own limit of 60 s:
  - `kart_frames` - PASS. `kart_packs_frames` - PASS.
  - `kart_rivals_frames` - the first run FAILED on one line: `sounds finished 30`, and I had written 36. I had predicted the whole output from the native race and
    counted sounds that start. The program counts sounds that have ended, and the 6 of the last three finishes still play when it exits. `kart_frames` does the same
    (16 of its 20). With 30 in the expected output: PASS. Every other line was as predicted. The emulator part takes 23 and 25 s of the 60 s, on a quiet Mac.

**Complete run**, after the round 1 fixes and the merge of main with 045, at `40050e0`: the first run passed, in 20 min 16 s.
`bash tools/lanes-container.sh --whole 'bash tools/checks.sh 047-kart-rivals'` ended with:
```
slowest: tests-tools 1167 s, ps3-emulator/xlat_cthreads 240 s, ps3-emulator/xlat_cthreads_lse 231 s
host: 58 passed (55 + 3), 16 by exit code only
big-endian: 41 passed (40 + 1), 7 by exit code only
ps3-emulator: 14 passed (13 + 1)
switch-ps3-emulator: NOT RUN, the plan's lanes: line does not name it (11 tests)
switch-host: NOT RUN, the plan's lanes: line does not name it (13 tests)
ALL CHECKS PASSED
```


## Known gaps / doubts
- Nobody has seen the select's new line, joining, `TIME LEFT`, the results or the early START. Headless RPCS3 has no pads and no picture. `lineup.c` holds the
  decisions behind them and is tested; their calls in `main.c` were read only.
- Fun, and the level for a real beginner: only the owner's play can tell. A player like the last model is alone at the back, also on easy.
- On hard the three rivals drive close together.
- The frame time on a real PS3, and of the results with 4 players.
- 045 is not in this branch. Its change to `docs/kart.md` conflicts with mine in one place, the replay build; the
  coordinator keeps both sentences at the merge.

## Round 1 fixes
The fix plan of `04-triage.md`, and nothing else. The three race hashes are the same as before.
1. **Stick:** the step is now `lineup_stick_press` in `lineup.c`, and `main.c` calls it. A press counts only when the stick was in the centre. `kart_lineup` has 4
   new checks: a trembling diagonal is one press in 60 frames, letting go is none, a new push after the centre counts, holding does not.
2. **Line:** `kart_bot` checks by name, on the host and big-endian, that the rivals' closed line is shorter than the centre line, and that no entry is beyond
   `BOT_EDGE`. Both read the table `bots_init` makes, not the path driven: a sign turned round where the table is read (`line_at`) still fails by the recorded
   output only.
3. **Nits:** the cost sentence above; `kart_levels` checks "every rival finished"; `docs/kart.md` says how often the last model is cut off, and that an early START
   leaves no `kart: race over`.

| Planted fault | Fails |
|---|---|
| The old stick rule | `kart_lineup`: "a trembling diagonal is one press in 60 frames" |
| The table mirrored | `kart_bot`: "the rivals' line is shorter than the centre line" |
| No line at all (every entry 0) | `kart_bot`: the same check |
| No limit at `BOT_EDGE` | `kart_bot`: "the rivals' line stays within BOT_EDGE of the centre line" |
| The sign turned in `line_at` | `kart_bot` and `kart_levels`, recorded output only |

Run again after the fixes, in the lanes container: the 8 host tests and the 2 big-endian tests passed; `ticket_before` had no failure (855 instructions a tick);
the normal PS3 build succeeded; `kart_rivals_frames`, `kart_frames` and `kart_packs_frames` passed one at a time within 60 s. The three test builds were
built again by the emulator tests. The expected files changed only by the new `ok` lines and the count of
`kart_lineup` (33,324 to 33,328).

Known gap: a stick that trembles exactly at the edge of the centre can still press more than once. It did so before this ticket.

## Owner's checklist and results
RPCS3 with the keyboard is enough for 1 to 5.
1. **Before any practice:** one race on easy. Write down your place and time.
   Result:
   Log or screenshot:
2. In the driver select, up and down change the rivals' level. The line can be read.
   Result:
   Log or screenshot:
3. One race on each level, with place and time. Which one is close? Do rivals pass you, and do you pass them? Do they look like drivers, or like a queue?
   Result:
   Log or screenshot:
4. Stand still on the grid, then drive the wrong way. Do rivals get round you? Later in that race: does `TIME LEFT` count down?
   Result:
   Log or screenshot:
5. The results: 4 places, names and times. START after your own finish goes to the select, also while rivals drive. The frame time in the race and on the results, next to the old
   23 to 25 ms.
   Result:
   Log or screenshot:
6. With a second controller: connect it during the countdown. It takes over a rival's kart and gets its own view.
   Result:
   Log or screenshot:
7. Real PS3 (HEN), when there is one: one race with 1 view. Does it hold the speed of the old game?
   Result:
   Log or screenshot:
