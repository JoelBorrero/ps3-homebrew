---
status: draft
ticket: 052
base_sha: 25157edb8435df9b0175a3c6c8675346c099cd4d
lanes: host, big-endian, ps3-emulator
round: 1
---
# 052: Engine sound and music in the kart racer

## Goal
Each kart's engine is heard and rises with its speed. Contact and grass or sand can be heard. Each track has an original tune, which the players can turn off. One ticket is enough.

## Non-goals
- Sound files, a tune in stereo, sounds chosen by a pack, volume sliders, other sounds (skids, crowds, menu clicks).
- Less delay. Sound stays about 75 ms late; see "Checks for the owner", 5.
- Any change to the race, the rivals, the replay or their hashes. No change to what the other programs play.

## Evidence
Measured on 2026-12-25 with a prototype on a copy, unless it says "estimated". Players are the models of 047, not people. Nobody has listened yet: numbers cannot say whether it sounds good.

**The drone is real.** A kart is at top speed nearly all the time, so a tone that follows only the speed stands still: it changes by less than 1 % in 58 of 59 seconds of a race on HAYFIELD
and in 69 of 70 on COPPER QUARRY. With a tone that drops by up to 6 % in a bend, 3 of 59 and 7 of 70 are flat. The engine is also at half its loudness at a steady speed, and at full only while the
kart gains speed.

**Loudness.** Mean level of each part over a race on normal, in dB below full scale. "Event" is the weakest lap, finish or countdown sound against everything else, at its first tick, in the louder ear.

| Players | Own engines | Rivals | Tune | Event above the rest | Highest peak | Worst case by arithmetic |
|---|---|---|---|---|---|---|
| 1 | -29 | -40 | -28 | +10 dB | 0.44 | 86 % |
| 2 | -25 | -38 | -29 | +8 dB | 0.41 | 91 % |
| 3 | -27 | -42 | -29 | +7 dB | 0.37 | 94 % |
| 4 | -27 | none | -29 | +6 dB | 0.48 | 96 % |

The worst case adds the peaks of all sounds that can play at once, also four finishes in one tick. It stays under 100 %, so nothing can clip.

**Contacts** can be found without touching `race.c`: `race.contacts` grew, and the pair is within 2 1/16 units. Over 240 races and 56,709 touches of a pair none was missed. With one sound for each
new touch that involves a player, a race has 3.7.

**The same samples everywhere.** Waves, both tunes and two mixed races have the same hashes on ARM64 (clang, UBSan), x86-64 and big-endian. The replay's sound hash is the same in RPCS3 and on the Mac.
The replay's race hash did not change. All 40 checks of `mixer_test` pass, with their old checksums, and
`input_frames` prints its committed output in RPCS3. The normal build compiles, and the rivals' test takes 24 s in RPCS3 (19 s today, limit 60 s).

**Cost**, PowerPC instructions, counted in QEMU as in 047:

| | Instructions |
|---|---|
| A block of 256 frames today: silent, 8 sounds | 26,043, 56,794 |
| New mixer, no loop: silent, 8 sounds | 25,592, 56,340 |
| New mixer: 1, 5, 9 loops | 35,367, 74,474, 113,590 |
| The race's sound rules, a tick: 1 player, 4 players | 1,618, 1,157 |

There are 187.5 blocks a second. Nine loops are 21 million instructions a second, about 0.7 % of the PS3's main processor at one instruction a cycle (estimated). Making every sound at the start took
0.21 to 0.34 s in RPCS3. The two tunes take 6.3 MiB of main memory.

**A long frame.** Today the sound is written once a frame, 14 blocks (74.7 ms) ahead. A longer frame repeats old blocks. That was hardly heard with short beeps, but engines and music never stop, and the
backlog has long frames at start-up and when shaders compile ("From 013", "From 017"). In RPCS3, with a frame of 150 ms after every four of 20 ms, a loop pumped once a frame fell behind after each long one. A
thread that pumps every 4 ms never fell behind, and its longest pause was 14 ms.

**Buttons.** In the select, Square, L1 to R3 and START alone are free. In RPCS3's default keyboard setup Square is Z (from memory, not checked).

## Design
- **Mixer.** `struct mixer` gets `MIXER_LOOPS` (10) loops beside its 8 voices: `mixer_loop_start(m, n, samples, length, step)` and `mixer_loop_set(m, n, step, gain, pan)`. The step is Q16.16
  and samples are joined by straight lines. Step and both gains glide to their new values over 1,024 samples (21 ms), so nothing clicks. A silent loop costs nothing and stands still. `mixer_play` and
  the voices stay as they are, so a loop never takes a voice from a beep.
- **`game/kart/src/sound.c`** (integers only) makes the waves and has all rules. It reads `struct race` and never writes it. One call after each `race_step`.
  - **Engines:** loops 0 to 3, one wave of four uneven firings, 52 Hz standing still to 147 Hz at top speed. Each kart has its own pitch (100, 75, 112 and 89 %: D, A, E and C, which fit both tunes' keys).
  - **Who is heard:** all players' engines, each on the side of its view, but quieter with more players. A rival is heard as its nearest player hears it: from its side, quieter with the
    distance, silent from 45 units.
  - **Grass and sand:** loops 4 to 7, noise that grows with the speed, only under players' karts. Sand is higher than grass.
  - **Contact:** a thump when a player's kart touches another after 20 ticks apart. One at a time. Contacts between rivals are silent.
  - **Countdown, GO, lap, finish:** the same notes. The finish becomes one sample with both notes. The tune is at half for 0.75 s after a lap or finish.
- **`game/kart/src/music.c`** has two tunes of 32 bars as tables of notes, and renders each at the start to 24,000 Hz mono. HAYFIELD: G major, 136 beats a minute, 56 s. COPPER QUARRY: A minor, 112 beats, 68 s.
  The last 8 bars are nearly without melody, to rest the ear. Each tune has its own loop (8 and 9), so changing track does not click.
- **When there is music:** the select plays the chosen track's tune, so it needs no tune of its own. The countdown is without music. The tune starts from its beginning at GO. In a pause the engines are silent and
  the tune is at a third.
- **Music off: Square in the select**, for all players, also after confirming, since it changes nothing in the race. `SQUARE`, `MUSIC`, `ON` or `OFF` stand in three lines left of the portrait, where they
  also fit a quadrant at 720x480. Kept between races, on at first.
- **Audio thread:** new `engine/ps3/extra/ticker.c` runs a function every 4 ms in a thread of higher priority, with a mutex. The normal kart build pumps from it and holds the mutex only around calls into `sound.c`.
  Input and Sound keeps its loop. The test builds keep their simulated port and no thread.

## Acceptance criteria (testable)
- [ ] Old checksums and every old check of `mixer_test` and `mixer_bytes` pass unchanged, and so does `input_frames.expected`.
- [ ] A loop has the pitch of its step and no jump at its end; a new gain, pan or step makes no jump, the first sample included.
- [ ] Each kart's tone rises with every unit of speed. In a modelled race at most 15 % of the seconds have a flat tone.
- [ ] A rival gets quieter with distance, is silent from 45 units, and is heard on its side, also after the player turns round.
- [ ] By arithmetic from the real peaks and gains, no sum passes full scale with 1 to 4 players.
- [ ] Every countdown, GO, lap and finish sound is at least 5 dB above the rest at its first tick, in modelled races with 1 to 4 players.
- [ ] No contact of a player is missed, contacts between rivals are silent, and at most one thump plays at a time.
- [ ] A pause in mid-race silences engines and ground. Music off is silent in the select and the race. The tune is at its first sample at GO.
- [ ] Each melody fills 32 bars, no note crosses a bar, and the tune ends near zero.
- [ ] Hashes of waves, tunes and mixed races are the same on host and big-endian. The replay's sound hash is the same on host and in RPCS3.
- [ ] The replay's race hash, all rivals' hashes, and `race.c`, `kart.c`, `bot.c`, `replay.c`, `track.c` and `lineup.c` are unchanged.
- [ ] The normal build compiles without warnings, and `game/kart` builds without float registers.

## Files in scope
- `engine/include/engine/mixer.h`, `engine/src/mixer.c` - loops
- `engine/ps3/extra/ticker.h`, `ticker.c` - new, the thread and its mutex
- `game/kart/include/kart/sound.h`, `game/kart/src/sound.c`, `game/kart/src/music.c` - new
- `apps/kart/source/main.c` - calls to `sound.c`, Square, the three lines in the select, the thread, the sound hash; `apps/kart/Makefile` (comment)
- `tests/host/mixer_test.c`, `tests/big-endian/mixer_bytes.c` - new checks for loops, none removed
- `tests/host/kart_sound_test.c`, `tests/big-endian/kart_sound.c` - new, the second includes the first; both with `.expected` for the hashes
- `tests/ps3-emulator/kart_frames.expected`, `kart_rivals_frames.expected` - only `sounds finished` changes (16 to 15 and 42 to 43 in the prototype), and `kart_frames` gets a line `kart: sound hash`
- `tests/ps3-emulator/ticker_thread` with `.expected` - new, the only new emulator test
- `docs/kart.md`, `docs/input.md`, `.pipeline/052-kart-sound/checks.sh`

## Steps
1. The mixer's loops and their tests. The old checksums come first.
2. `sound.c` without music, then `kart_sound_test`. The prototype's numbers are the starting point; the owner's remarks on the WAV files change them before this step.
3. `music.c`, the hashes, the big-endian test.
4. `main.c`, the two expected outputs, the hash line. It is printed by the replay build only.
5. `ticker.c` and its test. The test holds the mutex and sees that the count stands still; lets go and waits for 100 calls while its main thread does nothing else; stops and sees no more calls. A clock is only its
   time limit. It prints no times.
6. Plant the faults below, one at a time, and write in the report which test caught each. Then the docs.

**Faults to plant.** All were tried on the prototype and caught.
- Mixer: gains jump (only the hash saw it: compare with the sample before the change); the loop's end not joined; the pitch ignored; the voices at half.
- Rules: no bend; tone falls with speed; a rival on the wrong side; no distance; rivals' contacts heard; no 20 ticks between thumps (only the hash); tune at 200; events at a third; no half tune at a lap (only the
  hash); music off ignored; engines run on in a pause (seen only when the pause is in mid-race); tune not from its start at GO; a note too long.
- New, not tried: the ticker without its mutex; `main.c` that ignores Square.

## Edge cases
- A pad that joins in the countdown takes a rival's engine, which from then on sounds as a player's. Players' gains change at once and glide.
- More than one contact in a tick: a thump on the side of the first player concerned.
- START back to the select silences the engines before the next race starts their loops again.
- Without an audio port (RPCS3 without firmware) the game runs as today, and the thread is not started.
- The thread stops before the port closes. `sound.c` prints nothing, so no `printf` is made under the mutex.
- Negative numbers are divided, never shifted. Samples and floats are in the machine's own order, as in 013.

## Lanes and checks
- host: `bash tools/host-lane.sh`, 0 failed, including `kart_sound_test` and `mixer_test`
- big-endian: `bash tools/big-endian-lane.sh`, 0 failed, including `kart_sound` and `mixer_bytes`
- ps3-emulator: `kart_frames`, `kart_rivals_frames`, `kart_packs_frames`, `input_frames` and `ticker_thread`, 0 failed
- `checks.sh`: `CHANGED_EXPECTED` has the two changed files, `PACKAGES` builds Kart Racer and Input and Sound. It also compares the unchanged files with the base, the hashes between lanes, and runs the new tests with UBSan.

## Checks for the owner
Before any code: listen to the WAV files of the prototype (names in the report to the coordinator), and say what to change. They are twice as loud as the game.
After it, RPCS3 with the keyboard is enough for 1 to 5.
1. Three laps with one player: does the engine tire? Does it tell the speed? Can a rival be heard beside and behind?
2. Both tunes: are they pleasant after three laps, and does either remind you of a tune you know? Only a person can tell. If so, that tune is changed.
3. Beeps, lap and finish are clear over the rest. Touch a rival, drive on grass and on sand: is each clear and not annoying?
4. Square in the select turns the music off and on, the choice stays after a race, and the three lines can be read. Pause and go on.
5. No crackle or stutter, also in the first countdown after installing. Does the thump come too late?
6. Two to four players on one television, and a real PS3 (HEN), when they are possible.

Decision for the owner: the taste, that is the engine and the two tunes in the WAV files. Nothing else.
