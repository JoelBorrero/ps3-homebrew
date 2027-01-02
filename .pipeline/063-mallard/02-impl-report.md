---
status: awaiting-owner
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `mallard_rules`, all that the plan lists. Starts are at least 44 pixels apart and below y 70.
- [x] Strength, means of 5 seeds of 100 rounds, EASY / NORMAL / HARD in percent:

  | Model | EASY | NORMAL | HARD |
  |---|---|---|---|
  | Clumsy | **60.2** | 0.2 | 0 |
  | Clumsy, taps 3 / 5 times a second | 90.2 / 78 | 8.4 / 3.4 | 0.2 / 0.2 |
  | Average | 100 | **75.4** | 2.6 |
  | Average, taps 3 / 5 times a second | 99.4 / 96.4 | 58.8 / 31.6 | 8.8 / 3.2 |
  | Slaps at once | 100 | 99.8 | **46.2** |

  Bold: the targets 50 to 70, 60 to 80, 30 to 50. The most that tapping gains: 30, 8.2 and 0.2 points for the clumsy one, 0, 0 and 6.2 for the average one. One tapper against three who slap at once: 0 of 50.
  Without people the longest jam is 2.4 s.
- [x] `mallard_match`: 19 cases with the game's own `main.c`, all that both criteria list.
- [x] The rules print the same lines on a big-endian CPU (QEMU) and with the sanitizers.
- [x] The short script: the same pictures and samples on x86-64 and in RPCS3.
- [x] A second start with the first one's files is silent (`xlat_mallard`). RPCS3 keeps MUSIC OFF too: a second run in the same folder gave the two pictures that show it as OFF.
- [x] Whole translated rounds, by the count: slowest picture 3.9 ms (one player), 4.1 ms (four), 3.8 ms (a match of 3 rounds); mean in play 2.4 to 2.6 ms. No missing call or instruction (`unsupported: 0`).
- [x] The diff of Hydra, libdragon's stand-in, the translator and the engine is empty.
- [x] `third_party/mallard/` is upstream's files and `UPSTREAM.md` only. The unpacked package holds our icon, the credits and the files of a second build.
- [x] `mallard_frames` in at most 100 s of its 300, without its build: 74, 82 and 81 s on a loaded Mac (the plan's 60 s were changed after this measurement). See "Known gaps".

## Deviations from plan (and why)
- **Ducks that jam.** The plan accepted jams of up to 42 s. They came from a fault of upstream's: two ducks that walk in the same step get into each other by a pixel, and then neither can walk. The patch lets a duck out of what
  it is already in (`is_inside`) and slide along corners. The plan's text and numbers are brought up to date.
- `.gitignore` has a line for `/apps/mallard/romfs/`, as Hydra has. `ports/mallard/main.h` and `port.h` are files that the plan does not name.
- A shared win says "A TIE!": "SHARED WIN!" was wider than the board.
- The head shakes by 2 pixels in a miss, not 1: it was hard to see.

## Lanes run
Before the code review, one by one. The complete run is below.
- native, Mac, clang: both host tests all right; the same with address and undefined-behaviour sanitizers.
- host, in the container: `bash tools/host-lane.sh tests/host/mallard_rules tests/host/mallard_match` - 2 passed, 0 failed.
- big-endian rules: same lines. The 19 files of `romfs.sha256`: same bytes on the Mac and in the container.
- `xlat_mallard`: runs in 1 s. Its ten pictures are the native program's, pixel for pixel.
- package, `tools/package.sh --build`: built.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_mallard` - 1 passed, 0 failed, 47 s with its translation.
- host tests one at a time, with building: `mallard_rules` 11 s, `mallard_match` 18 s. The runs alone, natively: about 1.6 s and 0.9 s; the lane allows 10 s.
- the ticket's own part of `checks.sh` (`ticket_before`, `ticket_after`), run alone: no failure, 228 s.
- switch-ps3-emulator: the lane's steps by hand (`make`, `tools/rpcs3-run.sh` with 300 s, compare): the same as the expected file, in two runs of two. The build takes about 340 s with one processor.
  The lane's script itself was run once, with its default of 60 s and beside another ticket's emulator tests: **timeout**. The plan's command sets 300 s, as all tickets with a translated program do.

GCC gave one warning that clang does not: the buffer for "P1" was too short for any number. Mended in `name_of`.

## Planted faults: 23 in copies, all caught
| Fault | Caught by |
|---|---|
| Snowman falls after one slap; slapped duck loses nothing; slap at 0 gives a point; slap before GO counts; miss costs nothing; 3,599 steps; state outlives a round | `mallard_rules` |
| The detour taken out; ducks stick together again | `mallard_rules` |
| EASY with NORMAL's numbers (clumsy 0.2 %); HARD with a rest of 1 s (at once 59.2 %) | the strength table in `checks.sh` |
| Last round counts once; points go with the pad; one SELECT ends the match; fifth pad takes a named duck | `mallard_match` |
| Each other's mark; wrong side; broken snowman drawn whole | `mallard_match`, and the short script (9, 7 and 2 of its 10 pictures differ) |
| Fast tune a second late; tune goes on in a pause; the round's tune always starts again | `mallard_match` |
| Marks under the signs | `mallard_match` |
| 100 points with large digits | `mallard_match`, by the expected picture only |

The short script's check ran the native program with its pictures, not the translated one.

## Round 1 fixes
The accepted rows of `04-triage.md`, and nothing else.

| Finding | Fix | Planted fault, caught by |
|---|---|---|
| A second START pauses the new round | START does not pause in a round's first 30 steps. It still goes on from a pause, and a pad that is pulled out still pauses | START pauses from the first step: `mallard_match`, new case `two-starts` |
| A second START skips HOW TO PLAY | When it comes by itself its buttons wait 30 pictures, and their line is not shown before, as on the boards | no waiting: `two-starts` |
| A test says more than it checks | `mallard_rules` misses with a person, lets the computer take over, and checks that the duck walks | the computer stands still: `mallard_rules` |
| Who joins pays for the computer's miss | In the patch a computer's slap counts as touched | the old line: `mallard_rules` |
| The name is cut at the right edge | There it stands before the mark | always behind it: `mallard_match`, new case `names` |
| The loudness of the fast tune | `mallard_match` prints the loudest sample of both tunes, 11,328 and 12,460 | twice as loud: the expected file |
| Two sentences in `docs/mallard.md`; the time limit here | written | - |

What changed besides:
- `xlat_mallard`'s script pressed Cross 12 pictures after HOW TO PLAY came. It now opens it with Triangle, goes back, and presses START in the same picture as before, so the round is the same.
  Only its picture 32 is another one: the last line says "CROSS: BACK". The second run of that test waits for the buttons.
- In `mallard_match` only `one-round`'s pause is another picture: it comes at step 30, not at step 2. The other cases start their rounds without HOW TO PLAY, in the same picture as before.
- I looked at all changed and new pictures. They are in `deliver/pictures/round-1/` of the scratch folder.

Checks:
- `mallard_rules`, `mallard_match`: right natively, with both sanitizers, and in the host lane (2 passed, 0 failed).
- The strength table is the same to the last digit.
The rules print the same lines on the big-endian CPU.
- `xlat_mallard` in the switch-host lane: 1 passed, 0 failed, 52 s. Before that it failed once: `generate.sh` met its 120 s while I held it to one processor beside another ticket's complete run. With the usual three it takes well under half of that.
- `mallard_frames` with the lane's own script and its 300 s: 1 passed, 0 failed, 73 s in RPCS3.
- The count of whole rounds: the same times and the same two last boards.

## Complete run 1: FAILED
`tools/checks.sh 063-mallard` on 26d7d73 (base 939b38f), 2027-01-01 16:47 to 17:59, 6 jobs. It ended `CHECKS FAILED`, with five failed jobs, all of them other games. Of this ticket everything passed: both host tests,
`xlat_mallard` (130 s in all), `mallard_frames` (180 s of 300), the package, and the ticket's own checks with the strength table and the whole rounds.
Passed: host 75, switch-host 17 of 21, switch-ps3-emulator 17 of 18, tools' tests 4 of 4.

There was no second try: the script gives none when something else than a time limit has failed, and `hydra_frames` counts as such.

| Job | In the run | Alone, same command and limits |
|---|---|---|
| `xlat_capture` | `generate.sh` met 120 s, ended 17:43 | passed |
| `xlat_capture_match` | the same, 17:43 | met 120 s once more, on a very loaded Mac; then passed. Its `generate.sh` takes 57 s there |
| `xlat_fjordrally` | the same, 17:45 | passed |
| `xlat_hydra` | the same, 17:45 | passed, 109 s in all |
| `hydra_frames` | RPCS3 met 300 s at 17:29. The whole output was there, but the program had not ended | passed, 127 s of 300 |

- **The four translations: the load.** They ran side by side. The Mac's load was 23 at 17:39, 43 at 17:40 and 35 to 38 until 17:44. Programs that are not ours ran all the time (tests of another project). `generate.sh` prints nothing
  on the way, so how far it came is not known.
  When `xlat_capture_match` failed alone, the load was not logged; its 15-minute mean was 127 at 18:40.
- **`hydra_frames`: not explained.** After its last line the program waits for the last picture and the RSX, and ends. I ran it 10 times alone, 6 of them with 8 busy loops beside it: it ended each time, 1.3 to 4.3 s after the last line under
  that load. So either the last line came in the last seconds of the 300, or there is a rare hang at the end. The run keeps no times of the lines, so I cannot tell which. Before it, the load rose to 44 (17:23).
  Hydra's files, `translator/` and `engine/` have no difference from the base. `apps/sdlrender` has only Mallard's branches more.

## Complete run 2: ALL CHECKS PASSED
The same command and limits on d12d988 (base 939b38f), 2027-01-01 19:04 to 19:49, 6 jobs. No test, limit or tool was changed since the first run. No job needed a second try, so there is none to explain.
- host 75 passed, switch-host 21, switch-ps3-emulator 18, tools' tests 4 of 4, 0 failed; the package, and the ticket's own checks with the same strength table and the same whole rounds.
- The Mac's load was 11 at the start, up to 79 until 19:08, about 45 until 19:15, and mostly 8 to 14 from 19:20 on.
- The four translations that met 120 s in the first run passed between 19:36 and 19:41, at a load of about 10: `xlat_capture` 208 s in all, `xlat_capture_match` 192 s, `xlat_fjordrally` 175 s, `xlat_hydra` 119 s.
- `mallard_frames` took 86 s of 300, `xlat_mallard` 85 s in all.

**`hydra_frames`** passed, with 96 s of 300. Beside the run a process that only reads looked at each RPCS3 once a second. At 19:30:07 Hydra's output was not yet complete, and at 19:30:08 the program had ended, both 91 s after it was
seen first. So its last line came less than about a second before its end.
In the whole run no program stood still after its output. The longest time from a last line to the end was 6.2 s (`nxhello_frames`, at a load of 44).

## Known gaps / doubts
- **`hydra_frames` in the first complete run is not explained.** It had its whole output and had not ended at 300 s. It did not happen again: 11 runs since then ended, one of them in the second complete run. The first run kept no times, so a
  rare hang at the end cannot be excluded. It is not put down to the load. If it happens again, the time of the last line decides.
- **Time in RPCS3.** RPCS3 compiles the program for 65 s, then the 420 pictures take 8 s (from its log). So the plan's remedy, fewer pictures, would save almost nothing, and I left the script as it is. Nobody has measured it
  on a Mac without load. The lane's limit of 300 s is far away.
- The end of a round is never drawn in RPCS3 (known in the plan, m10). The owner's check 1 covers it.
- The levels rest on models, and times on counts. Nothing was timed on a PS3.
- "A miss costs time" is for people only. Whether it feels fair, only play tells (check 9).

## Owner's checklist and results
1. A whole match, to the winner's board. Is it clear on EASY without help, and can you win it? Is NORMAL a good fight?
   Result:
   Log or screenshot:
2. Is it fun after three matches? What do you miss most: more to do in the park, stronger slaps, or other parks?
   Result:
   Log or screenshot:
3. Do you find your own duck at once, from the sofa, also with four players?
   Result:
   Log or screenshot:
4. The tunes: pleasant, also after five rounds? Do they remind you of a tune you know? Do the last ten seconds feel faster?
   Result:
   Log or screenshot:
5. Is the slap's sound right, or too much with four ducks?
   Result:
   Log or screenshot:
6. PS3, two to four pads: join in a round, pull one out and put it back.
   Result:
   Log or screenshot:
7. MUSIC OFF, leave the game, start it again: it stays silent. The icon in the menu.
   Result:
   Log or screenshot:
8. Send the work-time lines from the log.
   Result:
   Log or screenshot:
9. A slap that hits nothing costs 0.4 s. Is that fair, or annoying? Does the duck that shakes its head say it?
   Result:
   Log or screenshot:
