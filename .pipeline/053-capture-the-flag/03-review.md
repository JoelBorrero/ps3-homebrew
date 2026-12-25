---
verdict: APPROVE
round: 1
---
# Code review

0 blockers, 0 majors, 5 minors, 6 nits. I found no way to hang, crash or stop the game with pads, menus or stages. One picture is wrong for a moment (m1).
Experiments ran on copies in the scratch folder. "Native" is the Mac (ARM64, clang). Milliseconds are 040's high estimate, not times of a PS3.

## Lanes run again
Single tests, in one lanes container with 3 processors, beside other tickets' containers. No complete run.
- host: `bash tools/host-lane.sh tests/host/sdl_input_test.c` - PASS
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/sdl_input_test.c` - PASS. The 33 replays under QEMU, as in `ticket_after`: the expected output.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/<test>` - PASS for `xlat_capture`, `xlat_capture_match`, `xlat_capture_replays`,
  `xlat_sdlinput`, `xlat_starfall`
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/<test>` - PASS for `capture_frames`,
  `capture_replays`, `sdlinput_frames`
- ps3-emulator: not run by me. `PS3_TESTS=()` means all of its tests, so `heap_budget`, `xlat_cthreads` and `xlat_cthreads_lse` are in the complete run.
- `ticket_before`: nothing found. Of `ticket_after`: the replays, the levels and the speed table give the report's results. Its four stop cases I did in my own way (below). Its package part was not run.

## Plan conformance
- Acceptance criteria met / missed: met as written. The limit of 15.5 ms does not hold for a pause that the counted runs do not have (m2). "A short file ends the program" does not hold for sounds (m4).
- Out-of-scope changes: none. `.gitignore` is a named deviation. All seven deviations are sound.
- Owner's checks: open. They do not block the verdict.

## Findings
### [minor] m1. The picture that changes the stage says "CPU VS CPU"
- Where: `ports/capture/main.c:557`
- Failing scenario: pads 1 and 2 have places, player 1 presses right on STAGE. The first picture of the new stage shows TEAMS as "CPU VS CPU", the next one "P1 VS P2". Seen in the pictures
  at two stage changes. `game_set_level` starts from an empty `Game` and does not keep `humans`. On a PS3 this picture stands longer, since the next one follows a stage change of about 28 ms and the files.
- Suggested fix: keep `g.humans` across the call. I built that: no expected hash changes. A checkpoint on the picture of the stage change would then guard it.

### [minor] m2. A pause because of pulled-out pads can take longer than the limit
- Where: `.pipeline/053-capture-the-flag/count/count.c:62`, `docs/capture.md:97`
- Failing scenario: four people play, three pads go out in the same picture. The pause picture is 16.0 ms on Arena, Forest and Sky, 16.4 on Desert and 16.8 on Factory; with about 1 ms for the copy it misses its display frame.
  One pad out on Factory is 15.4 ms, a normal pause with four people 15.0. The player sees at most one late picture as the game stops. So the pauses' 14 to 15 ms are just safe, not safe with room.
  A won round on Factory takes 14.5, 14.4 and then 9.0 ms, while the docs say 13.9 and "all others are under 8.5".
- Suggested fix: put these numbers in `docs/capture.md`, and one run with four pads and a pulled-out pad in the speed check. Or draw the dark canvas over two pictures.

### [minor] m3. Four of the seven stages and player 4 are in no hashed picture
- Where: `tests/switch-host/xlat_capture/script.h:71`
- Failing scenario: I swapped red and blue in the finished sheets of Forest's, Snow's and Lava's ground, Sky's sky and scenery, player 4, the cloud platforms and the fruit. Both scripted tests pass. `ticket_after` compares two new
  builds with each other, so a wrong change to a tool passes there too.
- Suggested fix: a committed list of hashes of all sheets and sounds, checked in `ticket_after`. It costs no picture and no time.

### [minor] m4. A sound file that is cut short does not stop the game
- Where: `ports/capture/main.c:274`, `docs/capture.md:56`
- Failing scenario: `menu.wav` cut to half, or to its 44 bytes of header. The game runs and the sound is short or missing, without a message. The docs and the plan say that a file that is cut short ends the program. Cut inside the header it does stop.
- Suggested fix: say it in the docs, or compare the length with the header's. Levels, routes and sheets stop at every length I tried.

### [minor] m5. With three or four people TEAMS changes nothing on the screen
- Where: `ports/capture/capture.patch:149`
- Failing scenario: three pads, right on TEAMS. The row still says "P1 P3 VS P2", but the second and third person have changed colours. They find out at the countdown.
- Suggested fix: name it in the owner's check 5. If it confuses, let the row show the pads' own numbers in the next ticket.

### Nits
- `tests/switch-host/xlat_capture/generate.sh:41`: with an output folder inside the repo `git apply` skips every file and still succeeds. The build then stops with "cannot import name 'ImageDraw'". The docs say to build outside; Starfall's script has the same trap.
- `apps/sdlrender/Makefile:103`: the pictures in `new-assets/` are not among the files that start a new build. `tools/package.sh` builds in an empty folder, so no package is affected.
- `ports/capture/PIL/__init__.py`: `save` is used only by debugging code of the tools, which nothing here runs.
- `02-impl-report.md:92` says that the ps3-emulator tests do not use what changed. Three of them compile the runtime; `checks.sh` has it right.
- `xlat_capture_match` translates and compiles the same program as `xlat_capture` again, 40 s and 60 s here. One test that plays both scripts in two processes would save that and check the same.
- On a match won with the only pad pulled out, the winner's screen waits until a pad is back and pressed twice. This is the plan's table.

## Tried, and right
- **Pads.** The port's own C, native with a stub of SDL and the address and undefined-behaviour sanitizers (without the check for left shifts of negative numbers, which upstream's rules do and GCC defines): 3.7 million pictures in 66 runs, 1 to 7 pads that press, leave and come back at random in every state, won rounds and won matches
  included. No pad had two places, no place kept a pad that was gone, no pad was without a player. From wherever it stood, one person with one pad always got back to the title.
- **Nobody left.** The only pad goes out: the pause stays and names P1. Another pad takes the place with one press and resumes with the next.
- **Stages.** Each of the six other stages, reached from the left, from the right and after a whole round trip: the same three pictures.
- **Many matches.** 160 times stage change, match, QUIT TO TITLE in the translated game: 20.1 MB at the most, against 19.9 MB for 20 times. Textures stay at 44, open files at 17.
- **Closing** at ten different pictures, **no sound port**, and **SELECT** in the match menu, countdown, play, pause and CONTROLS: a clean end, a silent game with the same pictures, and nothing.
- **`GetAttached`.** Of the programs here only `sdlinput` and this port call it. Starfall never does. The deviation is in `docs/translator.md`, twice.
- **The rules.** Upstream's `core/` and the patched one side by side, native, with the same random buttons on all seven stages, 2 to 4 players: 112 runs of up to 30,000 steps, the same hash and sounds at every step until the first menu; 63 runs got to the end of a match.
  The replays cannot see TEAMS, CREDITS, the two masks, anything in `scene.c` or the tools.
- **Assets.** Sheets, sounds, levels and routes made again on the Mac are byte for byte those of the container and of the repo.
- **Licences.** 80 of the 84 upstream files equal the copy of upstream in the scratch folder. The other four are tools that the prototype had changed there, so I could not compare them. There are 19 pictures, all from the "in" rows, and the sheets are made from nothing else.
  The Dino credit has the artist, the licence, its link and "changed", in the game and in `CREDITS.txt`. The private word list finds nothing.
- **051 and 052.** No conflict in any file, by a three-way merge. With main's translator, runtime and engine: `unsupported: 0`, and both scripted tests give the same hashes.
- **Time limits.** `generate.sh` took 40 s, and 44 s on one processor, of 120. The compile of `capture_frames` has no limit; RPCS3 then took about 146 s of 300 on a busy machine. That is the smallest margin, about two times. Nothing in the tests depends on a clock.
- **Not in the estimate:** reading files (about 0.5 MB at a stage change), the runtime's own work on sound (rate and format), and the copy to the RSX. A stage change is 24 to 29 ms without files, then 7.5 to 9.0 ms for the next picture; the first picture of all is 81 ms.

## My planted faults
| Fault | Caught by |
|---|---|
| Circle takes its meaning anew in every picture | `xlat_capture`, 9 lines |
| Red and blue swapped in the sheets of player 2, the belts and the night sky | `xlat_capture` |
| The wind's sound silent | `xlat_capture_match` |
| The press that joins in the match menu also acts: joining with Cross starts the match | nothing |
| PLAYERS below the number of people: a pad loses its player (`fit_places` not called) | nothing |
| Another pad does not get the place of a pulled-out one first | nothing |
| A pad pulled out on the winner's screen opens the pause | nothing |
| Stick up does nothing | nothing |
| Old textures not freed at a stage change | nothing |
| Sprites mirrored from top to bottom one row off (the attack downwards) | nothing |
| The eight sheets of m3; the sounds `kill`, `shield` and `room` silent | nothing |

The first four that nothing catches fit into the short script: join with Cross instead of Square, and lower PLAYERS once. That changes its expected hashes, so it is the coordinator's choice; I do not ask for it.

## Still open
- The one complete run, with the package's check and the whole ps3-emulator lane, after main is merged in.
- The owner's checks: everything on a real PS3, among them the time of a stage change with its files, a pad that switches itself off, and the PS menu in a match.
- The stand-in against real Pillow. No machine here has Pillow.
