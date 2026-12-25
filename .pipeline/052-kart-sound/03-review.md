---
verdict: APPROVE
round: 1
---
# Code review

0 blockers, 0 majors, 2 minors, 6 nits. I found no way for the game to hang, crash, crackle or keep a sound that should stop. The real audio port with the thread has still never run: that part is read and simulated, not heard.

## Lanes run again
Only the tests this ticket touches, on a copy of the worktree. The complete run is open.
- host: `bash tools/host-lane.sh tests/host/{mixer,kart_sound,kart_replay,kart_bot,kart_lineup}_test.c` - 5 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/{mixer_bytes,kart_sound,kart_replay}.c` - 3 passed, 0 failed
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` with `kart_rivals_frames`, `kart_packs_frames`, `input_frames`, `ticker_thread`, `kart_frames` - 5 passed, 0 failed
- `ticket_before` of `checks.sh`, on the worktree in the container: nothing found. `ticket_after` was read, not run.
- The private word list finds nothing in the changed files.

## Can the game hang, crash, crackle or go silent?
| Case | Result | How |
|---|---|---|
| No audio port | The thread is not started, the frame's pump does nothing, voices fill up and new ones are refused | read, and the native loop |
| Mutex or thread cannot be made | One line, the mutex is removed again, the lock does nothing, each frame pumps | read, and the native loop (thread only) |
| Each of the 5 places with the lock | No return, print or wait inside; the lock is never nested | read, and `checks.sh`'s rule |
| Stop while the thread waits or sleeps | The stop lets go of the lock before it joins; the thread sees `stopping` at its next turn, at most a pause later | read, `ticker_thread` |
| SELECT and START, the PS menu's quit | Both leave through the end of the main loop: stop, then close the port. No exit is between the thread's start and that | read |
| A package closed in the middle | The system ends the process with its threads. No file or lock outlives it | read |
| Two hardware threads | The SDK's system calls are compiler barriers (`memory`). In the compiled `ticker_stop` and `loop` every store and load of `stopping` is between lock and unlock | disassembled |
| Priority | 500 goes before the main thread's 1001. A call is short and then sleeps 4 ms. The mutex inherits priority, so the main thread cannot be held back with the lock | read |

The real `main.c`, `ticker.c` and `sound.c` also ran natively with a real second thread: 9,000 frames, random buttons, pads that come and go, and a 60 ms frame after every 24.
ThreadSanitizer, ASan and UBSan found nothing. The longest time between two pumps was 8.5 ms, with 75 ms written ahead. With the lock made empty, ThreadSanitizer reported 34 races, so the check can fail. This run reached only one race start.

## Mixer
- **Old programs:** the base's mixer and the new one, 20,000 random cases, 95.9 million frames, voices only: 0 differences. Input and Sound's and SDL's audio code did not change.
- **Overflow:** the largest product, -32768 * 65536, just fits. A step of 4 on a loop of 4 samples stays inside. Ten loops and eight voices fit the sums.
- **Glides:** exact when they finish. After RACE OVER with the music off, all is zero from the 5th tick. A remainder below one gain unit stays in the engine loops, because each tick sets a gain and then 0. It makes no sound; it only costs time.
- **Transitions:** the largest step between two samples is 0.032 while driving, 0.024 at a pause and 0.037 when the music comes on. So none adds a click.

## The rules
The implementer's native loop, built again from its sources, passes for 1 to 4 players, a pad that joins, no port, no thread, and 720x480: 0 failed. `sound.c` takes the race as `const`, and the replay's and rivals' hashes are the base's.

**"4 dB instead of 5" is honest.** Six seeds, both tracks, 552 events:

| Players | Weakest event, first tick | Events under 5 dB | Under 4 dB | Weakest finish over its whole 0.5 s |
|---|---|---|---|---|
| 1 | 6.4 dB | 0 of 84 | 0 | 2.6 dB |
| 2 | 7.0 dB | 0 of 120 | 0 | 3.2 dB |
| 3 | 4.6 dB | 1 of 156 | 0 | 1.9 dB |
| 4 | 5.9 dB | 0 of 192 | 0 | 2.1 dB |

The finish fades, so over its whole length it is less far above the rest, but it is always the louder part. It should be heard; the owner's check 3 decides.

## The final WAV against the approved one
The tables of notes and drums, the waves' formulas and the gains are the prototype's; only names and layout changed. The two files have the same length and neither clips. Per 50 ms the level differs by 0.34 dB in the median, 2.2 dB at the 99th percentile
and 3.3 dB at most. Those come from two engines that beat against each other in another phase. I see nothing an ear would call a different sound. The file's peak is 0.74 (approved: 0.67); the files are written at twice the game's level, so that is 0.37 in the game, as the report says.

## Time in RPCS3
Whole runs, in seconds, 3 processors, base and new in turn, all with the right output. Another worker's small container may have run beside them.

| | Base | 052 |
|---|---|---|
| `kart_frames`, quiet | 28.1, 24.0, 25.0 | 31.1, 24.6, 26.6 |
| `kart_frames`, beside 6 busy loops | 99.9, 94.9 | 108.4, 92.2 |
| `ticker_thread`, quiet and beside the loops | - | 15.4 and 66.1 |

- On a quieter machine 052 took 21.4, 16.8 and 15.2 s.
- 052 adds about 1.7 s (7 %): the sounds made at the start and the loops. The spread between runs is larger than that.
- **The failure at 60 s was load, and the base fails in the same way.** It cannot decide the complete run: `tools/checks.sh:309` gives each emulator test 300 s, about ten times the quiet time and nearly three times the worst I made. The 60 s limit is only for a lane started by hand.
- `ticker_thread` prints no time and gave the right output beside the loops too. Its own limit of 30 s for 100 calls was not met.

## Planted faults
22 in `sound.c` and `mixer.c`, one at a time, against `mixer_test` and `kart_sound_test`.

| Result | Faults |
|---|---|
| Caught by a check of its own (12) | the number of players not updated when a pad joins; engines on after RACE OVER; no GO sound; no beep; old touches or old contacts kept in a new race; the select keeps gain 0; the wrong tune rewound; a loop that starts in its middle; silent loops that run on; a glide that does not end exactly; the tenth loop not mixed |
| Caught only by a hash or printed number (4) | an engine never louder when it gains speed; a turn that does not wrap; lap and finish on the wrong side; the lap's sound at a finish |
| Not caught by a lane (6) | ground not silenced; engines not silenced in the select; ground pitch without the speed; tune left at half at RACE OVER; the half tune kept in a new race; music turned on forgets the pause (it cannot happen: Square is read only in the select) |

Five more in a copy of `main.c`, against the lock rule in `checks.sh`: it caught a missing lock, a return under the lock, a missing unlock and the stop under the lock. It missed the mixer touched directly without the lock.
The native loop, which is not in the repo, catches the engines in the select. It does not catch the ground.

## Plan conformance
- Acceptance criteria met / missed: all met by what the lanes can show. The criterion "a pause silences engines and ground" is met by the code, but its ground half has no test that can fail (minor 1).
- The changed expected outputs: only `sounds finished` (16 to 15, 42 to 43) and the new line `kart: sound hash`, as the plan names.
- Out-of-scope changes: none.
- Size: two tables, one small thread module and one rules file. I would cut nothing.
- Owner's checks: open. They do not block the verdict.

## Findings
### [minor] No test fails when the ground stays on in a pause, in the select or after the race
- Where: `tests/host/kart_sound_test.c:393` and `:416`; the code is `game/kart/src/sound.c:119`
- Failing scenario: `silence_karts` silences only loops 0 to 3. A player who pauses on the grass hears its noise until the pause ends. All lanes and all hashes pass, because the test's kart is on the asphalt at that moment and its ground loop is silent anyway. I planted this and nothing caught it.
  The same goes for a select that does not silence the engines: only the native loop, outside the repo, sees it.
- Suggested fix: before the pause, and before a `kart_sound_select`, set `on_track` to 0 and a speed, tick and render, check that the ground is heard, and then expect `karts_silent()`. The code is right today.

### [minor] Two rules for grass and sand are in no hash either
- Where: `game/kart/src/sound.c:236` (the block for players' karts in `set_kart`); `tests/host/kart_sound_test.c:253`
- Failing scenario: the ground's pitch no longer rises with the speed, which `docs/kart.md` promises. Nothing fails, since the pitch is checked only between the tracks.
- Suggested fix: one check that the step at 20 units/s is above that at 8, on each track.

### [nit] `checks.sh` does not see the mixer changed directly
- Where: `.pipeline/052-kart-sound/checks.sh:50`. A `mixer_play` in `main.c` without the lock passes its rule. There is none today.

### [nit] Engines can be cut within one frame
- Where: `game/kart/src/sound.c`, `kart_sound_race`. When START ends a race that still runs and every player confirms in the very next frame, the loops start again at full gain. The step is 0.066 of full scale, twice that of normal driving. It needs two presses 17 ms apart.

### [nit] Comments that are no longer true
- Where: `engine/ps3/extra/audio.h:2` and `:21`, `audio.c:3`, `pad.h`: "only apps/input" and "once per frame". Kart Racer's thread now calls the pump every 4 ms. The report names the files; the backlog is enough.

### [nit] "At least 20 ticks after the last touch"
- Where: `docs/kart.md`, the table of sounds. The code asks for more than 20.

### [nit] The report's reason for the 60 s failure is right, but it leaves out the limit that counts
- Where: `02-impl-report.md`, "Lanes run". It says that a second failure in the complete run would prove the reading wrong. That run's limit is 300 s, so the 60 s cannot be met there.

### [nit] The select at 720x480 with 2 to 4 players
- Where: `apps/kart/source/main.c`, `layout_select`. The three new lines fit at every size: the narrowest view leaves 11 pixels at the edge. The older lines below the portrait overlap there with 3 and 4 players, and a driver's name of 12 wide letters runs off the screen. Both were so before.

## Still open
- The complete run of `checks.sh`, with `main` merged in.
- The owner's ears: checks 1 to 6. Check 5 is the only test of the real port together with the thread.
- A real PS3.
