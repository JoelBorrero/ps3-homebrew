---
status: awaiting-owner
round: 1
---
# 056: implementation report

Capture the Flag has music: "Napping on a cloud" in the menus, the same tune at 122 beats a minute in a match, and MUSIC ON / MUSIC OFF in the
pause menu. TEAMS and the names go by controller. The complete run, after the code review and with `main` merged in, passed.

## Done (map to acceptance criteria)
- [x] `unsupported: 0` (`generate.sh` stops otherwise). Nothing in `translator/` or `apps/sdlrender/source/` changed.
- [x] The build makes both tunes. clang on the Mac (ARM64) and GCC 13 in the container make the same bytes. With 123 beats instead of 122
  `generate.sh` stops: "these tunes are not those of ports/capture/romfs.sha256".
- [x] The short script has the same hashes on x86-64 and in RPCS3. It has MUSIC OFF, a silent title after it, and TEAMS with three people.
- [x] The match (x86-64) has a won round, the won match without music (silent from 70.75 to 74.25 s) and the menu tune again.
  `tests/host/capture_music_test.c` passes the end of a tune.
- [x] After MUSIC OFF the file is there and a second start is silent, also after a change of stage; after MUSIC ON the file is gone. It
  runs through `saves.h`.
- [x] A match with files that take 30 ms and 50 ns a byte has `gaps 0`. Also none at 15 and 45 ms; 3 at 60 ms and 12 at 100 ms.
- [x] The 33 replays end on upstream's hashes; their expected files are unchanged.
- [x] 053's speed check passes with its limits (table below).
- [x] The game stops with `cannot read romfs:/music/menu.adp` and `not a tune: match`.
- [x] No name and no address of libxm's authors in its five files; `UPSTREAM.md` names the account.
- [x] No Mustard file in the repo or the package. CREDITS and `CREDITS.txt` name the tune.

## Deviations from plan (and why)
- **`make-music.sh` uses `$HOST_CC`, not `$CC`.** The package's `make` exports `CC` as the PS3's compiler, so the first package build failed
  (`stdbit.h: No such file`). No host lane can show that. Fixed at the root; the package builds.
- **The match script is longer: 4,500 pictures instead of 4,280, and START at 4440 instead of 4250.** 053's press came while the winner's screen still
  took none (its first 180 frames), so 053's last checkpoint showed the winner's screen and never the match menu it was meant to show. The menu tune would have gone untested.
- **26 checkpoints instead of 23** in the short script: 75 is gone; 60, 72, 94 and 686 are new. The plan said two more. The frames stay 889.
- **The second process also changes the stage** before it turns the music on. `game_set_level` empties the game, and a fault planted there (the choice
  forgotten at a stage change) passed all tests before.
- **`MAKEFLAGS=` in `generate.sh`**, word for word as 053 has it on `main` now. `ticket_after` builds the package once more under `make -j3`, as `tools/package.sh` does.
- One `SDL_PumpEvents` more than the plan's first idea: after each sheet, after the level and after the routes (decision 8 has all three).
- `docs/sdlrender.md` needed no change: it already has the saved files.

## What changed in the expected files, and why
`xlat_capture.expected` and `capture_frames.expected` are the same file. I looked at every picture.

| Line | Why |
|---|---|
| 60, 72 (new), 75 (gone) | TEAMS with three people: "P1 P3 VS P2", then "P1 P2 VS P3" |
| 94 (new) | the picture that changes TEAMS already shows the new names |
| 104, 108 | the TEAMS row names controllers: "P1 P2 VS CPU" |
| 150, 330 | the names over the heads: P2 where P3 stood |
| 570, 620, 865 | the pause menu has the MUSIC line and stands higher |
| 650 | CREDITS names the tune |
| 686 (new) | MUSIC OFF |
| 735 | "P3: CONTROLLER OFF", MUSIC OFF, the menu's place |
| `audio` | the music |
| match: 4280 gone, 4500 new, `frames` | the longer script; 4500 shows the match menu |
| match: `audio`, `gaps 0` (new) | the music, slow files, the longer script |

Unchanged: 1, 30, 45, 87, 380, 408, 462, 530, 600, 710, 790, 840, 880; in the match 120, 1600, 2200, 4240.

`ports/capture/romfs.sha256` has two lines more, the tunes. No old line changed.

## Planted faults
Each was built in a scratch copy. All were caught.

| Fault | What caught it |
|---|---|
| a tune cut short, or missing | the game stops with its message (`checks.sh`) |
| the length's bytes swapped, PS3 build | `capture_frames` in RPCS3: "not a tune: menu", 0 frames |
| one step of the ADPCM table changed (1166 to 1167) | `capture_music_test`: the hash of the 89 steps |
| the loop does not set the decoder back | `capture_music_test`: "after the end it starts again" |
| the high half of a byte first | `capture_music_test`: "the low half of a byte comes first" |
| the match tune goes on after the win | `xlat_capture_match`: `audio` |
| the pause is not quieter | `xlat_capture`: `audio` |
| no fade | both: `audio` |
| MUSIC OFF is not saved | `xlat_capture`: "MUSIC OFF saved nothing", "not kept", "no music after MUSIC ON" |
| the file stays after MUSIC ON | `xlat_capture`: "MUSIC ON left the file" |
| a stage change forgets MUSIC OFF | nothing at first; now `xlat_capture`: "no music after MUSIC ON", "MUSIC ON left the file" |
| `SDL_PumpEvents` taken out | `xlat_capture_match`: `gaps 2` |
| names by place | `xlat_capture`: 72, 94, 104, 108, 150, 330, 735 |
| names set before TEAMS, not after | `xlat_capture`: 94, 104 |
| another tempo (123) | `generate.sh` stops |

## Speed (estimate, 040's method at its high end, 21 counted runs)
Milliseconds: mean in play / slowest picture. Limits 15.5, and 8.0 in play. All PASS. The same numbers as the prototype's.

| Stage | one player | four, pads pulled out | won rounds |
|---|---|---|---|
| Arena | 3.7 / 10.7 | 3.7 / 10.9 | 3.6 / 10.9 |
| Forest | 3.7 / 10.7 | 3.7 / 10.9 | 3.6 / 9.8 |
| Desert | 4.3 / 11.5 | 4.3 / 11.6 | 4.4 / 10.7 |
| Snow | 3.7 / 10.7 | 3.6 / 10.8 | 3.6 / 13.7 |
| Lava | 3.6 / 10.8 | 3.6 / 10.9 | 3.6 / 13.4 |
| Sky | 3.8 / 10.8 | 3.8 / 11.6 | 3.7 / 10.9 |
| Factory | 4.7 / 11.8 | 4.7 / 11.9 | 4.7 / 14.5 |

## Lanes run
**The complete run passed**, on 2026-12-26 from 15:23 to 15:59 (36 min 33 s), on commit `f8a3625`, base `a4e30fa`, 6 jobs at once:
`bash tools/lanes-container.sh --whole 'bash tools/checks.sh 056-capture-music'`. Its last lines:
```
slowest: tests-tools 1631 s, switch-ps3-emulator/capture_frames 1163 s, switch-ps3-emulator/capture_replays 737 s
host: 69 passed (68 + 1), 18 by exit code only
switch-host: 18 passed (18 + 0)
switch-ps3-emulator: 15 passed (15 + 0)
ps3-emulator: NOT RUN, the plan's lanes: line does not name it (15 tests)
big-endian: NOT RUN, the plan's lanes: line does not name it (46 tests)
ALL CHECKS PASSED
```
- The ticket's own checks passed in it too. `package/capture` took 377 s. The 21 speed runs: mean 3.6 to 4.7 ms, slowest picture 14.5 ms (limit 15.5).
- A trial `checks.sh` of ticket 057 ran beside it at the start, on 3 processors, so the times may be longer than on a free machine.
- An earlier complete run was stopped by the coordinator for the owner's test in RPCS3. It has no result.

Before it, single tests in the lanes container:
- host: `bash tools/host-lane.sh tests/host/capture_music_test.c`: 1 passed, 0 failed, 5 s
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/<test>`, 2 processors, each 1 passed, 0 failed: `xlat_capture` 75 s on the
  final files (222 s earlier, beside a complete run); `xlat_capture_match` 218 s, beside the complete run; `xlat_capture_replays` 41 s on the final files
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/<test>`: `capture_frames`
  1 passed, 0 failed, 511 s with the build, beside other runs; `capture_replays` 1 passed, 0 failed, 152 s on the final files
- `xlat_capture_match` and `capture_frames` ran before `MAKEFLAGS=` came into `generate.sh` (next line). That changes no file that the game is made from.
- `checks.sh`, by hand and not through `tools/checks.sh`: `ticket_before` and `ticket_after` found nothing wrong; `ticket_after` took 419 s on 2 processors beside a complete
  run. It includes the replays on a big-endian CPU, the 21 speed runs, 6 stop cases, `make -j3 pkg`, and a package that is the same as a second build.
- A change to `music`'s sources starts a new build of the package; a second `make` without a change does not.

## The WAV files
In the scratch folder's `wav/`, from the final code. Those the owner has are untouched.
- `final_menu_pause_music_off_on.wav` against `game_menu_pause_music_off_on.wav`: the same length and the same first 2.4 s. From the first change of tune on, the
  music is one sample (0.05 ms) later. Nobody can hear that.
- `final_whole_match.wav` against `game_whole_match.wav`: the same up to 3.78 s, then the music is again at most one sample off. It is 75.2 s long
  instead of 71.5 s, because it now ends with the menu tune in the match menu.
- `final_whole_match_slow_files.wav`: the test's own run, with slow files. The stage change in the menu takes longer.
- `final_short_script.wav`: the short script, with its new MUSIC OFF.

## Known gaps / doubts
- **No real PS3 and no ear.** Whether the tunes fit, are loud enough and never crackle is the owner's to say. The owner has since decided to keep both tunes as they are.
- A console whose disk needs over 45 ms for a file could have a gap at a stage change. The drawing's own time is not simulated.
- `capture_frames` in RPCS3 plays the first process only. The second start with the saved file is tested on x86-64; the console's save code is the same `saves.h`.
- Upstream's `third_party/capture/CREDITS.md`, in the repo since 053, still names libxm's author and lists Mustard. It is a file of upstream's, so I left it.
- `make-levels.sh` (053) also takes `$CC`. It is run by hand and by `checks.sh`, never by `make`, so it does not fail; I left it.
- `checks.sh` leaves `PS3_TESTS` empty, which runs all of the PS3 lanes' tests, as 053 did.
- `base_sha` is 053's head. It must become `main`'s commit after 053's close.

## Owner's checklist and results
In RPCS3 with the keyboard, then on the PS3.
1. Do the two tunes fit, and is the faster one good for a match, or tiring after ten minutes?
   Result:
   Log or screenshot:
2. Are the effects clear over the music, on the TV's own speakers too? Is the music loud enough?
   Result:
   Log or screenshot:
3. Is there a crackle or a gap: at a stage change, at the start of a match, after the PS menu? The TTY says `audio closed after <n> gaps`.
   Result:
   Log or screenshot:
4. Does the music end well when a match is won, and is it right in the pause?
   Result:
   Log or screenshot:
5. MUSIC OFF in the pause menu, leave the game, start it again: it stays silent. MUSIC ON brings it back.
   Result:
   Log or screenshot:
6. PS3, three or four pads: the names in TEAMS match the lights on the pads, and everybody finds their colour before the match.
   Result:
   Log or screenshot:
7. Is the start noticeably longer than before the music? The screen is black meanwhile.
   Result:
   Log or screenshot:
8. Listen at the starts of notes: the 4-bit form is least exact there.
   Result:
   Log or screenshot:
9. Send the work-time lines from the log.
   Result:
   Log or screenshot:

## Round 1 fixes
The fix plan of `04-triage.md`. No expected file and no picture hash changed.
- **The second start of `xlat_capture` goes on after MUSIC ON:** play, pause, MUSIC OFF and ON, RESTART, play, pause, QUIT TO TITLE; 750 pictures instead of 120. Its sound's hash is
  `CAPTURE_KEPT_HASH` in `script.h`; `main.c` prints a line only when it is wrong. I looked at 14 pictures of it: every press does what the script says.
  MUSIC OFF and ON in the second pause is more than the fix plan names: without it the tune has not moved yet, and nobody sees that MUSIC ON starts it again.
- **The review's five faults, planted again** in one build (with none of them on, the output is right):

  | Fault | What `xlat_capture` prints now |
  |---|---|
  | after a pause the music stays quieter | the second start's sound has another hash |
  | the title after QUIT TO TITLE keeps the match tune | the same |
  | MUSIC ON starts the tune again | the same |
  | the volume jumps up without a fade | the same |
  | RESTART turns the music off | the same, and "MUSIC ON left the file" |
- **`capture_music_test`** has codes 5 and 6, a file with a byte too many, and a 1 in each upper byte of the length. They print only when wrong. Planted, each caught: a file that is too long is taken; the upper
  three bytes, or only the last, are not read; code 5 or code 6 moves the step wrongly.
- `kept_quiet` no longer returns the closed file's pointer. `docs/capture.md` says which TEAMS four people can choose; the README says what Apple's clang needs.

Run in one lanes container, 3 processors, side by side:
- `bash tools/host-lane.sh tests/host/capture_music_test.c`: 1 passed, 0 failed
- `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_capture`: 1 passed, 0 failed, 69 s with `generate.sh`. The program alone, built with the lane's options, takes
  **1.5 s** of its 10 s (three runs, nothing beside it)
- `ticket_before`: nothing wrong

Not run again: `xlat_capture_match`, the emulator's tests and `ticket_after`. `main.c` of the game changed only in `kept_quiet`; the complete run has them.
