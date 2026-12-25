---
status: approved
ticket: 056
base_sha: a4e30fadef205b59918e6d3f8882e9bbb39f6498
lanes: host, switch-host, switch-ps3-emulator
round: 1
---
# 056: Music for Capture the Flag

Numbers are **M** (measured with a prototype outside the repo) or **E** (estimated). `base_sha` is the head of 053's branch. Before the
work is closed, 053 must be on `main`; then `main` is merged in and `base_sha` becomes that commit. The findings of `00-plan-review.md` are folded in.

## Goal
Capture the Flag has music in the menus and in a match, which the player can turn off. The TEAMS row shows who is on which team, also
with three or four people.

## Non-goals
- The speed reserve in `translator/runtime/sdl.c`: a ticket of its own (decision 7). No file in `translator/` or `apps/sdlrender/source/` changes.
- What waits for the owner's play of 053: strength of the computer players, volume of the effects, an icon.
- A volume control, music for each stage, sound in stereo.

## Decisions
1. **The tunes.** Upstream has two files in `new-assets/music/`. Neither names a licence itself; upstream's `CREDITS.md` says CC0 for both.

   | Tune | What is in the file (M) | Decision |
   |---|---|---|
   | Napping on a cloud, by congusbongus (23 KB, 249 s) | 7 waves of 64 to 512 bytes, 1,408 bytes in all: drawn, not recorded | **in** |
   | Which Brand Of Mustard Shall I Buy, by congusbongus (599 KB, 130 s) | 9 recordings, 582 KB, with names such as "Jz Acoustic Bass" and "Vibraphone A3" | **out**: nothing says who made the recordings. The names look like a sample library's; that is a guess |

   - **Menus:** Napping on a cloud as it is. **Match:** the same tune at 122 beats a minute instead of 81, with no change of pitch: 165 s. CC0
     allows the change, and it needs one number and no second file.
   - Credit, though CC0 asks for none: "Napping on a cloud by congusbongus, CC0", in the game's CREDITS and in `CREDITS.txt`, there also
     with the link and "changed: faster in a match".
   - **The evidence for CC0:** the listing on https://opengameart.org/content/napping-on-a-cloud says CC0, 25 June 2021, MilkyTracker, a zipped XM of about 5.6 KB. Ours
     zips to 5,555 bytes. Its SHA-256, `5d0ff2a44bc0ff7c0eaad9a91da605f37f1d323e7af241b1521cc279dd3d1f9a`, could not be compared: the page refuses automated reading.
   - **If the faster tune does not fit:** the match has the menu tune too, with one file and 1.8 MB less. The tempo is one number. The owner has the WAV files and is asked.
   - Mustard comes back only if https://opengameart.org/content/which-brand-of-mustard-shall-i-buy names a free source for its instruments. It would then be the
     match tune (1.4 MB in the package), with a new line in this plan.
2. **Made at build time, played from memory.** `ports/capture/music.c`, about 60 lines and ours, plays the tune once with libxm on the host and writes
   it as IMA ADPCM: 22,050 Hz, mono, 4 bits a sample. The game reads both tunes whole before the first picture.

   | Way | Package | Repo | Each picture on the PS3, high |
   |---|---|---|---|
   | **4 bits, made at build time** | 4.6 MB (M) | 0.25 MB (M) | 0.1 to 0.2 ms (M, by 040's method) |
   | 16 bits, made at build time | 18.3 MB (M) | the same | about the same (E) |
   | 4 bits, committed | 4.6 MB | 4.6 MB | the same |
   | libxm in the game | 0.02 MB | 0.25 MB | 15 ms (053, E) |

   - **Same bytes** from clang on the Mac (ARM64) and GCC 13 in the container at `-O0`, `-O2` and `-O3`, with `-ffp-contract=off` (M). libxm uses `exp2f`,
     so another C library could differ in a bit. `romfs.sha256` lists both files, and `generate.sh` compares them after making them and stops with a message: listen, then renew the lines.
   - **Build time:** 6 s for both on 2 processors (M). `generate.sh` took 50 s of its 120 s with the finished files copied in (M), so about 56 s (E), less
     beside the sprites.
   - **Memory:** 4.6 MB of the game's 96 MB; 053 used 20 MB at most. **Start:** about 0.25 s longer (E, at a guessed 20 MB/s).
   - **No late read:** the runtime reads a file whole when it opens, so there is no real streaming. After the start no music is read.
   - **Loop:** the tune ends in silence and starts from silence, so the end joins the start without a click (M). It fades for its last 6 s.
   - 4 bits cost some quality: the noise is 27 to 28 dB under the music (M). The owner hears both versions.
3. **libxm** is third-party code: WTFPL version 2, commit `d8067bd`, from upstream's `platform/host/external/libxm`. It gets a row in `docs/third-party.md`. It runs only on
   the build machine and is not in the package. `analyze.c` is not needed: the bytes are the same without it (M).
   - **No name and no address** of its authors comes in. The WTFPL asks for no notice and allows changes. One line replaces the comments at the head of each file: libxm,
     its page, the commit, the licence. The code stays byte for byte. `COPYING` and `README` stay out. `UPSTREAM.md` names the licence with its link and the author's account, and says what was cut.
   - **How it is built:** `ports/capture/make-music.sh`, the one place with the options. It makes `xm.h` from `xm.h.in` (`int16_t` for `@XM_SAMPLE_TYPE@`), adds our own
     `ports/capture/compat/stdckdint.h`, which GCC 13 lacks, and compiles with `-std=c2x -ffp-contract=off`. That last one must stay: with multiply-and-add in one step the bytes differ (M).
4. **What plays when.** A change of tune fades the old one out in a quarter of a second; the new one starts from its beginning.

   | Screen | Music |
   |---|---|
   | Title, match menu | the menu tune; it goes on from one to the other and through a stage change |
   | Countdown, play, a won round, RESTART | the match tune; it goes on |
   | Pause, CONTROLS, CREDITS | the match tune goes on, at two fifths of its volume |
   | The match is won | fades out, so the win stands alone; the menu tune starts with the match menu |

   **Volume:** as loud as upstream's, -31 dB below full scale on average (M). A jump is at -14.5 dB, so the effects are about 16 dB louder. No sample was clipped in a whole match (M).
5. **MUSIC ON / MUSIC OFF** is a line in the pause menu, between RESTART and CREDITS. Cross changes it, so it works with a pad and with the keyboard in RPCS3.
   Upstream's first three items keep their numbers, which the rules know. The menu moves up 14 rows; its last line stands 5 rows lower than now.
   - Not in the match menu: a fourth row there would be one more thing that four people change at once.
   - Turned on again, the tune goes on where it stopped.
   - **The choice is kept** in a small file, `capture-music-off`, which is there only while the music is off. It worked in the prototype (M), with about 20 lines and no change in the
     runtime (041). If it cannot be saved, the game goes on.
6. **TEAMS and names.** The name follows the controller, not the place: "P2" is always the second controller, the number of its light. TEAMS then
   goes from "P1 P3 VS P2" to "P1 P2 VS P3" (M, seen in the prototype's pictures). The same names stand over the heads and in "P2: CONTROLLER OFF".
   - One function sets who plays, the numbers and whose pad is out. It runs once a picture, after every change: joining, TEAMS, PLAYERS and the stage. So no picture shows old names.
   - With two people: "P1 VS P2", then "P1 P2 VS CPU". A single person on the third controller is "P3".
7. **Speed.** The slowest picture goes from 14.3 to 14.5 ms, the mean in play from 3.5 - 4.5 to 3.6 - 4.7 ms (M, 21 counted runs, high estimate). With about 1 ms for the
   copy to the RSX that is still under 16.7 ms.
   - **The speed reserve is not needed here.** It is good on its own: about 10 lines take the mean to 1.9 - 2.9 ms and the slowest picture to 11.1 ms, and the short script's
     hashes all stayed (M, 6 counted runs). But it touches every SDL2 program, so its proof is the whole of all lanes. Make it its own ticket, after the owner's time lines from a PS3.
8. **No gap at a stage change.** The port holds 74 ms of sound, and a stage change reads five files without a look at it. With effects only nobody hears a gap; with
   music everybody does. With 15 ms a file and 20 MB/s simulated there were 2 gaps; with one `SDL_PumpEvents` after each sheet and after the routes there were none,
   even at 30 ms (M; the drawing's own time was not simulated). One more stands after the level file, because level and routes together were the longest wait.
   The match test counts gaps in its own `main.c`, around `audio.h`: a gap is a wish for 3,584 frames, an empty port, after the first one.
9. **`xlat_capture_match` stays a test of its own** (review M1). It hears the match's music. One build for both scripts goes to the backlog.

## Acceptance criteria (testable)
- [ ] `recomp.py --stats` reports `unsupported: 0`. No file in `translator/` or `apps/sdlrender/source/` changed.
- [ ] Both tunes are made by the build. Two builds have the same bytes, and a build whose tunes are not those of `romfs.sha256` stops.
- [ ] The short script gives the same picture and sound hashes on x86-64 and in RPCS3. It covers MUSIC OFF, a silent title after it, and TEAMS with three people.
- [ ] The match (x86-64) covers a won round, the won match without music, and the menu tune again. A unit test passes the end of a tune (step 3).
- [ ] After MUSIC OFF the file is there, and the game started again is silent; after MUSIC ON it is gone. The test uses `saves.h`, the real save code.
- [ ] A match with simulated slow files has no gap in the sound.
- [ ] The 33 replays end on upstream's hashes, with their expected files unchanged.
- [ ] 053's speed check passes with its limits unchanged: 15.5 ms, and 8.0 ms in play.
- [ ] The game stops with a message when a tune is missing or cut short.
- [ ] No name and no address from libxm's files is in the repo with it.
- [ ] No Mustard file is in the repo or the package. CREDITS and `CREDITS.txt` name the tune.

## Files in scope
- `third_party/capture/new-assets/music/napping_on_a_cloud.xm`, `third_party/capture/platform/host/external/libxm/` (5 files), `third_party/capture/UPSTREAM.md`
- `ports/capture/` - `music.c`, `make-music.sh`, `adpcm.h`, `compat/stdckdint.h` (new), `main.c`, `capture.patch`, `CREDITS.txt`, `romfs.sha256`, `README.md`
- `tests/switch-host/xlat_capture/`, `tests/switch-host/xlat_capture_match/` - the scripts, `main.c`, `generate.sh`; their expected files
- `tests/switch-ps3-emulator/capture_frames.expected`
- `tests/host/capture_music_test.c` and its expected file (new); it shares the decoder, `adpcm.h`, with `main.c` and `music.c`
- `apps/sdlrender/Makefile` - `music.c`, the tune and libxm start a new build
- `docs/capture.md`, `docs/sdlrender.md`, `docs/third-party.md`

## Steps
1. Add the tune and libxm, with `UPSTREAM.md` and the third-party rows. Run the private word check.
2. Write `music.c` and `make-music.sh`, call it in `generate.sh`, extend `romfs.sha256` and compare.
3. Write `adpcm.h` and its host test: a few codes with known results, the end of a tune and its start again, limits at both ends.
4. Add the music, `SDL_PumpEvents` and the kept choice to `main.c`; patch the pause menu, the names and CREDITS.
5. `xlat_capture` runs in a process of its own with a folder for this run, as `xlat_starfall_boss`. A second process uses the same folder: it must be silent, turns the music on,
   and the file must be gone. It prints only what is wrong, so the expected file stays the PS3's. The match's files are slow, and it prints the gaps.
6. Change the short script, in the same 889 frames. Pad 2 joins in the match menu, TEAMS is changed with three people, pad 2 is pulled out before START and is back before frame 450. MUSIC OFF in the first
   pause. Two checkpoints more: the picture that changes TEAMS and the one that shows MUSIC OFF. Look at each changed picture, explain each changed hash, then fix them.
7. Write `checks.sh` from 053's, in this branch's `.pipeline/053-capture-the-flag/`, and copy its `count/` here. It has 053's speed, levels, replays and package checks, the stop cases for a tune, and "no Mustard".
8. Plant each fault below, see its test fail, and take it out. Then write the docs.

Faults to plant, and what must fail:
- A tune's file cut short; the bytes of its length swapped in the PS3 build (`capture_frames`); one step of the ADPCM table changed (the host test).
- The loop does not set the decoder back (the host test). The match tune does not stop when the match is won; the pause is not quieter; the fade is missing (sound hashes).
- MUSIC OFF is not kept, or is kept after MUSIC ON (the second process). `SDL_PumpEvents` taken out (gaps).
- Names by place again; the names set before TEAMS and not after (picture hashes). The other tempo (`generate.sh`).

## Edge cases
- Byte order: the tune's length is read byte by byte; the samples are bytes. No number is read from the file in the machine's order.
- No sound port: the game plays on, silent. START, RESTART or QUIT during a fade: the last tune asked for wins.
- MUSIC OFF during a fade, and a pause as the match is won. The tune's last sample is the last half of a byte.
- `game_set_level` starts from an empty game: the choice and the names must be kept, as 053's `humans`.
- A controller above number 4 shows its own number. A pad that takes over a place brings its number with it.
- MUSIC ON can only be reached inside a match: the docs say so.
- Texts with "P1" in the docs and in 053's checks mean the controller now.

## Lanes and checks
- host: `bash tools/host-lane.sh`: 0 failed (the new unit test).
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`: 0 failed. The program's limit is 10 s, `generate.sh`'s 120 s.
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`: 0 failed. No new test and no longer script.
- big-endian and ps3-emulator are not needed: no file that their tests compile changes. If the implementer changes `translator/`, they come back.
- Whole run: `PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 056-capture-music'` ends with `ALL CHECKS PASSED`.

## Checks for the owner
In RPCS3 with the keyboard, then on the PS3. Only ears can tell 1 to 4.
1. Do the two tunes fit, and is the faster one good for a match, or tiring after ten minutes?
2. Are the effects clear over the music, on the TV's own speakers too? Is the music loud enough?
3. Is there a crackle or a gap: at a stage change, at the start of a match, after the PS menu? The TTY says `audio closed after <n> gaps`.
4. Does the music end well when a match is won, and is it right in the pause?
5. MUSIC OFF in the pause menu, leave the game, start it again: it stays silent. MUSIC ON brings it back.
6. PS3, three or four pads: the names in TEAMS match the lights on the pads, and everybody finds their colour before the match.
7. Is the start noticeably longer than before the music? The screen is black meanwhile.
8. Listen at the starts of notes: the 4-bit form is least exact there.
9. Send the work-time lines from the log.

## Waits for the owner's play of 053
Strength of the computer players, volume of the effects, an icon. None is planned here.
