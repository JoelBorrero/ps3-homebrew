---
status: done
base_sha: 480e8e7
rounds: 1 of 3
---
# 052: Engine sound and music in the kart racer

**Goal:** driving can be heard, and each track has its own tune.

## What changed
- **Engines** rise from 52 to 147 Hz with the speed, drop a little in a bend and are loud while a kart gains speed. Each of the four karts has its own pitch. A rival is heard
  from its side and quieter with the distance.
- **Grass, sand and contact:** noise under a player's kart off the road, and a thump when it touches another.
- **Two original tunes** of 32 bars, made from tables of notes at the start: Hayfield in G major, Copper Quarry in A minor. The select plays the chosen track's tune.
- **Square in the driver select** turns the music off and on, for all players. The choice stays between races.
- **An audio thread** (`engine/ps3/extra/ticker.c`) fills the sound every 4 ms, so a long frame no longer repeats old sound. Without it the game fills the sound once a frame, as before.
- The mixer has 10 loops beside its 8 voices. Everything that used it before gives the same samples.

## Decisions
- The owner heard the prototype on 2026-12-25 and approved the engine and both tunes. Notes, waves and gains are those.
- `game/kart/src/sound.c` reads the race and never writes it. The race, the rivals, the replay and their hashes did not change.
- The worst case of all sounds at once is 97 % of full scale, so nothing clips.

## Deferred (backlog, "From 052")
- The real audio port with the thread is heard only by the owner: RPCS3 in the container has no sound.

## Lanes and results
- `tools/checks.sh 052-kart-sound`, complete, ended ALL CHECKS PASSED in 16 minutes: host 67 passed, big-endian 46, ps3-emulator 5 (those of the kart racer, Input and Sound
  and the thread), 0 failed. The other 10 emulator tests and the switch lanes were not run: none reads a changed file.
- The replay's sound hash is the same on the host and in RPCS3.
- Not tested: a real audio port, a real PS3.

## Owner's checks and results
Open at the close, as in 044. Handed over 2026-12-25: Kart Racer 01.04. RPCS3 with the keyboard is enough for 1 to 5.
1. Three laps with one player: the engine does not tire, tells the speed, and a rival is heard beside and behind:
2. Both tunes are pleasant after three laps and remind of no known tune:
3. Beeps, lap and finish are clear over the rest; contact, grass and sand are clear and not annoying:
4. Square turns the music off and on, the choice stays after a race, the three lines can be read; pause and go on:
5. No crackle or stutter, also in the first countdown after installing; the thump does not come too late:
6. Two to four players on one television, and a real PS3 (HEN):

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
