---
verdict: PLAN_CHANGES
round: 1
---
# 060: plan review

The game, the split in two tickets and the way it is built are right. Three things must change in the plan before code: the beat and the bite do not fit together, the clock has no check, and the sign does
not tell a rule that costs a NORMAL player about 11 s of a round. 0 blockers, 3 majors, 9 minors, 9 nits.

"Measured" is mine, on copies of the prototype, with seeds that the planner did not use. 1 step is 1/60 s. Nothing ran in RPCS3 or on a PS3.

## Majors

- **M1. Who presses on the beat bites too late in the fast part.** Decisions 3 and 4, criteria 7 and 8. A press counts from 28 steps before the note's beat to only 5 after it (fast; calm: 31 before, 8 after; measured for all four places).
  In the planner's own numbers the sound is 2 to 5 steps behind the picture at 60 pictures a second. The criterion allows 5, so it allows the whole late margin to be used up.
  Failing scenario: a player with a good ear presses on the beat that they hear, with a scatter of 42 ms. My model of such a press, with 1 step for the pad:

  | Sound behind the picture | Calm: bites | Fast: bites |
  |---|---|---|
  | 0 steps | 99 % | 96 % |
  | 2 | 98 % | 84 % |
  | 4 | 91 % | 58 % |
  | 5 | 84 % | 42 % |

  Such a player is told that the bites fall on the beat, and then misses half of them.
  **Change:** (a) let the beat fall when the note reaches the lips, not the middle of the mouth: `NOTE_FRONT_X` 202 and not 190. Measured: the fast window becomes 21 before to 11 after. (b) Take the constant lag away: at 60 the difference
  should lie around 0, not at -5 to -2. (c) The criterion becomes "within 3 steps at 50, 59.94 and 60", and a new one: a press up to 6 steps before or after the heard beat is a bite, in both speeds and all four places.

- **M2. The clock has a criterion and no check, and one case stops the game.** Decision 4, criterion 8, steps 5 to 8. No step, lane or `ticket_after` line runs 50 or 59.94 pictures a second. The planted fault "the tune goes on in a pause" names a "clock check" that does not exist.
  The lanes use a virtual clock and headless RPCS3 has no audio port, so no test would see a wrong clock; only the owner would.
  Failing scenario, measured: the device opens and then takes no more samples. The prototype makes 0 steps in 600 pictures: the round stands still. The edge case is in the plan's list, but no behaviour is decided.
  **Change:** put the round's clock, start, step and end in a file of their own without SDL (`ports/hydra/round.c`), which the game and `tests/host/hydra_rules` both use. The test feeds it blocks of 512 samples at 50, 59.94 and 60, a stop of 250 ms, a pause and a dead device.
  Decide: after about 30 pictures without a new sample, one step a picture.

- **M3. HOW TO PLAY is wrong on NORMAL and HARD, and is not shown again.** Decisions 7 and 8. On EASY another colour's note hurts only when bitten. On NORMAL it also hurts a head that only stands in its row. The sign says "ANOTHER COLOUR: OUCH!" under "BITE A NOTE", and comes before the first round only.
  Failing scenario: a player starts on EASY (the preset), reads the sign, wins, and picks NORMAL. Measured: a head that does nothing at all is stunned 10.7 times a round there, a clumsy player 11.5 times, 1 s each. Nothing on the screen says why.
  **Change:** the last line depends on the level: "BITING ANOTHER COLOUR: OUCH!" or "ANOTHER COLOUR IN YOUR ROW: OUCH!". Show the sign again when the level's rule is one that has not been shown.

## Minors

- **m1. The step from EASY to NORMAL is steep, and EASY asks for little.** Decision 9. The table is right: I get the same picture with other seeds. First place:

  | Player | EASY | NORMAL as planned | NORMAL with softer computers |
  |---|---|---|---|
  | Clumsy | 64 % | 6 %, last in 58 % | 21 %, last in 28 % |
  | Average | 95 % | 31 % | 62 % |
  | Presses Cross all the time, random rows | 53 % | 6 % | - |
  | Goes for every note, any colour | 93 % | 24 % | - |

  Failing scenario: who wins two of three rounds on EASY is last in most rounds on NORMAL. The cause is the computers (5 against 10.5 points), not the row rule: with EASY's rule on NORMAL the clumsy player wins 3 %.
  **Change:** NORMAL's computers take 45 %, up to 16 off, dodge 40 %, sour 20 % (the right column). EASY may stay as it is for a first round. A very slow newcomer still wins 27 % and is last in 23 %.
- **m2. "No turning: the game never asks for it" is not true.** Decision 5. `notes.c:244` turns each note by up to 0.1 radians, and `effects.c:83` swings the flower. The stand-in drops both without a word. Failing scenario: `UPSTREAM.md` and the README repeat the sentence, and the next game's turned picture stands straight.
  **Change:** say that turning is left out and why, or draw it: the runtime has `SDL_RenderCopyEx`.
- **m3. Cross in a pause bites after it.** Measured in the prototype: START, Cross, START, and the head bites in the first step. **Change:** clear the presses at a pause's end and at a round's start; a line in the rules test.
- **m4. "PICK A ROW" does not say that the row must be held.** The head goes back to the middle when the button is let go. Failing scenario: a new player taps up, presses Cross, and bites in the middle row. **Change:** "HOLD UP OR DOWN: ROW".
- **m5. "SOUR: -1" is half the rule.** Another colour's sour note costs nothing: it gives a swap with that head, and upstream's readme tells players to eat them. Swap notes also give 1 point. **Change:** "YOUR SOUR: -1", and one word on the swap's point if there is room.
- **m6. A player who joins later never sees the sign.** Failing scenario: one person plays a round, then a second one joins in WHO PLAYS? and gets no rules. The sign also shows the first player's colour as "YOUR COLOUR". **Change:** a button in WHO PLAYS? opens it (Triangle is free).
- **m7. Colour is the only mark of whose note it is.** Computed colour distances (under about 10 is hard to tell apart): with a red-green weakness, green and yellow notes of the same kind are 7 to 8 apart, and red's "forward" and yellow's "back" 1 to 4. With normal sight the least is 25.
  Failing scenario: such a player as P2 cannot see which of two notes is theirs. The own head is easy to find: the sign under it says P1 to P4. **Change:** say it in `docs/hydra.md` and put a mark on the notes in the next ticket, or give such a player blue: a free choice of colour.
- **m8. The rules test does not compile as planned.** The host lane builds with `-std=c11 -Wall -Wextra -Werror`. Tried with its GCC: `hydra_animation.h:97` stops it (a missing initializer). The patched files also include SDL's header through the stand-in, and the lane has no SDL.
  **Change:** the plan names a small `SDL.h` for the test and how upstream's warnings are kept quiet in the test alone.
- **m9. The speed limits let a large loss pass.** Criterion 9: 15.5 and 8.0 ms, measured 10.8 and 6.3. Failing scenario: a change makes the slowest picture 40 % slower and the check is green. **Change:** 12.5 and 7.0 ms.

## Nits
- Decision 3: "2.56 and 3.84 pixels a step" is for two steps. At 60 steps a second it is 1.28 and 1.92. So 24 pixels last 19 and 12 steps.
- 39 of the 59 pictures carry a colour profile with a maker's copyright line (32 Hewlett-Packard, 7 Apple). They are not in the package, because the converter drops them. A sentence in `docs/third-party.md` is enough.
- `rdpq_triangle` in the shared folder knows this game's floor (rows from 210, tile 2). Either it lives in `ports/hydra/`, or the README says so. The whole stand-in could live there until a second game needs it, as the plan says for pads and sound.
- The front place wins more: with four equal heads 26 % from the back and 36 % from the front on NORMAL (32 % on EASY, 35 % on HARD). It gets the white notes first. The places are drawn anew each round and swaps mix them, so it is upstream's luck.
- `roll.wav` ends in the middle of a drum stroke (last sample 501 of 32,767). Fade it.
- `ord/game/notes.c` still has two random calls in the sparkle's arguments. The rules test cannot see it, because the number of calls is the same. Step 4's rule covers it; look for it by eye.
- The planted fault "two random calls" must be put in the rules, not in the sparkle, or it passes.
- "In play the slowest is 6.9 ms": the planner's own log has 7.0 on HARD.
- What could be left out: nothing large. The menu's tune is the same music and costs one line.

## Checked and found right
- **Licences.** 2,445 lines and 59 pictures, counted. No file header, comment or picture says anything against the collection's MIT text. I looked at all 59 enlarged: no letters and no mark. The four signs do have letters with serifs, so leaving them out is right.
  The three sounds with outside makers are named in `audio.h`, which stays out. MIT needs the notice in the repo and in the package, and both are planned.
- **The stand-in.** The prototype's `libdragon.h` and `n64.c` have only the names and fields that this game uses, apart from an eighth tile number. The order of the fields and the code show no sign of a copy. It is 82 lines and leaves about 160 lines of the game alone, so it is the smaller way.
- **Notes for all.** 1,000 rounds a level: each colour gets the same number (14.9 on EASY, 18.6 on NORMAL and HARD, white 15.5 and 19.5). In no round had one head twice the notes of another. A head waits 2 s on average for a note that it may eat; the unluckiest head of a round waits 11 s once.
- **The end.** The last note passes the back head at beat 130, so no point is in the air at 133. The longest wait for a swap was 158 steps in 55,000 rounds; the limit of 240 was never reached. Equal scores give two winners.
- **Several steps in a picture** lose no press: it stays until the next step, also when a picture makes none.
- **Equal rounds.** The Mac, x86-64 and big-endian PowerPC gave equal results in 180 rounds with my seeds, with `ord/`'s generator. With plain `rand()` they differ, as the plan says. PowerPC built without `-ffp-contract=off` is equal too, so that flag is a precaution that no test here proves.
- **Speed.** Counted again with 2 people on NORMAL: mean 6.2 ms, slowest 10.8 ms. The slowest is the first picture of a round, with the curtain closed.
- **Lane time.** 900 pictures of the normal build take 1.5 s alone and 5.6 s with six at once on three processors, of 10 s. The whole round is rightly in `ticket_after`.
- **The sound files.** No sample at the limit, no jump where the menu's tune starts again (0 to 0; it ends quietly and starts loud). In a game with four pads the mix's peak is 31,194 of 32,767, without clipping.
- **The tune, read and not heard.** Broken chords in D minor over Dm, Bb, Gm and A7. It matches no tune that I know. That is no proof; the owner's first check stays.

## Open, not run
- RPCS3, a PS3, the real sound device, and how late a TV is. M1 matters more there, not less.
- The complete run, the PS3 build, the package, the screens on a TV.
- Whether real people play like the models.
