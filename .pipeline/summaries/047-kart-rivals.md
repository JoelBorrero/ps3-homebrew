---
status: done
base_sha: 1143293
rounds: 1 of 3
---
# 047: Computer rivals in the kart racer

**Goal:** every race has 4 karts, so one person with one controller has a race.

## What changed
- **The computer drives each kart without a player.** 1 player meets 3 rivals, 3 players meet 1. Views, HUD, sounds and results stay as they were, one view per player.
- **Three levels**, chosen with up and down in the driver select. In modelled races the three rivals take 82, 66 and 60 seconds on average on easy, normal and hard.
- **A controller that joins the countdown** takes over a rival's kart and gets its own view. Players who are there already keep their kart and controller.
- **The end of a race:** `TIME LEFT` counts down the 60 seconds after the first finisher, the results show 4 places with names and times, and START goes back to the
  select as soon as every player has finished.
- **A stick held on the diagonal** in the select is one press.
- `game/kart/src/bot.c` holds the rivals, `lineup.c` who drives which kart. The race itself, its replay and its hash did not change. Three rivals cost 855 PowerPC instructions
  a tick on average, at most about 1,170.

## Decisions
- Rivals use the same inputs as a player and have the same kart. They get no extra speed and do not wait for a player who is behind.
- Whole numbers and a seed: the same race hashes on x86-64, ARM64, big-endian PowerPC and in RPCS3.
- The emulator test gives its players another seed than the rivals. With the same one it could not see a rival's rule writing a player's input.
- The level table is tuned with `tests/kart/levels.c`, by models of players. How it feels is for the owner's play to say.

## Deferred (backlog, "From 047")
- The levels after the owner's first race, and the parts of `main.c` that no lane compiles.

## Lanes and results
- `tools/checks.sh 047-kart-rivals`, complete, ended ALL CHECKS PASSED in 20 minutes: host 58 passed, big-endian 41, ps3-emulator 14, 0 failed. The two switch lanes were not
  run: no test there reads a changed file.
- The review ran the select, countdown and race loop natively with simulated pads for 1 to 4 players and 400 random runs, and no race broke.
- Not tested: real pads, the new pictures, a real PS3.

## Owner's checks and results
Open at the close, as in 044. Handed over 2026-12-24: Kart Racer 01.02. RPCS3 with the keyboard is enough for 1 to 5.
1. Before any practice, one race on easy: place and time: the first race ran on NORMAL, the preset level: 4th of 4 in 1:16.53 on HAYFIELD, the rivals in 1:01.76, 1:05.26 and 1:09.51. A race on easy on COPPER QUARRY was left in lap 2. The owner says: easy is too hard (2026-12-28, 01.05, RPCS3). Ticket 058.
2. In the select, up and down change the level, and the line can be read:
3. One race on each level: which is close, do karts pass each other, do they look like drivers:
4. Stand still, then drive the wrong way: rivals get round, and `TIME LEFT` counts down:
5. The results show 4 places, START after the own finish goes to the select, and the frame time next to the old 23 to 25 ms:
6. A second controller connected during the countdown takes over a rival's kart:
7. Real PS3 (HEN), one race with 1 view:

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
