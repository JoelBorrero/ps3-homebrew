---
verdict: APPROVE
round: 1
---
# Code review

No player can see something wrong, or race on another level than the one the screen names, in anything I traced or ran. 0 blockers, 0 majors, 3 minors, 6 nits. None needs a new round.

"Measured" is mine: native runs on copies of `d840d5f`, unless a lane is named.

## Lanes run again
In the lanes container, 2 processors, both lanes side by side, on a clone of the commit.
- host: `bash tools/host-lane.sh tests/host/kart_*_test.c tests/host/kart_default_pack` - 15 passed, 0 failed, 92 s
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/kart_*.c` - 5 passed, 0 failed, 54 s
- ps3-emulator: not run by me. The race lines, hashes and 411 frames of `kart_rivals_frames.expected` are the same in a native run of the program's loop. Only `sounds finished 41` rests on the implementer's run.
- `checks.sh`: `ticket_before` passes on the commit. `ticket_after` needs a complete run.

## Plan conformance
- Acceptance criteria met / missed: all met, as far as they can be seen without a screen.
- Out-of-scope changes: none in the code. The summaries in the diff are the coordinator's commit `0bbd3d0`.
- Owner's checks: all open. They do not block the verdict.

## Is the named level the real one?
- **By hand.** `level` changes in one place in the normal build, `select_step`. `start_race` gives the same value to `bots_init`, and the texts and the TTY read it again. Nothing writes it between the start of a race and the next select, so the countdown, the results and the select after START all name the level that was driven.
- **Up and Cross in one frame** by the last player: the level changes first, then the race starts on it.
- **A fourth player** hides the line at once, also in the countdown, and the level is kept for the next select. A pad that drops does not take its player away before the next select, so the line does not come back in the middle.
- **Pause:** the level stays under the number and under GO. No pad joins while the countdown is paused, as before.
- **One player finished, others drive:** no results and no level yet. **All players finished, rivals still drive:** results with the level, open times as `-:--.--`.
- **By machine.** The real `select_step`, `layout_select` and `layout_text`, cut out of `main.c`, ran against a second model of the rules: 296,986 select frames and 4,000 races with random pads, sticks, D-pads, joins, drops, confirms and pauses, with the address and undefined sanitizers. 23,440 changes of the level, 0 wrong.
- **Replay build:** 4 players, so `layout_text` adds nothing. `kart_frames.expected`, the race hash and the replay's sound hash are the base's.

## Checked and found right
- **Texts.** I drew the select, ready, countdown, pause, GO, `TIME LEFT` and results from the final code with 1 to 3 views at 1280x720 and 720x480, and looked at them. No new text overlaps another or leaves its view, also at 720x576 and with names of 16 letters. What still overlaps at 480 lines did so before.
- **Buffers.** At most 707 quads of 1,204 are used, with the longest names and all views. `level_line` needs 14 bytes of 24.
- **The table.** `levels.c` gives every number of the report and of both tables in `docs/kart.md`. With 60 seeds of my own (40000 on) the beginner on easy is 41, 19, 0, 0 and 42, 18, 0, 0; with slips of 0.5 s 2, 42, 15, 1 and 3, 39, 18, 0. On normal the casual model is 16, 44, 0, 0 and 24, 35, 1, 0, and the beginner is not last in 20 and 27.
- **Limits.** The longest race has 8,303 ticks, `TOO_LONG` is 12,000. The two levels tests take 1.0 and 1.1 s in the container, the lane allows 10.
- **Expected files.** Each change has its reason. The third race of `kart_bot` has hard rivals, but its players are driven by the normal row, so its hash changes too. The `hard:` lines are the base's.
- **54 ticks a frame.** 3, 2, 1 and GO are each still drawn, the join still falls in the countdown, and the last frame of each race is drawn. Seven frames fewer; no check is lost.

## Planted faults
| Fault | Caught by |
|---|---|
| The old easy row; the old normal row | the levels tests, both tracks |
| Easy as a row between easy and normal (27, 24, 21.5) | the levels tests, both tracks |
| The race always starts on easy | not `checks.sh`; `kart_rivals_frames` by its hashes (reasoned, not run) |
| The names EASY and NORMAL swapped | not `checks.sh`; `kart_rivals_frames` by its TTY lines (reasoned, not run) |
| The level only under the number, not under GO | `checks.sh` |
| Up and down swapped; left and right swapped | **nothing** |
| The level goes back to EASY at each select | **nothing** |
| High views of the select show no level | **nothing** |
| The level also shown with 4 players | **nothing** |
| `main.c` does not pass `ready` on for the level | **nothing** |
| GO never goes away; `RACE OVER` drawn over the level | **nothing** |

## Findings
### [minor] The levels tests refuse the tables that the owner's check 2 may ask for
- Where: `tests/host/kart_levels_test.c:7` ("What it checks holds for any sensible table"), `:122`, `:132`, `:133`; `tests/host/kart_levels_track2_test.c:6`; `01-plan.md`, check 2
- Failing scenario: the owner wins with nobody in sight, and the plan's milder table goes in (23.7, 21.2, 19.0, swing 3.0). Measured: the beginner wins 5 of 12 on HAYFIELD, 6 are asked for. On COPPER QUARRY the slips check fails too (5 of 12), and so does "200 contacts a race or fewer".
  The other way, a slower table (22.5, 19.5, 17.5) fails "every rival finished" on COPPER QUARRY, because the casual model wins and the 60 s cut off the last rival. Today's table passes that check with 0.6 s to spare.
- Suggested fix: nothing for this table. Say in the header that the beginner's checks and "every rival finished" are close to today's table, and tell the owner that another table also means new limits. 4 of 12 in place of 6 in both beginner checks still fails the old row (2 and 3 wins; 0 and 1 with slips). The contacts and the cut-off stay to be looked at then.

### [minor] "Third place is usual there at first" is not what the tables say
- Where: `docs/kart.md:221`; `01-plan.md`, check 5
- Failing scenario: a player like the beginner wins on easy, tries normal, and is last: 43 of 60 on HAYFIELD and 35 of 60 on COPPER QUARRY, in the tables just above the sentence. The owner drives like that model, would read "3rd is expected", and report normal as too hard. Third is usual only for a player who already wins every race on easy.
- Suggested fix: "a beginner is third or last there, and third is usual for one who always wins on easy". The same in check 5 before the owner plays.

### [minor] Eight faults in what the player sees pass every check
- Where: `.pipeline/058-easier-rivals/checks.sh:39-48`, `apps/kart/source/main.c:707`, `:850`, `:880`
- Failing scenario: `press[p] == LINEUP_UP ? -1` makes Up easier; all lanes and `checks.sh` pass. The same holds for the other rows marked "nothing" above. The code is right today: my random run counts thousands of wrong frames for five of them (up and down, high views, 4 players, `ready`, GO that stays) and 0 for the commit.
- Suggested fix: no new round. Two cheap lines in `checks.sh`: one for the `harder[p]` line and one for the `UP DOWN: ` drawing call. The owner's checks 1 and 4 cover most of the rest; add "Up gives NORMAL" and "after the race the select still shows the level" to them.

### [nit] `checks.sh` fails on harmless changes
- Where: `.pipeline/058-easier-rivals/checks.sh:39-48`
- A comment behind the line, another name for `rivals_text`, or `cy + 14` each give "does not show the level". The message would mislead, but the file goes away at close.

### [nit] The thumps of 052 are given without their date
- Where: `docs/kart.md:280-281`
- "2 of 130,872 touches in 480 races" was measured in 052 with the old table. I could not repeat that run, since its players are not written down. With my own 480 races (1 to 4 model players, all levels, both tracks) there were 77,780 ticks with a contact and 0 missed, and 78,300 and 0 with the old table. Add "measured in 052, with the table of that time".

### [nit] `lineup.c` in the file table still names only the track
- Where: `docs/kart.md:247`: "who may change the track". It now also has the level.

### [nit] "About 1 race of 15" is nearer to 1 in 20
- Where: `docs/kart.md:225`. Measured for the expert: 7 races of 120 with seeds 0 to 119, and 4 of 100 with seeds 50000 on.

### [nit] The 139 s on easy hold only when a rival finishes first
- Where: `docs/kart.md:105`. On the new easy the beginner wins 2 races of 3, so the 60 s often start at the player's own finish. Before, that was rare.

### [nit] One comment line is 136 wide
- Where: `game/kart/include/kart/lineup.h:2`. Its neighbours stop near 120. Nothing else in the change looks unneeded.

## Open
- The complete run of `checks.sh`, with the PS3 build and the three emulator tests.
- The owner's five checks. Only check 2 can say whether a real person finds easy easy.
- The texts on an RSX: my pictures come from the real layout code, not from the console's.
- The private word list against this file: the coordinator has it.
