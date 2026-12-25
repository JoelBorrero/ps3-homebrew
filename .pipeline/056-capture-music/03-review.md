---
verdict: APPROVE
round: 1
---
# Code review

I found no fault in what the player hears, sees or saves. 0 blockers, 0 majors, 1 minor, 7 nits. The minor one is a gap in the tests: nothing listens after a pause with the music on.

The code is commit `0b4bc0d`, reviewed against `a4e30fa`. "Container" is a small run of `tools/lanes-container.sh` from a clone, 3 processors, beside another agent's run.
"Native" is clang on the Mac (ARM64). Nothing ran on a PS3.

## Lanes run again
Single tests, all from commit `0b4bc0d`, in one container beside another agent's. Three builds shared its 3 processors, so the times are long.
- host: `bash tools/host-lane.sh tests/host/capture_music_test.c`: 1 passed, 0 failed, 5 s
- big-endian (not in `lanes:`): `bash tools/big-endian-lane.sh tests/host/capture_music_test.c`: 1 passed, 0 failed, 7 s
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/<test>`: `xlat_capture` 203 s, `xlat_capture_match` 283 s, `xlat_capture_replays` 240 s; each 1 passed, 0 failed
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/capture_frames`: 1 passed, 0 failed, 1,130 s, nearly all of it the PS3 compiler's.
  `capture_replays` I did not run.
- the package, as `tools/package.sh` builds it (`--build`, in the clone, no version given out): built, 9.2 MB for each of its two files, 1,025 s
- **Against the limits.** `generate.sh` has 120 s: 38 s alone in its container, about 80 s with two other builds beside it. The programs have 10 s: 2.7 and 2.5 s. The emulator's run has 300 s and ended in time; the build
  before it has no limit. The music's 3 to 6 s run beside the sprites, so the margin is nearly 053's.

The whole run of `tools/checks.sh` was not started. It is open, and does not block.

## Plan conformance
- Acceptance criteria met / missed: met, as far as these runs go. The replays on a big-endian CPU, the levels, the stop cases and the comparison of two packages are in `checks.sh`; I read them and did not run them.
- Out-of-scope changes: none. Nothing in `translator/` or `apps/sdlrender/source/` changed.
- Owner's checks: empty. The ticket stays In review until they are in.

## Findings
### [minor] No test hears the music after a pause, so it could stay quiet for the rest of a match
- Where: `tests/switch-host/xlat_capture/script.h:14` (MUSIC OFF at 680, before the pause ends at 690); `tests/switch-host/xlat_capture/main.c:105` (the second start asks only for "any sound")
- Failing scenario: the short script goes from its first pause to the end without music, and the match script has no pause. I planted four faults on that way, one at a time. Both x86-64 tests passed with each:
  - after the first pause the music stays at two fifths of its volume;
  - on the title after QUIT TO TITLE the match tune goes on;
  - MUSIC ON starts the tune again, though decision 5 says that it goes on;
  - the volume jumps up at once, without its fade, when a pause ends.
- The code is right today: my model of the music (below) found none of these in it, and it reports the first two when they are planted.
- Suggested fix: let the second start go on after MUSIC ON: RESUME, some play, pause, QUIT TO TITLE. Compare its sound's hash inside `main.c` and print a line only when it is wrong, so that the expected file stays the PS3's.

### [nit] The unit test does not cover all of `adpcm.h`
- Where: `tests/host/capture_music_test.c:55`
- It passes when a file that is too long is taken, when the length's upper three bytes are not read, and when codes 5 and 6 move the step wrongly. The real tunes need the length's bytes and use all codes, so the game's tests are the net there. A short file with a 1 in each of the length's upper bytes and a file with one byte too many, all refused, and codes 5 and 6 would close it.

### [nit] The limit of the mixer is tested nowhere
- Where: `ports/capture/main.c:316`
- Without the limit both x86-64 tests pass, because no sample in them reaches it. In my random runs, with many effects at once, about 6 samples in 1,000 pictures did.

### [nit] The names P4 to P8 are in no checked picture
- Where: `ports/capture/capture.patch`, `player_name`
- With "P5" in P4's place both tests pass. I looked at four people myself: right.

### [nit] RESTART is in no script
- Where: `tests/switch-host/xlat_capture/script.h`
- A RESTART that also turned the music off passed both tests. My random runs use it all the time, and the tune goes on.

### [nit] Four people cannot choose P1 and P4 against P2 and P3
- Where: `docs/capture.md:27`; `swap_places` in `ports/capture/main.c`
- TEAMS has two settings: P1 P3 against P2 P4, and P1 P2 against P3 P4. Who wants the third must join in another order. That is 053's rule and not this ticket's; the names by controller make it visible now. One sentence in the docs is enough.

### [nit] The README's words on a Mac's compiler are not complete
- Where: `ports/capture/README.md:52`
- Apple's clang 21 also stops at `_Float32` in `load.c`, not only at `stdbit.h`. With both given it makes the right bytes.

### [nit] `kept_quiet` returns a pointer to a closed file
- Where: `ports/capture/main.c:400`
- C gives that pointer no certain value after `fclose`. It works with every compiler here. `bool there = f;` before the `fclose` is clean.

## Faults that I planted
Each in a scratch copy, built with devkitA64 and translated again, then both x86-64 tests.

| Fault | Caught by |
|---|---|
| after a pause the music stays quieter | **nothing** (the minor finding) |
| the title after QUIT TO TITLE keeps the match tune | **nothing** (the same) |
| MUSIC ON starts the tune again | **nothing** (the same) |
| the volume jumps up without a fade | **nothing** (the same) |
| RESTART turns the music off | **nothing** |
| no limit in the mixer | **nothing** |
| "P5" in P4's place | **nothing** |
| no look at the sound after the level file | match: `audio`; `gaps` stays 0 |
| no look at the sound after the routes | match: `audio`; `gaps` stays 0 |
| CREDITS as loud as play | short: `audio` |
| the volume 75 instead of 74 | short and match: `audio` |
| "CONTROLLER OFF" by place | short: 735 |
| tunes made with multiply-and-add in one step | the comparison with `romfs.sha256` |
| 14 changes in `adpcm.h`, unit test only | 8 of 14; the rest is in the first nit |

## Checked and found right
- **The music's states.** The real `main.c`, rules and scene, native with the address and undefined-behaviour sanitizers, a small SDL of mine and 8 pads that press, leave and come back at random: 4.0 million pictures in 4 runs, one of them without a
  sound port. A model of my own compared tune, volume, names and the saved file at each picture. Title, menu, stage changes, countdown, play, pause, CONTROLS, CREDITS, RESTART, won rounds, about 400 won matches and QUIT all came in many orders, with random long waits as from the PS menu. No wrong tune, no old tune after its quarter of a second, no wrong volume, no crash.
  Upstream shifts negative numbers left, which C23 allows; I turned that one check off. Four planted faults made the model stop, so it does look. It does not check that a press is never lost; by reading, `SDL_PumpEvents` only adds to the queue.
- **Clicks.** 15,082 changes of tune and volume at random moments, many in the middle of a fade: the largest step between two samples of the music at a random change was 2,644, against 10,536 and 12,157 inside the tunes themselves. Both tunes end on 0 and start with 185 and 123 ms of near silence.
- **The decoder.** Both whole tunes, 9.1 million samples, come out as from Python's own IMA ADPCM decoder. The unit test passes in both byte orders, and natively with sanitizers.
- **The bytes.** clang on ARM64, GCC 13.3 and GCC 13.3 with `-O3` for newer processors make the tunes of `romfs.sha256`.
- **The saved choice.** Tried: no file, a full disc, an empty file, a long file of zeros, only a cut-off new file, only the moved old one, a folder with that name, and a file that cannot be deleted. The game goes on each time. When the file cannot be deleted, the next start is silent again.
- **The names.** `player_name` and "CONTROLLER OFF" are the only places. In the random runs no name was of a missing pad, none came twice, and none was out of range. In my pictures for 2, 3 and 4 people TEAMS says who plays with whom, in the teams' colours, and it agrees with the names over the heads. "P2 P4: CONTROLLER OFF" fits its line.
- **What 053's tests covered.** Picture 75's change of TEAMS is in 72 and 94. The third pad still takes a place over in play at 450; it now had one in the menu before, and it had left. 4280 showed the winner's screen, as 4240 still does; 4500 shows the menu. Every changed line fits its reason in the report, and no unchanged picture is unexplained.
- **The speed.** The same 21 results as in the report: 14.5 ms at most, 4.7 ms on average in play at most. One callback makes 23 ms of sound and costs 0.63 ms on average and 0.72 ms at most, effects and music together; no counted picture had two. Were it to fall on the slowest picture on top, that would be 15.2 ms, under the limit of 15.5. After a stall of 74 ms four come together, about 2.9 ms (an estimate), and then the picture is late already.
- **Third-party files.** The tune and libxm's five files are upstream's, byte for byte after the head line. The word list finds nothing in the changed files. `third-party.md`, `UPSTREAM.md`, `CREDITS.txt` and the game's CREDITS agree.
- **Size.** Nothing in the docs or `checks.sh` that must go.

## Still open
- The one whole run of `tools/checks.sh`.
- The owner's ears, the faster tune, and a real PS3: reading times, the crackle, the start.
