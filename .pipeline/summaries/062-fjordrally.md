---
status: done
base_sha: 538ee32814f8fce8bd74fa7796f0939078753663
rounds: 2 of 3
---
# 062: Fjordrally, a translated kart racer

**Goal:** the fifth translated game, a complete kart racer for one to four players in split screen.

## Why
The owner asked for a kart game to test the translator with. Fjordrally is open source (MIT), in C and SDL2, with drivers, tracks, items and tunes of its own.

## What changed
- **The whole game:** cup, single race and time trial, 8 drivers, 4 tracks, 9 items, computer karts, in English, with our Kart Racer's buttons.
- **`third_party/fjordrally/`:** six unchanged files of upstream. `ports/fjordrally/`: a patch that takes parts out, and our own drawing, mixer, input, menus and files.
- **Speed:** the drawing and the sound are written anew. The tunes are made into files when the package is built.
- **EASY has slower rivals** than upstream. The level, MUSIC OFF and the records are kept.
- **Controllers:** one that is pulled out pauses the race and is named. The computer drives meanwhile, and a spare controller can take over.
- `docs/fjordrally.md` describes all of it. `translator/` and `engine/` did not change.

## Decisions
- Karts that the computer helps store no record.
- A record is stored when the player finishes, so that leaving early does not lose it. The file is written during the race for the others.
- The rules make 60 steps a second by the clock: a late picture never slows the race.

## Deferred (backlog, "From 062")
- Four views are close to the time limit; a possible jerk when a record is written; names that lie over each other in small views; a real PS3.

## Lanes and results
- `tools/checks.sh 062-fjordrally`, complete, ended ALL CHECKS PASSED in 69 minutes on 6760187, on the third try: host 73 passed, switch-host 20, switch-ps3-emulator 17, tools' tests 4 of 4, 0 failed, no second try.
  big-endian and ps3-emulator were not run as lanes: the plan does not name them. The ticket's own check plays the rules on a big-endian CPU.
- **Two complete runs before it failed**, in 1 and 6 jobs. Six of the seven were time limits while other work loaded the Mac, two of them in this ticket's tests. The seventh was a chance failure in a test of our tools.
  All passed alone. Ticket 064 came out of this. No limit was changed.
- Estimated speed, slowest picture: 12.7 ms with one view, 16.1 ms with four; the mean with four is 10.7 to 12.4 ms.
- The review's 560,000 pictures of random play gave no crash. It found one major fault (the game could not be closed from the PS menu with the cursor on QUIT), which is repaired.
- Not tested: a real PS3.

## Owner's checks and results
Handed over 2027-01-01: Fjordrally 01.01, played by the owner the same day.
1. The rivals on EASY: right. NORMAL was not mentioned.
2. Sound and picture: nothing wrong. The tunes were not named one by one.
3. Steering, hop, drift and turbo: the kart feels good.
4. How long from the start to the title, on the PS3?
5. PS3, two to four pads: joining, a whole race, one pad pulled out and back. Smooth with four views? A jerk when the first player finishes with a record?
6. Can you read the place, the lap and the item from the sofa with four views?
7. A cup to its end and a time trial; MUSIC OFF and the records are still there after a new start.
8. Any crackle or gap in the sound?
9. The work-time lines from the log:

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
