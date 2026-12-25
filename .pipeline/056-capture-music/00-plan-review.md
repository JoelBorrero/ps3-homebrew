---
verdict: PLAN_CHANGES
round: 1
---
# 056: plan review

The music itself holds: the bytes, the loop, the fades, the speed. Three things must change before the code: the merged test breaks a common check, so the complete run cannot pass; libxm does not
compile from the plan's list of files; and libxm's files hold e-mail addresses, which the plan does not mention. 0 blockers, 3 majors, 9 minors, 6 nits.

"Measured" is my own run: the planner's prototype, native on the Mac (ARM64, clang), or in the lanes container (x86-64, GCC 13.3, glibc 2.39, 2 processors, beside 053's complete run). Milliseconds of a
picture are 040's high estimate. I ran nothing in RPCS3 and did not run `generate.sh`.

## Majors

### M1. The merged test fails a common check, so the complete run cannot pass
- Where: decision 9; "Lanes and checks", `ticket_before`; `tools/checks.sh:407-412`
- Failing scenario: `tools/checks.sh` compares each `tests/switch-host/xlat_<n>.expected` with `tests/switch-ps3-emulator/<n>_frames.expected`, whole. Only `nxhello` is let off. With the match's lines in
  `xlat_capture.expected` it is longer than `capture_frames.expected`. I ran that loop on such a pair: "FAIL: two lanes expect different output". `tools/` is not in the plan's files, and the rule is right as it is.
- Suggested change: the two files stay equal. The parent process compares the output of the match and of the third process with lines that stand in `match.h`. It prints nothing when they are right, and
  the lines that differ when they are not. `ticket_before` then needs no rule of its own. Or leave `xlat_capture_match` alone: decision 9 has nothing to do with music.

### M2. libxm does not compile in the container from the files the plan lists
- Where: decision 3; "Files in scope", first line; step 2
- Failing scenario: measured with GCC 13.3: `xm_internal.h:12: fatal error: stdckdint.h: No such file or directory`. The prototype has a 3-line `stdckdint.h` of its own, which the plan does not name. Upstream's
  `compat/stdbit.h` is needed on the Mac only: the container's glibc has that header.
- Two more things are missing. `xm.h` does not exist upstream: it is made from `xm.h.in`, with `int16_t` for `@XM_SAMPLE_TYPE@`. And 15 `-D` options, `-std=c2x` and `-ffp-contract=off` decide the bytes; they stand only in the prototype's `br.sh`.
- Suggested change: name our `stdckdint.h` (in `ports/capture/`), the step that makes `xm.h`, and where the options stand. Say in one line that `-ffp-contract=off` must stay: with `fast` and FMA the bytes differ (measured).

### M3. libxm brings e-mail addresses into a public repo, and no rule allows it
- Where: decision 3; `AGENTS.md:25`; decision D18 in `docs/plan.md`
- Failing scenario: all five source files start with an author's name and address, three of them with a second person's, and `COPYING` has one more: four addresses. D18 allows notices that a licence **requires**. The WTFPL requires none. Once pushed, they stay in
  the history. The private word list does not find them.
- For the owner or the coordinator, before the files are committed. Either a line in the plan that D18 covers libxm too: `third_party/switch-breakout/source/font.h`, public domain, already has such a line. Or the addresses are cut
  from the comments, and `UPSTREAM.md` says so. I prefer the first: the files stay byte for byte as upstream.

## Minors

### m1. The gate for the licence cannot be met as written
- Where: decision 1, "For the coordinator"
- Failing scenario: the page refuses automated reading, so nobody can compare the SHA-256, and step 1 waits for ever.
- What there is: the listing says CC0, 25 June 2021, MilkyTracker, a zipped XM of about 5.6 KB. I zipped our file: 5,555 bytes at zip's normal level, 5,475 at the highest. So the size speaks for the same file, not for another version. Upstream's credits
  say "Modified" for the other tune and not for this one. But those credits also call the Roundabout font CC0, and 053 found that wrong, so they are not enough alone.
- Suggested change: write down this evidence. The owner opens the page in a browser once, reads "CC0", and compares the zip's content if they like.

### m2. The plan does not say what happens if the faster tune does not fit
- Where: decision 1; owner's check 1
- Failing scenario: the owner says no after the build. The match then has no tune that the plan names.
- Suggested change: name the fallback now: the menu's tune in the match too, or another tempo. The tempo is one number. With it change `romfs.sha256`, both `audio` lines and nothing else. One tune only also saves 1.8 MB. Better, ask with
  `napping_faster_match.wav` before the code starts.

### m3. "That would be seen" holds only until the ticket closes
- Where: decision 2, "Same bytes"
- Failing scenario: only the ticket's `checks.sh` reads `romfs.sha256`, and that file is deleted at close. Months later the container gets a new compiler or C library and the tunes change. `tools/package.sh` and the lanes compare nothing; the short script hears only about 7 seconds of the match tune.
- Suggested change: `generate.sh` compares the two tunes with their lines in `romfs.sha256` after making them, and stops with a message that says what to do: listen, then renew the lines.
- The risk is small today. FMA and plain code give the same `exp2f` for every argument libxm can make (131,584 of them, on a model of glibc's function), so other x86-64 processors are safe. Apple's `exp2f` differs from the model for
  86 of 7,680 periods, yet never in the frequency. A build with `-march=haswell` gave the same bytes.

### m4. The third process cannot see whether the choice is kept
- Where: step 5; the fault "MUSIC OFF is not kept, or is kept after MUSIC ON (the third process)"
- Failing scenario: the runtime's default store is in memory and ends with the process. The third process is given a file by the test, so it is silent also when MUSIC OFF never saved anything, or when MUSIC ON never deletes it.
- Suggested change: do as `xlat_starfall_boss`: a folder for the run, `apps/sdlrender/source/saves.h` and `xlat_sdlsave/processes.h`. The short script leaves MUSIC OFF, the next process uses its folder, must be silent, turns the music on, and then the file must be gone. This also uses the real save code.

### m5. The stage change has little room before a gap, and the plan does not say how a gap is counted
- Where: decision 8; the criterion on slow files; `ports/capture/main.c`, `load_stage`
- Failing scenario: measured with the prototype, `SDL_PumpEvents` in it: no gap at 15 and 30 ms a file, 1 or 2 at 45 ms, 4 or 5 at 60 ms. `load_stage` reads two files, the level and the routes, before the first look, so 37 ms a file already use up the 74 ms, without the drawing. A disk that must wake up is slower than that.
- Suggested change: one more `SDL_PumpEvents` after the level file. And say where the count is: the prototype counts in `translator/runtime/sdl.c`, which must not change. `main.c` of the test can wrap `rt_sdl_host_audio_wanted` around `audio.h`: a gap is an answer of 3,584 frames after the first.

### m6. For one picture the match menu shows wrong names and colours
- Where: decision 6; edge case `game_set_level`; `ports/capture/main.c`, main loop
- Failing scenario, seen in pictures: player 2 holds Square and player 1 changes the stage. The picture of the change shows "P2" in blue, the next one in white again. This is 053's m1 once more, and that picture stands longest, because files are read. And two people press right on TEAMS: one picture says "P1 CPU VS P2", then "P1 P2 VS CPU".
- Suggested change: set `humans`, the numbers and the held buttons in one function, and call it after the swap, `fit_places` and the stage change. Then nothing has to be kept by hand. Put a checkpoint on one of the two pictures.

### m7. The short script has no room yet for three people in TEAMS
- Where: step 6; criterion 3
- Failing scenario: the script has three pads. The third joins at frame 450 and takes a place over **from the computer**; the plan leaves it nowhere to be earlier. If it joins in the match menu, no place is the computer's, and joining in play and taking over are tested nowhere any more.
- Suggested change: say how. For example, pad 2 joins in the menu, TEAMS is changed and hashed, then pad 2 is pulled out before START and is back before frame 450. Then both stay tested, in the same 889 frames.

### m8. Nobody is told that holding a button shows their name
- Where: decision 6; owner's check 6
- Failing scenario: three people who have not read the docs sit in the match menu. Nothing says "hold a button". A name turns white on every press on the D-pad too, for a moment, and white is also the colour of the row's label, so it looks like a flicker. The name loses its team's colour while it is held.
- Suggested change: a small line while TEAMS is selected and two or more people are there, such as "HOLD SQUARE TO FIND YOURSELF". Else leave the white name out: names by controller already solve 053's m5.

### m9. The parts of 053 that this ticket reuses are gone when it starts
- Where: step 7; criterion "053's speed check passes"
- Failing scenario: 053 must be on `main` first, and its close deletes `.pipeline/053-capture-the-flag/` with `checks.sh`, `count/count.c` and `count/pixels.patch`.
- Suggested change: name the commit to take them from (`3d49565`, or 053's last), and put `count/` in this ticket's folder.

## Nits
- `ticket_before` of 053 fails on any `.xm` file and on the word `libxm`; those two words must go from its list. `REMOVED_TESTS` and `CHANGED_EXPECTED` need entries.
- The merged program took 5.4 to 5.7 s in the container on a busy machine, without the third process. The plain lane stops at 10 s, the complete run at 60 s. In 041 a test of 4.5 s was stopped at 10 s in this way. Keep the third process short.
- "27 to 28 dB" is a mean. In the menu tune 45 of 2,470 tenths of a second are under 15 dB, none under 10, and the error jumps over 4,000 of 32,768 at 186 moments, where notes start. In the game that is 0.29 times as loud. The owner should listen for it at the starts of notes.
- `docs/capture.md` says "left and right swap players 2 and 3". With names by controller that is wrong: they swap places.
- MUSIC ON can only be reached inside a match. Who has turned it off and wants it back must start one. Say it in the docs.
- The 20 MB/s behind "0.25 s longer" are a guess, and the screen is black meanwhile. Owner's check: is the start noticeably longer than 053's?

## Checked and found right
- **Bytes.** GCC 13.3 in the container makes both tunes byte for byte as the planner's from the Mac, in 3.4 and 2.3 s.
- **The tune's file.** Its texts are the title, the tracker's name and words such as "melody", "bass", "hat". No name of a person, no address. Seven waves, as the plan says; no effect in it sets the tempo, so one number changes it. The word list finds nothing in it or in libxm.
- **The loop.** Both tunes end on samples of 0, the decoder's state is 0 and 0 there too, and the first sound comes 185 ms (menu) and 123 ms (match) after the start. So neither the join nor a new start can click.
- **Fades** (by reading the prototype). Only one tune is decoded at any time, so a fade costs no more than play. A change in the middle of a fade: the last tune asked for wins; back to the old one, it goes on from where it was, louder again. The way to two fifths takes 150 ms in steps of 1/256, so a pause does not click.
- **Cost.** The counted prototype on Factory: play 4.7 ms, slowest 14.5 ms (a won round), 11.8 and 11.9 ms in the other two runs. After a long picture up to four blocks are made at once, 1,646 samples; that stays well under 1 ms.
- **Clipping.** The loudest single effect (18,431) and the tune's peak (8,600) together stay under 32,767. In 120 random mixes of three effects started close together 28 clip without music; with the tune at its very peak it could be 80. The limit cuts, it does not wrap. One match without a clipped sample fits that.
- **`SDL_PumpEvents`** (by reading `sdl.c`). It only adds events to the queue, and it leaves no end mark, so the next `SDL_PollEvent` pumps again and returns them all. No press is lost and no quit; a quit may be queued several times, which is harmless. A press and its release inside one stage change now both arrive. The queue holds 65,535.
  Without slow files the pictures' hashes are the same with and without it.
- **Saving.** A full or read-only disk: `fclose` fails, the old state stays, the game goes on; the normal build prints a line. RPCS3's lane copies each test to a new folder, so a saved MUSIC OFF never reaches the next run.
- **The names.** `player_name` and the pause's "CONTROLLER OFF" are the only two places that show one. HUD and winner's screen say RED and BLUE. Names up to P8 exist, the PS3 gives 7 pads. Another pad that takes a place brings its own number. Square does nothing else in the match menu.
- **The menu.** Only `game.c` and `scene.c` know the items, by name. The number goes into upstream's hash, and the first three keep theirs. Six lines fit: the last ends well inside the picture, and the line for a pulled-out pad has its place above.
- **The lanes left out.** Right. No test in `big-endian` or `ps3-emulator` compiles a file that changes; `capture_frames` runs the decoder on the PS3's CPU. `main` (052, 054) merges into this branch without a conflict. 055's change to `tools/rpcs3-run.sh` is 055's to prove.

## What could be left out
Decision 9 saves about 100 s of each complete run but caused M1; it can wait. The white name (m8) can go. The kept choice is worth its 20 lines.

## Still open
- Loudness on a TV: the music is 16 dB under the effects, in a pause 24. Only the owner can judge it. Keep the volume one number.
- Real reading times on a PS3: the start, and the stage change (m5).
- RPCS3: I did not run the music there, and the plan names no such run.
