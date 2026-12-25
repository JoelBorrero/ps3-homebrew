---
verdict: APPROVE
round: 1
---
# Code review

I found no way to break a race. 0 blockers, 0 majors, 3 minors, 6 nits. Minor 1 leaves one acceptance criterion only partly met; I would fix it
before the complete run.

## Lanes run again
In one container with 3 processors, the emulator tests one at a time. The repo's files were the same before and after.
- host: `bash tools/host-lane.sh tests/host/kart_{bot,levels,lineup,replay,laps,track,trig,pack}_test.c` - 8 passed, 0 failed. The three new tests also
  give their expected output on ARM64 with UBSan.
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/kart_{bot,replay}.c` - 2 passed, 0 failed.
- ps3-emulator: `bash tools/ps3-emulator-lane.sh tests/ps3-emulator/<test>` - `kart_rivals_frames`, `kart_frames` and `kart_packs_frames` PASS, with the
  lane's limit of 60 s.
- Not run: the complete `tools/checks.sh`, as told, and the other tests of the lanes.

## Can a player meet a race that breaks?
No case found. I did more than read `main.c`: I cut its functions and the normal build's part of the main loop out unchanged, and ran them natively with fake pads and the real
`input.c`, `lineup.c`, `bot.c` and race, with ASan and UBSan. Drawing, sound and the clock were stubs, so this shows no picture and no real pad.

| Path | Result |
|---|---|
| 1, 2, 3 and 4 players drive a whole race, then START | right views, pads and drivers; one START goes to the select |
| 1 player stands still | the rivals finish, the race ends 3,600 ticks after the first of them |
| A pad joins the countdown | it takes kart 2 and its last driver (also one from another pack), the countdown runs on |
| That pad leaves in the race and returns | the kart stops, then drives on with the same pad and view |
| A pad connects after GO | no change in this race; it is a player in the next select. Its START pauses, as before 047 |
| 1 of 2 pads is pulled out for good | after the other's finish START pauses until the 60 s are over, then goes to the select with 1 player. As planned |
| No pad at the start, then pads 3 and 4 | they become players 1 and 2 |
| A pad joins while the countdown is paused | it joins on resume |
| The only pad is swapped in the countdown, and the old one comes back | the new pad is player 1, the old one player 2 |
| 400 random runs of 9,000 frames (pads come and go, START, 0 to 5 ticks a frame) | 282 returns to the select, none early; no player moved, no pad twice, no rival with a taken driver, no race longer than 60 s after the first finish |

With 4 players nobody finishes if nobody drives, so that race never ends by itself. That was so before 047, and START still pauses.
The old replay has 4 players, so `bots_drive` writes nothing there. The packs test passes, and a rival always gets one of the first free drivers.

## Plan conformance
- Acceptance criteria met / missed: all met, but "A diagonal push of the stick is one press" only in part (minor 1).
- Out-of-scope changes: none. No new third-party file. The word list finds nothing in the changed and new files.
- Owner's checks: open. They do not block the verdict.

## Findings
### [minor] A stick held on the diagonal changes the driver and the level again and again
- Where: `apps/kart/source/main.c:775`; `docs/kart.md:55`; the test at `tests/host/kart_lineup_test.c:147` looks at single positions only
- Failing scenario: in the select a player holds the stick at about 45 degrees. A stick trembles by one step of 256, so the larger axis changes, and each change of
  direction counts as a new press. With raw values of 227 to 229 on both axes, one second (60 frames) gives 41 changes of driver or level; one is right. Before 047 the
  same push gave one change. The player sees it and can correct it, and no race is harmed, so it is minor.
- Suggested fix: count a press only when the stick was in the centre: `stick_dir[i] == LINEUP_CENTRE ? dir : LINEUP_CENTRE`. I tried it: 1 change, and all paths above
  stay right. Put the step (last direction, new direction, press) in `lineup.c`, so that `kart_lineup` can test a trembling diagonal.

### [minor] Only the hashes check that rivals take the short way round
- Where: `game/kart/src/bot.c:161` and `bots_init`; `tests/host/kart_bot_test.c`
- Failing scenario: `b->line[i] = -s` (rivals take the outside of each bend), or no line at all. Every named check of the three tests passes; only printed numbers and hashes differ.
  `docs/kart.md` tells the person who tunes the table to record exactly those again. So a fault that comes in together with a tuning is recorded as right.
- Suggested fix: one check in `kart_bot`: the closed line through the control points moved by `line` is shorter than the centre line, and no `line` is beyond `BOT_EDGE`.

### [minor] `docs/kart.md` conflicts with main
- Where: `docs/kart.md:37`; the report's "Its changes ... are in other places than mine" is wrong for this file
- Failing scenario: a three-way merge with `origin/main` stops with one conflict, in the paragraph on the replay build. Both sides changed the same line.
- Suggested fix: keep both sentences (045's "For the owner, both builds ..." and 047's rivals test build). `apps/kart/Makefile` merges cleanly.

### [nit] The cost is a mean
- Where: `02-impl-report.md`, "Three rivals"; `checks.sh`, the cost part
- 855 instructions a tick is right as a mean of 600 ticks. The rivals decide on different ticks, so the four kinds of tick take 73, 1,115, 1,148 and 1,165. All are below
  2,000. Say "on average, at most about 1,170".

### [nit] A rival that never finishes counts as slow
- Where: `tests/host/kart_levels_test.c:65`. An unfinished rival gets 12,000 ticks, which helps "easy is slower than normal". `kart_bot` would catch such a rival. A check here is one line.

### [nit] The doc's table leaves out who was cut off
- Where: `docs/kart.md`, "Rivals". 110.7 s for the last model is the mean of the 59 of 60 races that it finished. The report says so, the doc does not.

### [nit] `levels.c` ends with 0 after `NOT FINISHED`
- Where: `tests/kart/levels.c`. It is run by hand, so the line is seen.

### [nit] `count` in `checks.sh` is a global function
- Where: `.pipeline/047-kart-rivals/checks.sh`. Harmless: `tools/checks.sh` reads the file in a shell of its own.

### [nit] An early START leaves no `kart: race over` on the TTY
- Where: `apps/kart/source/main.c`, `begin_select`. A log then shows a race without an end. One sentence in the doc's "TTY" is enough.

## Faults I planted
20 faults, each alone in a copy, run natively with the three new host tests. None is in the report's table. "Output only" means that no named check failed, only the
expected output differed.

| Fault | Caught by |
|---|---|
| Line mirrored; share of the line ignored | output only (minor 2) |
| Closing speed not held at 0; an oncoming kart's direction ignored | output only |
| A side off the road costs nothing; the kart's own side not counted | output only |
| All rivals decide on one tick | output only |
| The seed does not deal the paces; the lap's part changes 8 times a lap; the same noise for all karts; no offset; rivals brake | `kart_levels` (passes) |
| Noise only positive | `kart_levels` (levels, passes) |
| Normal uses hard's table | `kart_levels` (levels) |
| Karts 20 units behind count as near | `kart_levels` (contacts) |
| A stand-in is not replaced; the last player is not asked; a joining player always gets the rival's driver; a join in the select keeps the old choice; seconds left after the race | `kart_lineup` |

So the tests catch all 20, 7 of them through the output alone. For those other than the line I ask for no new test: they change how well a rival drives, not whether it finishes.

What no test can catch, since the lanes never compile it: everything in the normal build's loop, such as a constant seed, START that asks for all 4 karts, `pads[p]` in place
of `pads[lineup.pad[p]]`, or the level's direction. I read these lines and ran them as above; they are right today.

## Checked and found right
- **Determinism.** Integers only, products in 64 bits, unsigned noise, no shift of a negative value, no bytes of a number read. Same hashes on ARM64, x86-64, big-endian
  PowerPC and in RPCS3.
- **The other seed for the test's players** is sound and needed: with the same seed, `first` 0 would write the same inputs. The test goes through the same `tick`, `start_race`,
  `join_race`, events and drawing calls as the normal build. It differs in where inputs and pads come from, the ticks a frame, the audio port, and no select.
- **Numbers.** `levels.c` prints every number of the report's two tables and the doc's again. 855 is confirmed.
- **Limits.** `kart_levels` and `kart_lineup` have real limits; 13 of my faults broke a named one. The seven others rest on recorded output.
- **044 to 046.** `tools/checks.sh` did not change in 045. `package.sh` accepts the new build's title. The base is a commit of `origin/main`.
- **Size.** Nothing to cut.

## Still open
- The one complete run of `tools/checks.sh 047-kart-rivals`, with main merged in and `base_sha` moved. Does not block.
- The owner's play: the level line, the results, `TIME LEFT`, a real second pad, fun, and the frame time. Does not block.
