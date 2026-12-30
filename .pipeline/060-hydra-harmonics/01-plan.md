---
status: approved
ticket: 060
base_sha: e30fae2
lanes: host, switch-host, switch-ps3-emulator
round: 1
---
# 060: Hydra Harmonics

(M) is measured in a prototype outside the repo, (E) is an estimate. The prototype was translated, counted and played by scripts. It did not run in RPCS3 or on a PS3.

The plan review's findings (`00-plan-review.md`) are folded in, marked with their number.

## Goal
A translated game for 1 to 4 players on one screen. Each player is one head of a hydra and eats the notes of a tune that gets faster. This ticket gives the whole game: title, who
plays, rules, a round, the result and again, with computer players, sounds and one tune of our own.

## Non-goals
- More tunes, a score over several rounds, an icon: the next ticket, at the end of this page.
- Rumble, other languages, a real-time tracker player.
- Mallard, DamN64 or Land Grab. The shared part gets only the calls that this game makes.
- Changes in `translator/`. None was needed (M): `unsupported: 0`, every SDL2 call is there.

## Decisions
1. **Two tickets.** The prototype already has every screen, so a ticket with less would give the owner half a game. What is left over depends on the owner's play.

2. **What comes in**, from the N64brew Game Jam 2024 collection, commit `0dea720fc295797ae779302425791c01cb67d244` (M):

   | Files | In or out | Why |
   |---|---|---|
   | `hydra`, `notes`, `logic`, `ui`, `effects` (`.c`, `.h`), `hydra_animation.h`, `hydraharmonics.h`: 2,445 lines, 72 KB | in, unchanged | MIT, the collection's `LICENSE`: "Copyright (c) 2024 N64brew" |
   | 59 pictures, 224 KB | in, unchanged | The same `LICENSE`. No file or page in the folder says otherwise; the readme credits the team's own artists |
   | The tune (XM) | out | Its samples are named like a commercial library's |
   | 11 sounds, and the collection's winner sound | out | Four come from outside makers, three state nothing, four are unused |
   | The font | out | "All rights reserved" |
   | 4 pictures of signs, 8 of N64 buttons | out | The signs' letters are probably set in that font; the buttons are not needed |
   | `intro.c`, `outro.c`, `audio.c`, `hydraharmonics.c`, the readme | out | Written anew. Two of them hold people's names |

   Credit: "BY CATCH-64, 2024" (the team's name) on the title; the MIT text in `CREDITS.txt`, in the package too. Text uses `engine/src/font8x8.c`, which is ours.

3. **The tune is ours, and it drives the notes.** Upstream's notes do not come from its tune: they are random, and the code reads only the number of the pattern, for the speed.
   - `score.h` holds the melody and the chords. The host tool `synth.c` makes the WAV files from it, and the game reads the same table for its notes. So they cannot differ.
   - 136 beats, 69.2 s: 8 to start, 48 calm at 96 a minute, 8 that speed up, 64 fast at 144, 8 to end. 75 notes: 24 calm, 51 fast (M).
   - A note moves 48 pixels in a beat, the distance of two heads. So **each head's bite falls on a beat**: 1.28 and 1.92 pixels a step of 1/60 s; upstream has 1.25 and 2.
   - The beat falls when the note reaches the lips, not the middle of the mouth (M1): `NOTE_FRONT_X` is 202. A press of a head at rest then counts from 21 steps before the beat to 11 after it when the tune is fast.
   - The row follows the melody's height. Colour and kind stay upstream's random rules.
   - The samples are made with whole numbers only. GCC on x86-64 and clang on the Mac made equal bytes (M, SHA-1 of the round `9696252e...`).
   - 9 sounds are made the same way. All sounds and tunes are 5.5 MB as plain WAV; no packing is needed.
   - Another tune costs `score.h`, the sound files, which one command makes again, and the expected lines that depend on it. The report names them.
   - It was written for this game, with no known tune as its model. Nobody has listened to it yet: that is the owner's first check.

4. **The clock is the tune.** The rules make 60 steps a second. In a round the port compares the step with the samples that the sound device has taken, less what it still holds, and makes
   0, 1, 2 or 4 steps. The difference is smoothed, because the device takes 512 samples at a time.
   - The clock, the start, the steps and the end are in `ports/hydra/round.c`, without SDL (M2). The game and `tests/host/hydra_rules` both use it.
   - **Sound and picture are at most 3 steps apart** at 50, 59.94 and 60 pictures a second, around 0 (M1). A press up to 6 steps before or after the heard beat is a bite, in both speeds and
     all four places.
   - A pause stops both. MUSIC OFF makes the tune silent, but it still counts. Without a sound device there is one step a picture.
   - **A device that takes no new sample for 30 pictures** (M2): from then on one step a picture. If it takes samples again, the tune goes to the round's place; the picture does not jump.
   - The delay of a TV or of RPCS3 is not in these numbers. It is one constant in `round.c`.

5. **The shared part is a small stand-in for libdragon's drawing**, in `ports/libdragon/` (`libdragon.h`, `n64.c`), about 80 long lines in the prototype.
   - Compared with 053's way: 053 wrote the platform's part anew because upstream had one place for it. Here about 160 lines in four of the game's files draw or load. The stand-in keeps them
     as they are, and the next games of the collection use the same calls.
   - **Written from the calls that this game makes and what the picture must show, not from libdragon's code or headers.** The implementer does not open them. Names and argument order come from
     the callers. `UPSTREAM.md` says so.

   | Call | How it is drawn |
   |---|---|
   | `sprite_load`, `_free`, `_get_pixels`, `_get_palette` | one RGBA texture for each file, made by the build from the PNG |
   | `rdpq_tex_upload`, `_sub`, `_tlut`, `rdpq_sprite_upload` | remember the picture and the part; the palette is already in the texture |
   | `rdpq_sprite_blit` | `SDL_RenderCopy` with part, scale and centre. Turned pictures (notes, up to 0.1 radians, and the flower) with `SDL_RenderCopyEx`, if the measured time allows it (m2) |
   | `rdpq_texture_rectangle` | copies side by side, with repeat and mirror |
   | `rdpq_fill_rectangle`, `rdpq_set_mode_*`, `rdpq_mode_blender` | fill or copy; see-through where the game asks for it |
   | `rdpq_triangle` | only the floor's boards, in rows of one colour. It knows this game's floor, so it is in `ports/hydra/` |

   - Drawing order is the order of the calls; there is no depth. A row without a hole is copied without blending, which is faster and looks the same.
   - Pads, sound, files and text stay in `ports/hydra/main.c`. They move to the shared part when a second game needs them.

6. **Speed.** 4,999 pictures each, with sound, from the title to the result (M, counted; times by 040's method):

   | People, level | Mean, high / low estimate | Slowest, high |
   |---|---|---|
   | 1, EASY | 6.1 / 2.2 ms | 10.8 ms |
   | 1, HARD | 6.2 / 2.2 ms | 10.8 ms |
   | 4, HARD | 6.2 / 2.2 ms | 10.8 ms |

   - The slowest pictures are those of the closed curtain before a round: it is drawn over the whole scene. In play the slowest is 6.9 ms, the mean 6.3 ms.
   - The probe's 19.2 ms for the rules sign is gone: a sign is drawn once into a texture.
   - A picture has about 135,000 to 140,000 guest instructions, 3,900 helper calls, 1,400 dispatches, and 3.8 million PPU instructions for pixels.
   - Limit of the check (m9): 12.5 ms for the slowest, 7.0 ms for the mean in play. Loading takes 101 ms and is not in it; reading files comes on top.

7. **What a player sees**

   | Screen | Buttons |
   |---|---|
   | Title | Cross or START goes on; SELECT leaves the game |
   | WHO PLAYS? | Cross joins. Left, right: computer EASY, NORMAL, HARD, with EASY preset. Square: music. Triangle: HOW TO PLAY. START: play. Circle: back |
   | HOW TO PLAY, before a round whose level has a rule not shown yet, and with Triangle | Cross: go; Circle: back |
   | Curtain, round | Up, down or the stick picks the row; Cross bites |
   | PAUSE | START goes on; Square: music; SELECT: menu |
   | HATS OFF TO, the four places | Cross or START: again; Circle: who plays |

   - HOW TO PLAY says (M3, m4, m5): "HOLD UP OR DOWN: ROW", "CROSS: BITE AT LIPS, ON THE BEAT", "YOUR SOUR: -1", the swap's point, and by level "BITING ANOTHER COLOUR: OUCH!" (EASY) or
     "ANOTHER COLOUR IN YOUR ROW: OUCH!". It shows the colour of the player who opened it (m6).
   - A Cross that is pressed in a pause does not bite after it (m3).
   - One pad is enough, so the keyboard in RPCS3 plays the whole game. The other heads are the computer's.
   - A pad can join in a round and takes a computer's head. If one is pulled out, the game pauses and says "P2: CONTROLLER OFF"; the computer plays that head until the pad is back.
   - The music choice is kept as a file, as in 056.

8. **Rules**
   - **The round ends with the tune.** Upstream waits until every head rests, so a player who keeps biting holds it open. Here input stops at beat 133 and the result comes at beat 136, or when
     the last swap is over, at most 240 steps later. In 5,400 rounds that limit was never reached; the longest swap took 152 steps (M).
   - **Who eats:** a head's bite is 24 pixels wide and the heads are 48 apart, so a note is never in two bites. The front head has the first chance. Two notes of one beat are in two rows.
   - **EASY has one softer rule:** another colour's note hurts only when it is bitten. On NORMAL and HARD it also hurts a head that stands in its row, as upstream. They also have some beats
     with two notes.
   - Upstream faults to mend in the patch: notes used after they were freed (`logic.c`), and a hill used after it was freed (`ui.c`).

9. **Strength** (m1). NORMAL's computers are softer than in the prototype. Targets for first place, ties included, on at least five seeds with a margin; EASY and HARD stay unless they miss:

   | Modelled player | EASY | NORMAL | HARD |
   |---|---|---|---|
   | Clumsy: tries 45 % of the notes, up to 22 px off | 55 to 75 % | 15 to 30 % | - |
   | Average: 65 %, up to 16 px off | - | 50 to 70 % | - |
   | Good: 93 %, up to 8 px off | - | - | under 50 % |

   These players are models, not people.

10. **Same rounds on every machine.** The first prototype gave other results on PowerPC than on x86-64. The cause was two `rand()` calls in one list of arguments, whose order C leaves
    open; the Mac's `rand()` also has other numbers. With our own generator and a fixed order, the Mac, x86-64 and big-endian PowerPC gave equal results in 180 rounds (M). `-ffp-contract=off` is
    a precaution that no test proves.

11. **Picture.** 320x240 is enlarged 3 times to 960x720, in the middle of 1280x720, with black bars at the sides and sharp pixels. This is 042's way, on the RSX. The smallest letters
    are 24 lines high on the TV and have a dark edge. Scores and headings are twice that.

12. **Names.** Title "Hydra Harmonics", program `hydra`, `HHYD00060`, content id `UP0001-HHYD00060_00-0000000000000000`. No icon yet, as in our other games.

## Acceptance criteria (testable)
- [ ] `recomp.py --stats` reports `unsupported: 0`. No file in `translator/` changed.
- [ ] The files in `third_party/hydra/` are upstream's, byte for byte. None of the files marked "out" is in the repo or the package.
- [ ] Two builds give the same pictures, sounds and tunes, and `romfs.sha256` agrees.
- [ ] The short script gives the same picture and sound hashes on x86-64 and in RPCS3.
- [ ] A whole translated round goes from the title to the result and to a second round, and ends at the tune's end, with one player who bites all the time.
- [ ] The rules give the committed results on x86-64 and on big-endian PowerPC. Decision 9's targets hold on five seeds.
- [ ] Every note reaches the front head's lips on its beat, within one step.
- [ ] A press up to 6 steps before or after the heard beat is a bite, in both speeds and all four places. In the fast part also for two notes on neighbouring
      beats: once a note is eaten and counted, a new press ends the chewing (code review, `04-triage.md`).
- [ ] With simulated 50, 59.94 and 60 pictures a second the sound stays within 3 steps of the picture, also after a pause. A stop of 250 ms is made up for. A dead device does not
      stop the round, and one that comes back makes no jump.
- [ ] The speed check passes: slowest 12.5 ms, mean in play 7.0 ms.
- [ ] The game stops with a message when a picture or a sound is missing or cut short.
- [ ] Title and `CREDITS.txt` name the team, and the package holds the MIT text.

## Files in scope
- `third_party/hydra/` - the files marked "in", `LICENSE`, `UPSTREAM.md`
- `ports/libdragon/` - `libdragon.h`, `n64.c`, `README.md`
- `ports/hydra/` - `main.c`, `round.c`, `round.h`, `floor.c`, `port.h`, `audio.h`, `bot.c`, `score.h`, `synth.c`, `hydra.patch`, the picture converter, `Makefile`, `README.md`, `CREDITS.txt`, `romfs.sha256`
- `apps/hydra/Makefile`; `apps/sdlrender/Makefile`, `apps/sdlrender/source/main.c` - the new program; `.gitignore`
- `tests/switch-host/xlat_hydra/` (`generate.sh`, `main.c`, `script.h`) and its expected file
- `tests/switch-ps3-emulator/hydra_frames/Makefile` and its expected file, equal to the one above
- `tests/host/hydra_rules/` (`generate.sh`, `main.c`, a small `SDL.h`) and its expected file: the patched rules with `round.c`, built natively. Upstream's compiler
  warnings are kept quiet there with pragmas around its files, in the test alone (m8)
- `docs/hydra.md` (new), `docs/sdlrender.md`, `docs/third-party.md`

## Steps
1. Add the upstream files, `UPSTREAM.md` and the third-party rows. Run the private word check.
2. Write `score.h` and `synth.c`, then the picture converter (Python's standard library only), and `romfs.sha256`.
3. Write the stand-in (decision 5).
4. Write `hydra.patch`: notes from the score, places from the clock, input from the port, the two upstream faults, the softer EASY rule, the generator, one random call a statement, also in the sparkle.
5. Write `round.c`, `bot.c` and the rules test. It feeds the clock blocks of 512 samples at 50, 59.94 and 60, a stop of 250 ms, a pause and a dead device; it tries the presses of
   decision 4; it plays rounds for each cell of decision 9 and prints the results.
6. Write `main.c`: screens, pads, sound, saved choice.
7. Add the program to `apps/sdlrender`, then the short script of about 900 pictures: title, joining, music off and on, rules, curtain, first notes, a bite, pause, a pad out and back.
   Look at each picture before its hash is fixed.
8. Write `checks.sh`. In `ticket_after`: the counted program plays whole rounds (speed, the end, the second round), the rules run with `qemu-ppc64`, and the package's files are checked.
   In `PACKAGES` the package that takes longest goes first.
9. Plant each fault below, see its test fail, and take it out. Then write the docs.

Faults to plant, and what must fail:
- One pitch or length in `score.h` changed (`romfs.sha256`, rules test). The notes half a beat late (rules test).
- Two random calls in one list of arguments again (rules test on PowerPC). A computer's level swapped (rules test).
- The round waits for resting heads without a limit (the whole round). The tune goes on in a pause (sound hashes). The clock's lag forgotten, a dead
  device not noticed, a press kept through a pause (rules test).
- A pad pulled out does not pause (short script). Mirror or part of a picture wrong in the stand-in (picture hashes).
- The width in a picture file read in the wrong byte order (the load stops). A sound file cut short (the load stops).

## Edge cases
- Byte order: the build writes the picture files' sizes in one stated order and the game reads them byte by byte. WAV is little-endian; `synth.c` writes it byte by byte. The prototype did
  not, so it is right only on a little-endian machine.
- Two players join in the same picture; a fifth pad does nothing; the last pad is pulled out in a menu, in the curtain and in the result.
- START in the last beats; a pause in a swap; biting while the round ends; four equal scores; scores below 0.
- No sound device; MUSIC OFF before the first round; a choice that cannot be saved.

## Lanes and checks
- host: `bash tools/host-lane.sh`: 0 failed.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`: 0 failed. A program may run 10 s: 900 pictures took 5.4 s and 5,000 took 36 s in the counting build (M). So the
  whole round is in `ticket_after`, not in the lane.
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`: 0 failed. One new test, about 70 s (E).
- big-endian and ps3-emulator are not needed: no file that their tests compile changes. If `translator/` or `engine/` changes, they come back.
- Whole run: `PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 060-hydra-harmonics'` ends with `ALL CHECKS PASSED`.

## Checks for the owner
In RPCS3 with the keyboard, then on the PS3.
1. Is the tune pleasant, also after five rounds? Does it remind you of a tune you know?
2. Do the bites feel on the beat? If they are early or late, say which, on the PS3 and in RPCS3.
3. Is the first round on EASY clear without help, and can you win it? Are NORMAL and HARD worth a try?
4. Can you read everything from the sofa, and find your own head after a swap?
5. Is there a crackle or a gap in the sound: at the start of a round, in a pause, after the PS menu?
6. PS3, two to four pads: joining, also in a round; pull one out and put it back.
7. MUSIC OFF, leave the game, start it again: it stays silent.
8. Send the work-time lines from the log.

## Risks
- Nobody has heard the tune. If the owner does not like it, `score.h` changes, and with it the sound hashes and the strength table.
- The pictures' licence rests on the collection's `LICENSE` alone; no artist states one apart.
- Times and sound delay on a PS3 are estimates.

## Next ticket: Hydra Harmonics, more tunes and a match
A mark on the notes for players who cannot tell the colours apart (m7; `docs/hydra.md` says so now).
Two or three more tunes from the same `score.h` form, with a choice or a new one each round; a match over several rounds with a winner at its end; an icon; and what the owner's play
asks for: strength, volume, the sound delay.
