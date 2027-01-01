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
- [ ] **Not met as measured:** `mallard_frames` in at most 60 s on a Mac that is not loaded. It took 74, 82 and 81 s, on a Mac that programs which are not ours loaded (load 8 to 28). See "Known gaps".

## Deviations from plan (and why)
- **Ducks that jam.** The plan accepted jams of up to 42 s. They came from a fault of upstream's: two ducks that walk in the same step get into each other by a pixel, and then neither can walk. The patch lets a duck out of what
  it is already in (`is_inside`) and slide along corners. The plan's text and numbers are brought up to date.
- `.gitignore` has a line for `/apps/mallard/romfs/`, as Hydra has. `ports/mallard/main.h` and `port.h` are files that the plan does not name.
- A shared win says "A TIE!": "SHARED WIN!" was wider than the board.
- The head shakes by 2 pixels in a miss, not 1: it was hard to see.

## Lanes run
No complete run, as ordered: it comes after the code review.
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

## Known gaps / doubts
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
