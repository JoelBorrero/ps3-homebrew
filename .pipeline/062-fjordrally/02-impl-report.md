---
status: awaiting-owner
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `unsupported: 0`; nothing in `translator/` or `engine/` changed. `generate.sh` stops otherwise.
- [x] `third_party/fjordrally/` has upstream's six files (compared with the ids of git at the commit, `upstream.blobs`) and `UPSTREAM.md`.
- [x] Two builds give the files of `romfs.sha256`: clang on the Mac and GCC in the lanes container make the same bytes. The unpacked package has the same files
  as another build, with the credits and the licence.
- [x] The script (785 pictures, 29 hashes and the sound) gives the same lines on x86-64 and in RPCS3.
- [x] The rules natively: the same output on the Mac (ARM), on x86-64 and on an emulated
  big-endian CPU, and under the address and undefined-behaviour sanitizers.
- [x] A cup from the title through four races to its end, back to the title and out by QUIT (15,512 pictures, translated). A time trial saves its
  record; a cup that starts with an older, better record keeps it.
- [x] Speed: see the table below. All 34 runs pass.
- [x] A result ignores Cross for 60 pictures; the cup's end for 180, and then takes only START.
- [x] A kart whose controller is out has the level's speed (it won 0 of 8 races), and its race stores no record.
- [x] The start is 80 ms of counted work.
- [x] The levels, 40 races a track: slow is first or second in 79 % on EASY, 100 % on the first track; NORMAL: slow wins 0 %, average 69 %;
  HARD: good wins 32 %.
- [x] A controller out pauses and is named; the computer drives; it comes back. A race of two with one standing still ends after a minute.
- [x] MUSIC OFF and NORMAL are kept over a second start. Ten broken or odd `fjordrally.txt` give empty records.
- [x] A missing or cut file ends the game with a line on the TTY. Eight cases: four missing files, four cut ones.
- [x] No Norwegian text but names. I looked at every screen: each text is inside its box.

| Views | Mean, by race | 99 of 100 under | Slowest | Over 15.7 ms | Limit now |
|---|---|---|---|---|---|
| 1 | 7.6 to 8.8 ms | 11.0 | 12.7 | 0 | 13.0 |
| 2 | 8.7 to 10.0 | 12.6 | 13.7 | 0 | 14.0 |
| 3 | 9.0 to 10.5 | 13.1 | 14.0 | 0 | 14.5 (was 15.0) |
| 4 | 10.7 to 12.4 | 15.2 | 16.1 | 0 to 15 of 3,500 to 4,500 | 16.3 and 15.4 (were 16.5 and 15.7) |

An estimate by 040's method at its high end, without the copy to the RSX. Four tracks, two line-ups each, the second on HARD.

## Deviations from plan (and why)
- **A fast start** comes from holding Cross for at most 60 steps before GO; upstream has less than 42. HOW TO PLAY says "CROSS AT 1", and with 42 a
  press at the 1 came too early.
- **The same effect from several karts in one step sounds once.** At GO four boosts started together. That cost 0.8 ms in the slowest picture
  with four views, which was 16.9 ms, over the limit; now it is 16.1.
- The shadows' widths come from a table, and the panels of the help and the boards are copied instead of mixed. The pictures are the same: the
  hashes of 32 scenes did not change.
- `make-files.c` plays only the last eighth of a tune before it keeps it, not all of it: that is for the echo at the beginning. It saves
  seven eighths of the first of the two passes.
- The script has 785 pictures, not 620, so that a player reaches a box and uses the item.
- The lane's rules test plays 3 races and 2 without a controller on each track. With all 9 it took 20 s on a busy machine, and the lane's limit is
  10 s. Now 3.3 s. `ticket_after` plays the 9, 40 times on each track.
- The marks of a tune are checked when it is loaded.
- The buffers for the names of the tracks and tunes are 24 bytes, not 16: GCC with `-O2 -Wall -Werror` in `ticket_after` refused 16. The names
  themselves (`track3.bin`, `song4f.adp`) always fitted.

- `make-files.sh` builds `make-files.c` with `-O3`, `-fno-math-errno`, `-fno-trapping-math` and, on x86-64, `-msse4.1`, and takes the folder
  that `source.sh` has already filled. The files are the same byte for byte. The reason is under "Time", below.

## Planted faults
| Fault | Caught by |
|---|---|
| red and blue swapped | the script: 29 of 29 pictures |
| a mirrored sprite one pixel off | the script: 26 of 29 |
| the floor's row ends one pixel off | the script: 17 of 29 |
| the last lap's tune at the wrong place | rules test: "begins at 0.583, not 0.531" |
| a motor goes on in the pause | the script's sound hash, and the rules test |
| two levels swapped | rules test: the races' lines |
| a lap counted again after driving back | rules test. **At first not seen**: the test drove on lap 1, where nothing is counted. It now drives on lap 2 |
| a record saved from the computer's kart | rules test. **At first not seen**: no rival was faster. Now one is |
| the pad's place not freed | rules test |
| a map's number in the wrong byte order | rules test: "not a track" |
| a result takes Cross at once | rules test: "stays for 11 steps" |
| a kart without its pad at full speed | rules test |
| its record stored | rules test: "the records are 2000 and 600" |

All were planted in copies outside the repo.

## Lanes run
In the lanes container with 3 processors, with the final code.
- host: `bash tools/host-lane.sh tests/host/fjordrally_rules` - 1 passed, 0 failed, 32 s.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_fjordrally` - 1 passed, 0 failed, 2 min 9 s.
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh <test>` for `fjordrally_frames`
  and for `sdlcolours_frames`, whose Makefile changed - each 1 passed, 0 failed.
- The package as `tools/checks.sh` builds it (`tools/package.sh --build`) - made, 38,253,792 bytes, 11 min 20 s.
- `ticket_before` and `ticket_after` of `checks.sh` - no complaint, 6 min.
- The other tests of these lanes were not run: that is for the complete run.

### Time
| | Mac nearly quiet (load 4) | Mac overloaded (load 57 at the start) |
|---|---|---|
| `fjordrally_frames`: the PS3 build, which has no limit | 400 s | 569 s |
| `fjordrally_frames`: the test itself in RPCS3, limit 300 s | **84 s** | 205 s |
| `xlat_fjordrally`: `generate.sh`, limit 120 s | 31 s | over 120 s once, see below |

- **The 1,031 s** of an earlier run were the PS3 build and the test together, on a loaded Mac. The two were not timed apart in that run. On a
  nearly quiet Mac they are 484 s: 83 % is the compile, nearly all of it for the one generated C file. "Nearly quiet": another project's tests
  used 1 to 1.5 of the Mac's 8 processors.
- The package compiles that file a second time. The compile peaks at 443 MB, and all processes of the package's build at 472 MB.
- **`xlat_fjordrally` met its limit of 120 s once.** It was held to 2 processors that 061's complete run used too. It needed 151 s of processor time
  there. The longest chain is the Switch compile (49 s of processor time under load) and then the translation; the tunes run beside it and took
  the most work. I took a fifth off the tunes and made the source once instead of twice. It now needs 72 s of processor time on a quiet Mac.
  I did not run the new version under that load again.
- A package build of mine was stopped after 30 minutes by my tool's time limit, while 061's complete run and another project's build had the Mac at
  a load of 179. It was made again afterwards, with the result above.

No complete run was made, as the task says.

## Known gaps / doubts
- The complete run has not shown yet that `generate.sh` (120 s) and `fjordrally_frames` (300 s) keep their limits beside five other jobs. A Mac with
  other heavy work at the same time is the risk.
- Nothing ran on a PS3, and nobody heard the sound. Speed is an estimate; four views are the closest to the limit.
- NORMAL's average player wins 69 %, and the target ends at 70 %. The number does not change by itself (the seeds are fixed), but a small change of
  the rules can move it over.
- The players in that table are models.
- With four views, two players' names can lie over each other when their karts are far away and in line.
- The private word list was not at hand.
- For the owner to look at and hear: `/private/tmp/claude-501/ps3-062/deliver/` (whole races with 1 to 4 views, menus and boards, 9 tunes).

## Owner's checklist and results
In RPCS3 with the keyboard, then on the PS3.
1. Start it, choose a driver, race on the first track on EASY. Did you come first or second? Is NORMAL worth a try, or are both too hard or too easy?
   Result:
   Log or screenshot:
2. The five tunes: title, and one for each track. Are they pleasant? Does one remind you of a tune you know? Are the motors and effects clear over them, and not too loud?
   Result:
   Log or screenshot:
3. Does the kart feel right: steering, hop and drift with R1, turbo with L1?
   Result:
   Log or screenshot:
4. How long is it from the start to the title, on the PS3?
   Result:
   Log or screenshot:
5. PS3, two to four pads: joining, a whole race, one pad pulled out and back. Is it smooth with four views, also at the start of the race?
   Result:
   Log or screenshot:
6. Can you read the place, the lap and the item from the sofa with four views?
   Result:
   Log or screenshot:
7. A cup to its end, and a time trial. MUSIC OFF and the records are still there after a new start.
   Result:
   Log or screenshot:
8. Any crackle or gap in the sound: when a track is chosen, in the last lap, after the PS menu?
   Result:
   Log or screenshot:
9. Send the work-time lines from the log.
   Result:
   Log or screenshot:
