---
status: draft
ticket: 053
base_sha: 25157edb8435df9b0175a3c6c8675346c099cd4d
lanes: switch-host, switch-ps3-emulator
round: 1
---
# 053: Capture the Flag, playable

Numbers are marked **M** (measured with a prototype outside the repo) or **E** (estimated).

## Goal
The owner plays Capture the Flag on the PS3: a translated game for 1 to 4 players on one screen, red against blue, with
seven stages, computer players, pictures, pads, menus and sound effects. It is complete without music.

## Two tickets
- **053 (this one):** the whole game without music. The rules, stages and computer players are ready upstream, so a smaller
  first ticket would save little and be less fun.
- **Next:** music, the speed reserve and what the owner's play shows (last section).

## Non-goals
- Music, saved settings, an own icon (no app has one yet), online play.
- Changes to `translator/`. The prototype translates with `main`'s translator and `unsupported: 0` (M), so 051 is not needed.
- Upstream's N64 and SDL3 hosts, its N64 tools and libxm.

## Decisions
1. **Source.** `gmcnaught/n64-capture-the-flag` at `98aa8a6c197d7489847e1d39ae5a97d9246a9017`, MIT. As with Starfall: verbatim files in
   `third_party/capture/`, our changes in `ports/capture/capture.patch`, applied only in build folders.
2. **What comes in, and its licence.**

   | Part | Size (M) | Licence | Decision |
   |---|---|---|---|
   | `core/`, `platform/common/` | 221 KB | MIT | in |
   | The asset tools we use, 33 replays, `arena.ldtk` | 474 KB | MIT | in |
   | 17 Rocky Roads pictures | 23 KB | CC0 | in, only these 17 |
   | 2 Dino Characters pictures (`mort`, `doux`) | 4 KB | CC BY 4.0 | in, with credit and a note of the changes |
   | Sound effects | made by `make_audio.py` | MIT | in; its two placeholder tunes are not made |
   | Roundabout font | 55 KB | the credits say CC0, the file itself says "FontStruct Non-Commercial License" | **out**; `engine/src/font8x8.c` instead |
   | Tiny Adventure Forest tiles, `arena.png` | - | "free for use in games", no licence text | **out**; Rocky Roads' water tiles instead |
   | Pixel Nook mountains | - | CC BY 4.0 | **out**; Rocky Roads backgrounds, so one credit is enough |
   | Bongseng backdrops, N64 controller picture | - | may not be passed on | **out**; Rocky Roads, and our own drawing of a pad |

   Upstream's Makefiles stay out: one has addresses of a home network.
3. **Credits** stand in `third_party/capture/` (`LICENSE`, `CREDITS.md`, `UPSTREAM.md`), in `docs/third-party.md`, in the package as
   `romfs/CREDITS.txt`, and in the game: a CREDITS entry in the pause menu names the game's author, the Dino artist with "CC BY 4.0,
   recoloured", and Rocky Roads.
4. **Assets are made at build time** by upstream's Python tools in `generate.sh`. The lanes container has no Pillow, so
   `ports/capture/PIL/` holds a stand-in of about 100 lines that uses only the standard library.
   - All files the prototype uses are byte for byte the same from the Mac and from the container (M).
   - In the container, sprites take 9 to 14 s and sounds at most 14 s (M).
   - The computer players' route files take about 23 s more (M). So the levels and routes (327 KB, M) are committed in
     `ports/capture/levels/`, and the ticket's checks make them again and compare.
5. **Picture.** The game draws one 320x240 texture. The picture hook of 042 enlarges it 3 times to 960x720 in the middle of a 1280x720
   window, with black bars at the sides. This is upstream's 4:3 shape with sharp square pixels, and needs no runtime change. The other
   version, 640x240 stretched to the full screen, makes everything a third too wide and costs twice the pixels (M). The game's
   half-pixel steps sideways are lost.
6. **Drawing.** Tiles, scenery and goals are drawn once a stage into a layer. The moving sky and the layer go into two canvases in
   turn, a quarter of the next one per picture. Menus use a dark canvas instead of a blend over the whole screen. Mirrored sprites
   are made when loading.
7. **Speed: 60 pictures a second is reached (E).** Time for a picture by 040's method, low / middle / high, of 16.7 ms:

   | Case | Low | Middle | High |
   |---|---|---|---|
   | Play with 3 computer players, mean over the seven stages | 1.2 to 1.5 ms | 2.4 to 3.2 ms | 3.2 to 4.2 ms |
   | Play, slowest picture | 2.0 ms | 4.7 ms | 6.3 ms |
   | Title and match menu | 2.1 ms | 4.3 ms | 5.7 ms |
   | Changing the stage, one picture | 12 ms | 27 ms | 36 ms |
   | First picture, without reading files | 30 ms | 81 ms | 108 ms |

   The counts behind it are measured: 28,000 to 72,000 guest instructions a picture in play. The copy to the RSX is not in the
   table; about 1 ms more (E). A stage change may show one or two late pictures, in the menu only.
8. **Pads.** The runtime always reports eight pads, plugged in or not (037), so the game cannot see a pad being pulled out.
   - A pad joins with its first button press: START on the title, any button but SELECT in the match menu. A pad beyond the chosen
     number of players raises it.
   - Places without a pad get computer players. One pad starts at 1 against 1 with a computer player.
   - A pad that is quiet for 20 s in play gives its place to the computer; any button but SELECT takes it back. If it is the only
     pad, the game pauses. This also covers a pulled-out pad.
   - Cross jumps, Square attacks, Circle or R1 dashes, D-pad or left stick moves. START pauses. In menus Cross chooses and Circle goes
     back. SELECT on the title leaves the game, as in Starfall.
9. **What one player sees.** Title, START; match menu (stage, players, computer players), START; 3, 2, 1, GO; rounds of three flags,
   first to three rounds; winner, START; match menu again. The pause menu has RESUME, CONTROLS, CREDITS, RESTART, QUIT TO TITLE. The game
   has these menus itself, except CREDITS.
10. **Sound.** A small mixer in the port plays the 16 effects (171 KB, M) at 22,050 Hz, mono.
11. **Name.** Title "Capture the Flag", program `capture`, APPID `HCTF00053`, version 01.00.

## Acceptance criteria (testable)
- [ ] `recomp.py --stats` reports `unsupported: 0`, and `git diff` shows no change in `translator/`.
- [ ] All 33 upstream replays (62,594 steps) end on upstream's hashes on x86-64, on big-endian under QEMU, and in RPCS3.
- [ ] A scripted match gives the same picture and sound hashes on x86-64 and in RPCS3, and every picture goes through the picture hook.
- [ ] The script covers: title, a second pad joining, match menu, a stage change, play with computer players, pause, CONTROLS, CREDITS, a
  quiet pad taken over and taken back, the pause when the only pad is quiet, a won match, and quitting.
- [ ] In a counted run of each stage no play picture is over 8.0 ms by the high estimate of 040's method.
- [ ] Two builds give the same assets. The committed levels and routes equal new ones.
- [ ] No file from a row marked **out** is in the repo or the package. The package has `CREDITS.txt`.
- [ ] No text in the game names an N64 button.
- [ ] No ELF, translated C, SELF or package is committed.

## Files in scope
- `third_party/capture/` - upstream's files, licence, credits, `UPSTREAM.md`
- `ports/capture/` - `capture.patch`, `main.c` (the SDL2 part), `Makefile`, `PIL/`, `levels/`, `README.md`
- `apps/capture/Makefile` - names the game, as `apps/starfall`
- `apps/sdlrender/Makefile`, `apps/sdlrender/source/main.c` - the new program, its script, its assets, Starfall's work-time lines
- `docs/capture.md`, `docs/sdlrender.md`, `docs/third-party.md`
- tests: `tests/switch-host/xlat_capture*`, `tests/switch-host/xlat_capture_replays*`, `tests/switch-ps3-emulator/capture_frames*`,
  `tests/switch-ps3-emulator/capture_replays_a*`, `tests/switch-ps3-emulator/capture_replays_b*`

## Steps
1. Add upstream's files, `UPSTREAM.md` and the third-party rows. Run the private word check on them.
2. Add the Pillow stand-in and the patch of the tools (tiles, backdrops, font, pad drawing). Make and commit the levels and routes.
3. Write the replay test: the game's core and the 33 replays in one program. Get it to pass on x86-64 before any drawing.
4. Write `ports/capture/main.c` from decisions 5, 6, 8 and 10. Patch `scene.c` for the PS3's button names and CREDITS.
5. Add `generate.sh`, the script and `xlat_capture`. Look at the pictures of every screen and stage, then fix the hashes.
6. Add the program to `apps/sdlrender` and `apps/capture`, and the three RPCS3 tests.
7. Write `checks.sh`. Its `ticket_after` runs the replays on big-endian and the counted runs, and compares the levels: the
   big-endian lane cannot do the first, because it takes only committed C.
8. Plant each fault below, see its test fail, and take it out. Then write `docs/capture.md`.

Faults to plant: one tile of a level changed; one replay input changed; a level number read in the wrong byte order; a mirrored sprite
one pixel off; the layer not drawn again after a stage change; an effect started one picture late; a quiet pad never given up; a
`RenderCopy` added after the frame (the picture hook is then missed).

## Edge cases
- Byte order: levels and routes are big-endian files, sound files little-endian. The game reads both by bytes or through SDL.
- Two pads pressed in the same picture: the lower number takes the lower place.
- The press that joins in the match menu or in play does nothing else, so it cannot start the match.
- A fifth pad is ignored. A missing or short file ends the program with a message, not a crash.
- The computer players start from the game's own picture count, never from a clock.

## Lanes and checks
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`: 0 failed. The replays ran in 1.3 s (M); the limit is 10 s.
  `generate.sh` needs about 40 s (E); the limit is 120 s.
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`: 0 failed. All 33 replays passed in RPCS3 in
  one program between 44 and 55 s on a busy machine, and once missed the limit of 60 s (M). So they are split in two tests of about
  31,000 steps, near 30 s each (E). The scripted match has about 900 pictures; Starfall's has 780.
- big-endian, in `ticket_after`: the replays gave the same output as x86-64 in 10.8 s (M).
- Whole run: `PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 053-capture-the-flag'` ends with
  `ALL CHECKS PASSED`.

## Checks for the owner
In RPCS3 with the keyboard as one pad, then on the PS3 with up to four pads:
1. Title, match menu, one match against the computer to the winner screen, and a second match. Is it fun, and is the computer too strong?
2. The picture: right shape, black bars at the sides, sharp pixels, nothing cut off on the TV.
3. All seven stages: movement stays smooth.
4. Effects sound at the right moment and at a good volume.
5. PS3 only: two to four pads join; pull one out, and after 20 s the computer plays on; plug it in, press Cross, and it is yours again.
6. CONTROLS and CREDITS are readable from the sofa. SELECT on the title goes back to the XMB.
7. Send the work-time lines from the log.

## Not tried yet
- The prototype's pictures and sounds ran on x86-64 only. In RPCS3 only the rules ran. No real PS3 has run any of it.
- The CREDITS entry, the pad drawing and the PS3 texts are not in the prototype. A won match was played only by the replays, not
  drawn.

## Next ticket: music and polish
- **Music made at build time.** libxm, built with the host's GCC, renders the two CC0 tunes to 22,050 Hz mono: 130 s and 249 s,
  16.7 MB as plain samples or 4.2 MB as 4-bit ADPCM (M). The bytes are the same from the Mac and the container with
  `-ffp-contract=off` (M). libxm inside the game would be about 0.6 MB, but would cost 5 / 11 / 15 ms of every picture (E) and need 051.
- **Speed reserve** in `translator/runtime/sdl.c`: copy plain rows whole and skip clear pixels. The pixel work in play falls from
  1.1 / 2.2 / 3.0 to 0.2 / 0.5 / 0.6 ms (E).
- **Polish** from the owner's play: strength of the computer players, volume, an icon.
