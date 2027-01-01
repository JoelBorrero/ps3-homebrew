---
verdict: PLAN_CHANGES
round: 1
---
# 063: plan review

One ticket for the whole game is right, and the prototype is a real game with good pictures. One thing must change before code: who taps Cross without looking beats everybody who aims, on every level. 0 blockers, 1 major,
10 minors, 9 nits.

"Measured" is mine, natively on the Mac, on copies of the prototype. Nothing was translated, and nothing ran in the container, in RPCS3 or on a PS3. The players are models, the planner's and some of mine.

## Before code, and what can wait
- **Before code:** M1, and with it new numbers for the levels; m1 (the slapped duck), m2 (the same round), m3 (GO), m4 (the resting duck).
- **While coding:** m5 to m10.
- **After the owner's play:** knock-back, golden and moving snowmen, other parks, another tune. All as the plan says.

## Major

- **M1. Tapping Cross all the time wins every round, so there is nothing to choose.** Decisions 3 and 7, `sequence_game_input.c`, `process_input` and `duck_slap`. A slap costs nothing: the duck walks and runs on, a new press starts it again at once, and it hits all that the wing passes.
  The planner's models do not see it. They press about once in half a second, and only when they think that they stand right. Real players tap. Measured, three computers, 60 rounds each, first place:

  | Player | EASY | NORMAL | HARD |
  |---|---|---|---|
  | Clumsy, as planned | 60 % | 0 % | 0 % |
  | The same clumsy one, but taps 5 times a second | 100 % | 98 % | 40 % |
  | Average, as planned / taps 5 times a second | 100 / 100 % | 66 / 98 % | 0 / 98 % |

  Against three people who aim and slap as soon as they are in reach, one who taps 3 times a second gets 98 points to 15 and wins 99 of 100 rounds.
  Failing scenario: the owner finds this out in the first round. From then on NORMAL is won by tapping, HARD too, and with friends all four tap for 60 seconds. The table of decision 7 says nothing about that evening.
  **Change, the cheapest that I found:** a slap holds the feet for its 12 steps and cannot be started again meanwhile. **When it hit nothing, the duck stands for 24 steps more** (0.4 s). About 15 lines in `process_input`, for people only: computers slap only in reach. Measured with it:

  | Rule | Taps 3 a second / three who aim | Result |
  |---|---|---|
  | Today | 98 / 15 points | tapping wins 99 % |
  | Feet held, no restart, a miss is free | 69 / 23 | 97 % |
  | The next slap only after 24 steps | 49 / 29 | 81 % |
  | A miss costs 12 steps | 55 / 28 | 96 % |
  | **A miss costs 24 steps** | **27 / 36** | **6 %** |

  At 5 taps a second it still wins 63 % there (43 to 31 points): better than today, and the owner can judge it.
  The levels then need other numbers. These fit (80 rounds each, with m1 and m4 in):

  | Rest, speed, ready | Clumsy / the same, tapping | Average / tapping | Aims at once |
  |---|---|---|---|
  | EASY 3.0, 0.75, 3 (as planned) | 32 / 90 % | 100 / 97 % | 100 % |
  | NORMAL 2.0, 0.9, 6 | 1 / 28 % | 77 / 96 % | 97 % |
  | HARD 1.0, 1.25, 20 | 0 / 0 % | 6 / 15 % | 37 % |

  Also: a tapping clumsy and a tapping average player in the strength criterion, a planted fault "a miss costs nothing", and a picture for the miss (the duck shakes its head, or the idle step). HOW TO PLAY gets "A MISS COSTS TIME".

## Minors

- **m1. The rule for a slapped duck has three versions.** Decision 3 says "takes 1 point from it", the criterion "1 point from a slapped duck, never below 0", HOW TO PLAY "1 POINT OF ITS IS YOURS". In the code the slapper always gets 1, also when the other duck has 0: then the point comes from nothing, and "-1" rises from a duck that lost nothing.
  It is in the planner's own run with four players: at GO the sign of P4 says 1, and P2 has 0.
  Failing scenario: somebody puts the controller down. Who stands beside that duck gets a point a second. Measured: 42 points, as much as an average player (42 and 44), and 22 % of the rounds. Two who agree win 99 % on EASY.
  **Change:** the point moves only when there is one. Then the same player has 9 points and wins 4 %, and a weak player at 0 is no prey. At 0 no "-1", only the sound. The criterion names both sides, and the slap at 0 is a planted fault. Text: "SLAP A DUCK:" and "TAKE 1 OF ITS POINTS".
- **m2. The same seed does not give the same round.** Decision 11 and the first criterion. `set_duck_movement` keeps `still`, `round_it`, `way` and `place` in static variables, and `round_reset` does not clear them. Measured, three rounds with one seed in one program, computers only:
  EASY 26 26 23 19, then 24 19 21 30, then 26 26 23 19. NORMAL gives three different rounds. HARD was equal.
  Failing scenario: a test that plays the seed in two programs is green, and a fault in round 2 of a match cannot be repeated from its seed.
  **Change:** clear them in the reset. The test plays one seed, another round, then the first seed again, in one program. Plant the fault.
- **m3. A slap from before GO counts.** Measured: Cross 6 steps before GO breaks a snowman in the picture of GO. The criterion "slaps before GO do nothing" fails, or the test looks too early and does not see it.
  **Change:** GO ends slaps that are under way (`frames_locked_for_slap` and the action). The test presses in each of the last 12 steps.
- **m4. On EASY a computer duck stands still for 55 % of the round.** NORMAL 31 %, HARD 0 %. After each snowman it stands for 3 s beside others. It looks like a controller that nobody holds, not like a duck that plays badly.
  **Change:** while it rests it strolls at half a step, in a new direction about each second. I tried it, 6 lines: the clumsy player wins 64 % instead of 62 %, the average one 98 instead of 100. So it costs no strength.
  The jams are rare and can stay: with one person the longest was 2.4 s on EASY and 5.8 s on NORMAL. The 27.5 s are on HARD with two people, 1.9 % of the time.
- **m5. The round's tune starts again for 52 ms before the fast one, on the PS3's own 59.94 pictures a second.** Decision 9. The tune has 49.998 s, and 3,000 steps take 50.05 s. Then 1,139 samples of its first note sound, up to 25,700 loud, and are cut. "Sound and time agree" is true only at 60, and the small SDL2 has exactly 60, so `mallard_match` cannot hear it.
  **Change:** the tune starts again only when more than 30 steps are left before the fast one. At 50 pictures it then still plays on. A case with the sound device at 59.94.
- **m6. Signs and clock hide the marks at the upper edge.** A duck may go up to y 26, so its mark is at y 20; the signs are 28 high and the clock 26. Seen: P2's clover is gone under the sign when the duck stands in the upper right corner, and "+2" is cut by the clock.
  Failing scenario: two players fight for a snowman in a corner and do not know who is who. **Change:** draw marks and numbers after the signs, and at least at y 30.
- **m7. "P1" and "P2" lie on each other when two ducks start side by side.** Seen in the countdown with four players, where the labels matter most, and "ROUND 1 OF 3" lies over the white duck. `get_duck_spawn` only keeps the bodies apart, and the four areas touch.
  **Change:** smaller start areas, 40 pixels apart and below y 70. That is a change of numbers.
- **m8. 100 points do not fit in a sign.** Seen with 137: the digits leave the sign on both sides. The plan names small digits as an edge case, the prototype does not have them, and no criterion asks. An average tapper gets 96 today. **Change:** a hash of a sign with 100 or more in `mallard_match`.
- **m9. The strength table depends on the planner's hand-made players alone.** Besides M1: on EASY a player who presses at random and never looks wins 20 to 41 %, depending on the run, and a clumsy one who always runs wins less (42 %) than one who walks (62 %). So "50 to 75 %" is one model's number, not "a new player".
  **Change:** say so in `docs/mallard.md`, and let the criterion name the order too: each model wins less often from level to level.
- **m10. The short script sees no end of a round.** TIME!, the fast tune, a board, X2 and the winner are never drawn in RPCS3. I find that acceptable, because the count plays whole translated rounds on x86-64 and Hydra's script has the same gap. But x86-64 cannot show a fault in byte order.
  **Change:** write it in `docs/mallard.md` under "Checks", and make one whole round on the PS3 or in RPCS3 a named check of the owner (check 1 is one).

## Nits
- The planted fault `-ffp-contract=fast` cannot be seen: every product is a speed times -1, 0 or 1, so it is exact. Leave it out, or say so now. Keep the flag.
- The walk and the run look nearly the same. The legs are 3 pixels long. The body could lean forward more.
- A snowman on the pond: fine, a little silly, and it can be reached. An ice colour for the pond would explain it.
- On the title nobody learns that Cross works too. START is enough.
- The mark can cover a snowman behind the duck, 11 by 11 pixels. It lasts a moment.
- Two samples of the run with four players were cut at 32,767. Take 10 % off the sounds.
- "CPU WINS!" has its colour only. Put the mark before it, as on the board's rows.
- The backlog says that controllers, sound and files move to `ports/libdragon/` with the second game. The plan copies them. I agree with the plan; the backlog line must then name the later ticket.
- `SDL.h` of `hydra_match` has one axis, so the copy of its two files is certain. Say so in step 5.

## Checked and found right
- **The pictures are not upstream's.** I laid all steps side by side. Same subjects and the same number of steps, but another body, head, scarf, feet and outline; upstream's snowman has a square head and no hat, its park a tennis court and trees. The only colour in common is white. A green head is what a mallard has.
- **Only code comes in.** The ten files are upstream's byte for byte, 1,917 lines, no name, address or licence line in them. The licence text is the one of `third_party/hydra/`. The credits need the same lines as Hydra's.
- **The patch or rules of our own?** Keep the patch. Nearly all of it takes out eight equal cases, sprites, sounds and the pause. What is left is upstream's game: boxes, lists, computer player, snowmen. Our own rules would be about 400 lines without upstream's history, and all measurements would start again.
  Format `process_input` and `rules_step` in upstream's style, and take `port_steal` out: it is a switch of the experiments.
- **Memory and order.** 120,000 pictures of random pads, pulled and put back, with the address and undefined-behaviour sanitizers, and 400,000 without: no fault, no wrong copy, 399 pulls in the second part, at most 65 snowmen. Lists and frees are right. Players move in the order of their numbers, hits go from top to bottom.
- **The length:** 3,600 steps from GO to the end, although the time is a sum of floats.
- **Running** is no free win: who always runs wins 23 %, a good player who runs for far ones 19 to 32 %. Who never runs wins 1 %. So Square has a use.
- **Finishing other people's snowmen** wins 22 %, as much as any other way. With M1 the choice in a round is: aim or hurry, near or a group. That is enough for the first version.
- **25 snowmen at the end** do not hurt: points get faster when the tune does, and groups give 4 points for two slaps.
- **Speed.** Counted again with four players: 2.0 ms on average in play, 2.8 at most, boards 3.6. 68 snowmen add at most 1.5 ms (my upper limit). The sorting changes only neighbours that are in the wrong order: cheap and stable.
- **Screens.** Title, WHO PLAYS?, pause, "AGAIN: END MATCH", "CONTROLLER OFF", boards and the last board are clear and can be read. The duck's side and the wing's reach are easy to see; up and down keep the last side, as upstream.
- **Copying 300 lines** is right now. Hydra's files and tests do not change by a byte.
- **Time.** 300 strength rounds take 0.2 s, 60,000 pictures with the sanitizers 6 s. The limit of 10 s for a host test is far away, also on a loaded Mac.
- **The lanes** are the right three.
- **Size.** To hand over sooner, leave out the icon and 5 rounds, in this order. Together they save little. I would leave the plan whole.

## Open, not run
- The translated program: its first build, the count, the 420 pictures and their time in RPCS3, `romfs.sha256` in the container.
- The tune. I read its notes and know no tune like it, but that is no proof. I did not hear it; owner's check 4 stays.
- A real player's taps, the feel of a miss that costs 0.4 s, a PS3, a TV.
