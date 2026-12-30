---
verdict: PLAN_CHANGES
round: 1
---
# 061: plan review

The match, the marks and the size of the ticket are right. One thing must change before code: a match is thrown away too easily, and its winner can be gone after one second. 0 blockers, 1 major,
9 minors, 10 nits.

"Measured" is mine, natively on the Mac, on copies of the prototype. Nothing was translated, and nothing ran in the container, in RPCS3 or on a PS3.

## Major

- **M1. One careless press ends a match, and a player who goes on biting ends the last board after 1 second.** Decisions 5 and 6. Cross is the bite, and it is also "AGAIN" and "ROUND 3". The plan says "A player who goes on biting does not skip the board". That is only
  true until the buttons come. Measured, four players who press Cross every 35 pictures:

  | Board | Seen before a press takes it away |
  |---|---|
  | "AFTER 2 OF 3" | 61 pictures, 1.0 s |
  | "THE MATCH", "P2 WINS!" | 62 pictures, 1.0 s, then all points are 0 |

  Failing scenario 1: the last round ends, one of four people still taps Cross, and the evening's result is gone before the others have read who won.
  Failing scenario 2: after round 4 of 5 somebody presses Circle in place of Cross, or SELECT in a pause. START in WHO PLAYS? then begins at 0. About 5 minutes of play are lost, and nothing asks. In 060 the same press cost one round at most.
  **Change:** (a) the buttons come 60 pictures after a board between rounds, and at least 180 after "THE MATCH". (b) "AGAIN" after a match takes START, not Cross. (c) END MATCH takes two presses: the first one changes the line to "AGAIN: END MATCH", any other button takes it back.
  (d) A criterion and a planted fault for each, in `hydra_match`: a player who taps Cross all the time still leaves "THE MATCH" on the screen; one Circle or one SELECT keeps the points.

## Minors

- **m1. Who is pulled out between two rounds is lost without a word.** Decision 6. Measured: P2 is pulled out while the board is up. Board and sign still say "P2". P1 presses Cross, and round 2 starts with a computer on P2's head, without a pause.
  Failing scenario: a controller with an empty battery goes off at the board, and P2 finds out in the middle of the round. The case "all are out" is in the plan, this one is not.
  **Change:** remember it in `out` on the board too, and let the next round begin with the pause that names the player. A case in `hydra_match`.
- **m2. The floor's strip needs no code in the shared stand-in.** Decision 8. `sheets.py` can write `floor-light` and `floor-bottom` 320 pixels wide. Measured with today's `n64.c`: 318 calls less (716.6 to 398.6), 6 of 6 pictures equal byte for byte. `ui.c` and `floor.c` take the width from the picture.
  Failing scenario of the plan's way: the next game draws a part of an 8 pixel picture that goes over its right side. SDL cuts that off today; with the hidden copies it shows the picture again. Also 320 is a fixed number there.
  **Change:** do it in `sheets.py`. `ports/libdragon/` leaves the scope, and in `romfs.sha256` two floor pictures change too. Keep step 1's proof with the 25 hashes.
- **m3. The signs' marks can differ from the notes' marks, and no test sees it.** The files' test looks at the notes. `marks.rgba` is a second picture, and its hash is renewed by `--list`.
  Failing scenario: heart and clover change places in `marks.rgba` only. P1's sign shows a clover, P1's notes a heart, and all checks are green after the renewal.
  **Change:** the test compares each cell of `marks.rgba` with the mark in `note-0` to `note-3`. Plant this fault, and one with the wrong cell in `draw_mark`.
- **m4. After a swap the head itself has no mark.** Decision 7. With simulated deuteranopia the red, green and yellow heads look alike, and the coats make it worse: they stay in their places while the heads move. The mark is only on the sign at the lower edge, far from the notes.
  Failing scenario: P1 and P2 swap places in the fast part. P1 must look down to the signs to find the head, and misses the next notes.
  **Change:** draw the same mark at the foot of each neck. I tried it (`x + 12`, `y` 142): it is well seen in every row, moves with the head, and costs 12 calls and 0.025 ms of pixels.
- **m5. HOW TO PLAY does not name the marks, and there they seem to belong to the neighbour.** The notes stand 28 pixels apart and are 32 wide. So the red note's heart touches the white note, next to "YOUR COLOUR, OR WHITE".
  Failing scenario: a player reads the heart as the white note's mark. **Change:** the second note at 66 and not 62, and "YOUR MARK, OR WHITE: 1". Both fit.
- **m6. `hydra_match` can be ten times faster than planned.** Decision 11. The planner's stand-in still turns pictures and fills areas when it is blind. With every drawing call returning at once, and `main.c` as it is, a match of 3 rounds takes 0.4 s of processor time (planner: 4.7 s).
  Failing scenario of the plan's way: matches of 1, 3 and 5 rounds with the cases of pulls and joins are 10 rounds or more, about 15 s on a free Mac. The lane stops at 10 s, and beside a complete run jobs took up to 6 times as long in 060.
  **Change:** the stand-in draws only in the pictures that a case asks for. Then no parts are needed. `main.c` keeps its state in static variables, so each case needs a process of its own (`fork`), and `main` needs another name. Say so in the plan.
- **m7. The doubled points cannot be followed on the last board.** Decision 5. The sign says 10, the board "ROUND 3: X2" also says 10, then the total goes from 20 to 40. Failing scenario: a player adds 20 and 10, gets 30, and thinks that the game is wrong.
  **Change:** the last round's own board shows the doubled points under "ROUND 3: X2". Then 20 and 20 are 40, and the sign still has the 10. The plan's table must name this title: only the prototype has it.
- **m8. There is no second way when the count passes 7.0 ms.** Decision 8 and Risks. The estimate is sound: 060's worst mean is 6.9; 0.06 less for pixels and 0.2 to 0.6 less for calls gives 6.2 to 6.6. My count agrees: 717.6 calls before, 380.7 after, pixels 5.13 and 5.07 ms.
  But the saving for calls is an estimate, and there is no plan for the case that it is wrong.
  **Change:** name it: the open curtain. It is drawn new in each picture and does not move in play: 64 calls and 0.55 ms of pixels (measured). Drawn once and copied, it loses most of the calls. Do it only if it is needed.
- **m9. A fifth controller can take a pulled player's head and points.** Decision 6. Measured with four players: P2 is out, a fifth controller presses Cross in the pause, P2 comes back and presses START. P2 has no head, and START does nothing for them.
  Failing scenario: a person who only watches picks up the spare controller, and P2's points of two rounds are theirs. The rule is 060's, but now a match hangs on it.
  **Change:** decide it. The simplest: while the pause names a head, only the controller with that head's number may take it; after START it is free for everybody, as today. If that is too much, write the rule in `docs/hydra.md`.

## Nits
- Step 8: `count.c` knows the result by `RESULT_LOOK` and `RESULT_PICTURE`. The prototype moves the board and its title, so all four single rounds would fail with "the round does not end with the tune". Name both numbers in the step. `due` and the end of the run also count one round only.
- The committed icon needs a line in `ports/hydra/README.md` on how it was made. The draft comes from a switch in the prototype's `main.c` that the game will not have.
- `tools/package.sh` reads the content id and `PARAM.SFO` only. It would not see a wrong icon. So the comparison with the unpacked package must be in `checks.sh`; step 8 should say "cmp".
- "The points go to the controller": on a PS3 the head follows the light's number. If two controllers come back in the other order and get each other's number, the heads change owners. Nobody here can test that: add it to the owner's check 4.
- Who joins at a board hears a tick and sees nothing: board and sign still say "CPU". A second press then starts the round for all.
- START of one returned player goes on although another one is still out. That is right, but write it down: the pause's names are gone then.
- "CPU WINS!" does not say which one. The colour does, and that is no help with a weak sight. A mark before the name would do.
- When a dead sound device takes samples again, `round_clock` moves the tune's place. That is a cut too, and it is not smoothed. It is rare.
- On HARD two average people lose 95 % of the matches to the computers (measured). A sentence in `docs/hydra.md` is enough.
- `hydra_match` compiles `main.c` with `-Wall -Wextra -Werror`. Upstream's files need the same quiet lines as in `hydra_rules`.

## Checked and found right
- **The double last round.** Another seed, 500 matches of 3 for each of 8 tables. Four equal players: a shared win in 4 to 7 % (9 to 11 % without the double), the last round changes the lead in 46 to 49 % (34 %), 8 or more points behind still wins 6 to 8 % (2 %).
  The winner also won the last round in 76 % (63 %). So the first rounds keep their worth: they are half of the points. With 5 rounds they are two thirds.
- **Computers that win the evening.** Two average people and two computers on NORMAL: a computer alone wins 7 %. An average and a clumsy one: 17 %. On EASY 0 %. That is fair.
- **The waits.** The buttons come 2.7 s after round 1 and 5.0 s after the others, then the curtain takes 1.6 s. Nobody can get on earlier. That is about 13 s in a match of nearly 4 minutes, so it can stay. The owner's check 2 asks for it.
- **Ways through the screens**, played: all controllers out at the board and one back (the first press joins, the second goes on); two out in play; a pause in the last beats; a second START two pictures later; SELECT in round 3. No hang. The points stay with the head. A new match begins at 0.
  HOW TO PLAY cannot come in the middle of a match: it depends on the level, and the level changes only in WHO PLAYS?.
- **The marks.** I looked at all 7 kinds, and at play in colour, with deuteranopia, and in grey with a blur of 5 TV pixels. All four stay apart, also over the hills, the necks and another note's face. By eye, heart and diamond are the closest pair, not clover and star.
  White notes have no mark and no dark edge, so I could not mix them up. When a note is in front of a head, its mark may lie on the head; that lasts less than a beat.
- **Signs in textures.** In our runtime a change of the target is a few assignments and no copy (`sdl.c:2916`). It resets the view, which this game does not use. A sign is stale only when points or person change, and the prototype's key has both. A swap moves the copy, not the picture.
- **The smoothed cut.** The step at a cut is 0, and the fade ends after 19.1 ms at most (200,000 random cuts). Two cuts in one block are right. It does not change `music.at`, so the clock is untouched. Effects are added after it and are not faded.
- **Texts.** Three and four winners fit over the heads, also P1 with three computers; 117 and -12 fit on the board. After 5 rounds the simulations gave at most 133.
- **The icon's draft:** 320x176, 8 bit RGB, only the three needed chunks, so no profile and no text inside. It shows upstream's pictures (MIT) and our letters from font8x8.
- **Lanes.** The three are right. `match.c` runs on a big-endian CPU through `hydra_rules` in `ticket_after`.
- **Length.** `hydra_frames` keeps its 900 pictures. Four counted single rounds took 28 s side by side in 060, so a counted match should stay under the 180 s limit (estimate).
- **Size.** One ticket. If something must go, it is the icon. The new test is worth its code: it is the only one that sees the boards.

## Open, not run
- `ppu_rules`: whether the icon in `PKGFILES` wins over the SDK's. It is only in the container.
- The translated program's count, which alone decides on 7.0 ms, and the time of `hydra_match` and the counted match in the container.
- RPCS3, a PS3, a TV, the sound by ear, and a person with a red-green weakness. My blur and colours are models.
