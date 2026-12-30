---
status: done
base_sha: e30fae2
rounds: 1 of 3
---
# 060: Hydra Harmonics

**Goal:** a translated game for 1 to 4 players on one screen: each one is a head of a hydra and eats the notes of a tune that gets faster.

## Why
The owner wants translated games for two or more players and chose this one on 2026-12-30.

## What changed
- **`third_party/hydra/`:** 12 files of code and 59 pictures from the N64brew Game Jam 2024 at `0dea720`, MIT, unmodified. The font, the tune, the sounds and the signs with letters stay out: their licences are unclear or closed.
- **`ports/hydra/`:** our own screens, computer players, sounds and tune, and `hydra.patch` for upstream's rules.
- **`ports/libdragon/`:** a small stand-in for the drawing calls that the game makes, on SDL2, written without libdragon's code. Other games of the collection can use it.
- **`apps/hydra`** makes the package; `docs/hydra.md` describes the game. `translator/` and `engine/` did not change.

## Decisions
- **The tune drives the notes.** Upstream's come at random. `score.h` holds the tune once, for the sound and for the notes, and a bite falls on a beat.
- **The tune is the clock**, less the 85 ms that the sound device holds. A device that takes nothing for 30 pictures no longer counts, so a round never stands still.
- **A round ends with the tune.** Upstream waits until every head rests.
- **EASY is preset and has one softer rule:** another colour hurts only when it is bitten.
- **A press ends the chewing** once the note is counted. Before, the second of two notes on neighbouring fast beats was always lost: 468 of 936 bites in the test, now 936.
- Strength against models of players, first place: a clumsy one 59 to 69 % on EASY and 17 to 24 % on NORMAL, a good one 32 to 39 % on HARD.

## Deferred (backlog, "From 060")
- More tunes, a match over several rounds, marks on the notes for colour-blind players, an icon; the tests that the review missed.

## Lanes and results
- `tools/checks.sh 060-hydra-harmonics`, complete, ended ALL CHECKS PASSED in 33 minutes on f71c2fc, on the first try: host 71 passed, switch-host 19, switch-ps3-emulator 16, tools' tests 4 of 4, 0 failed.
  big-endian and ps3-emulator were not run as lanes: they compile no changed file. The ticket's own check plays the rules on a big-endian CPU.
- Estimated speed: 10.0 ms for the slowest picture, 6.7 to 6.9 ms on average in play.
- The review played 690,000 pictures of random presses under the sanitizers: no hang, no crash.
- Not tested: a real PS3, a person playing, and the tune by ear.

## Owner's checks and results
Open at the close. Handed over 2026-12-30: Hydra Harmonics 01.01. RPCS3 with the keyboard first, then the PS3.
1. Is the tune pleasant, also after five rounds? Does it remind you of a tune you know? 2026-12-30, 01.01: the tune stays.
2. Do the bites feel on the beat? If they are early or late, say which, on the PS3 and in RPCS3: 2026-12-30, 01.01: the bites fall on the beat.
3. Is the first round on EASY clear without help, and can you win it? Are NORMAL and HARD worth a try? 2026-12-30, 01.01: EASY is right.
4. Can you read everything from the sofa, and find your own head after a swap?
5. Is there a crackle or a gap in the sound: at the start of a round, in a pause, after the PS menu?
6. PS3, two to four controllers: joining, also in a round; pull one out and put it back:
7. MUSIC OFF, leave the game, start it again: it stays silent:
8. The work-time lines from the log:

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
