---
verdict: PLAN_CHANGES
round: 1
---
# 052: plan review

The design holds: the thread, the mixer's arithmetic, the rules for who is heard and the worst case are sound. Three things must change before the code: Square has no test that can fail,
the big-endian test is too slow for its lane, and a pause in the countdown starts the music. 0 blockers, 3 majors, 6 minors, 7 nits.

The owner has approved the engine and both tunes as they sound in the prototype. Nothing below asks for other notes, waves or gains.

"Measured" is native ARM64 code on the Mac, on a copy of the prototype, unless it says container or RPCS3. The normal build, the select and the real audio port were read, not run.

## Checked and found right
- **Is a thread needed?** Yes, for RPCS3, where the owner plays. A single long frame cannot be pumped from inside. On a real PS3 it is a safeguard: I know of no frame there longer than 75 ms.
- **Priority and deadlock** (read). The thread touches only the mixer and the port, never `struct race`. There is one mutex, and neither side waits for anything else while holding it. The PS menu, SELECT with START
  and a closed package all leave through the end of the main loop, so one stop before `audio_close` is enough.
- **`ticker_thread` can be built so that it does not fail by chance.** I wrote its three parts and ran them in RPCS3, four rounds each time:

  | | Calls during a hold of 100 ms | 100 calls take | Calls after the stop |
  |---|---|---|---|
  | Quiet, 3 processors | 0 | 0.49 to 0.51 s | 0 |
  | Beside 6 busy loops | 0 | 0.82 to 0.92 s | 0 |
  | Fault: no mutex, quiet and busy | 16 and 11 | 0.58 and 0.91 s | 0 |

  The whole run took 9 s, and 42 s beside the busy loops (lane limit 60 s).
- **Mixer arithmetic** (read). At the largest sample and gain a product just fits in 32 bits, ten loops and eight voices fit in the sums, and a step of 4 on a loop of 4 samples wraps correctly. UBSan and ASan are clean while the waves and tunes are made.
- **Worst case.** With the real pans I get 86, 92, 95 and 97 % (the thump taken at 16,000, not its real 15,087). Both tunes during a change stay under one tune's peak, since both glide in straight lines.
- **Tunes.** Their sum before the doubling peaks at 23,140, so nothing wraps in 16 bits. They end at -2 and 2.
- **Distance.** A rival past 45 units is really silent, not only in its target: 0 of 89,506 ticks had any gain left.
- **Memory and start.** 6.3 MiB is small beside the PS3's 256 MB. I estimate 0.3 thousand million instructions for the tunes, so 0.1 to 0.3 s on a real PS3. Whole tunes are the better choice: mixing notes live needs a sequencer under the mutex, and
  four or five more voices.
- **The three lines fit** (calculated) at 1920x1080, 1280x720, 960x1080, 720x576 and 720x480 with 1 to 4 views. The tightest is a quadrant 358 pixels wide: 115 pixels beside the portrait for 96 of text. The map is on the other side.

## Majors

### M1. Square, and the fault planted for it, have no test that can fail
"Faults to plant", "Files in scope" and the criteria. Square is handled in `select_step`, which only the normal build has (`KART_PADS`). No lane runs that build; `.pipeline/backlog.md:310` says so, and M2 of 049's review was the same gap.
Failing scenario: `main.c` ignores Square, or a player who has confirmed cannot use it. Every lane passes, and step 6 asks which test caught the fault: none can.
The plan also does not say what happens when two players press Square in one frame.
**Change:** put the rule in a small function in `sound.c` (`lineup.c` must stay unchanged): music on or off, players, who pressed, giving the new state. Test it in `kart_sound_test`: one press, two in one frame, a confirmed player. Plant the fault there.
The line in `main.c` stays with the reviewer and owner check 4. Say in the evidence that the prototype's normal build calls only `kart_sound_race` and `kart_sound_tick`: the select, the pause, Square and the thread have not been compiled in it.

### M2. The big-endian test takes 36 s of a limit of 60 s
"Files in scope": `tests/big-endian/kart_sound.c` includes the whole host test. Measured in the container with 3 processors: the prototype's `t.c` takes 1.5 s on x86-64 and **36.4 s** under QEMU. `tools/big-endian-lane.sh` stops a test at 60 s.
Failing scenario: a complete run beside another worker's container makes it 1.7 times slower, and the lane fails with a timeout and nothing wrong. My ticker calls got 1.8 times slower beside busy loops.
**Change:** the big-endian test makes only the hashes of waves, tunes and two mixed races, as the prototype's `hash.c`. That took **1.3 s**. The loudness and the modelled races stay in the host test. Do not raise the limit.

### M3. A pause in the countdown starts the music
"When there is music". The plan says that the countdown has no music, and that in a pause the tune is at a third. It does not say which rule wins, and no criterion covers it.
Failing scenario, measured with the prototype's rules: START in the countdown plays the tune at a third. START again plays it at full for the rest of the countdown. At GO it is cut in one sample to begin again, a jump of up to 0.077 of full scale: a click.
**Change:** `kart_sound_pause` plays the tune only when the race is running. Add a check: pause and go on in the countdown, the tune's gain stays 0 until GO. Plant the fault.

## Minors
- **m1. A glide does not arrive: it jumps the rest.** `d = (to - now) / 1024` drops up to 1,023 of 65,536, which `add_loop` adds in one sample at the end. A constant wave of 16,000 jumps by 0.0079 of full scale; an exact glide moves 0.00048 at most.
  So criterion 2 is not met. The prototype's test does not see it, because it uses gain 256 and pan 0, the one case that divides evenly. The same loss keeps engines humming after RACE OVER: each tick sets a gain and then 0, so the glide starts again
  each time and stops short. Measured 5 s later with the music off: -44 to -49 dB, without end.
  Change: keep step and gains times 1,024 inside the loop (they fit in 32 bits) and divide when used. Tried: the largest jump becomes 0.00048 and the hum 0. Test several gains and pans, and silence after RACE_OVER. Do this in step 1, before any hash is recorded.
- **m2. Two criteria are true only for the races that were picked.**
  - "At most 15 % flat" depends on the player. Over 192 races with one player:

    | Model | HAYFIELD, mean and highest | COPPER QUARRY, mean and highest | Races over 15 % |
    |---|---|---|---|
    | expert | 14 %, 18 % | 24 %, 28 % | 36 of 48 |
    | good | 4 %, 8 % | 6 %, 13 % | 0 of 48 |
    | casual, beginner | 0 % | 0 % | 0 of 96 |

  - "At least 5 dB" fails in 3 of 1,152 events with 4 players, by less than 0.1 dB. With 1 to 3 players the weakest is 5.7 dB.

  Change: name the models, seeds and tracks in both criteria, and put the expert's row in the evidence. The sound itself is approved, so it stays.
- **m3. When the thread cannot start.** The main loop no longer pumps, so a failed `sysThreadCreate` or `sysMutexCreate` means a silent game with no message. Change: print one line and pump from the frame, as today. Then the lock must do nothing.
- **m4. No lane runs the locking in `main.c`.** Failing scenario: the lock is missing around `kart_sound_race` in `start_race`, which clears loops while the thread mixes them on the other hardware thread. Change: list the places in the plan (race, tick, select, pause, music) and
  have `checks.sh` or the code review compare them. Also say that the stop is never called with the mutex held, and use `SYS_MUTEX_PROTOCOL_PRIO_INHERIT`; the SDK's default is priority without inheritance.
- **m5. Two faults are caught only by the hash:** no 20 ticks between thumps, and no half tune at a lap. A hash is recorded from the new code, so a fault that is there from the start is recorded with it. Change: check both directly. Two touches 10 ticks apart give one thump and 30 apart give two;
  after a lap the tune's target is half for 45 ticks.
- **m6. "No contact is missed" is nearly true.** In 480 other races 2 of 130,872 touches were missed, when a third kart pushed the pair apart in the same tick. In 11 ticks a thump played when only rivals had touched and a player was within 1/16 unit. Nobody will hear it.
  Change: correct the evidence and `docs/kart.md`, and let the criterion name its races.

## Nits
- "A thump on the side of the first player concerned": the prototype takes the last player who touches a rival. Say which one is meant.
- With 4 players the last finish is not at half tune (0 of 10 races): the race is over in the same tick. The engines are silent then, so the sound is clear.
- The worst case for 3 players uses a pan of 136 for the rival where 184 is possible. It is 95 %, not 94 %.
- The calm bars are at 42 to 56 s and 51 to 68 s after GO, and the join is at 56 and 68 s. The first kart finishes after 58 to 77 s and 70 to 91 s. So the last lap has the least melody. The owner heard whole races in the WAV files; keep it unless they mind.
- `step / 1000 * kart_pitch` rounds to 67 tones, up to 47 cents apart at low speed. It is part of the approved sound, but it also raises the expert's flat seconds (from 16 to 24 % on COPPER QUARRY).
- Square is Z in RPCS3's default keyboard setup: that is my memory too, not a check. It is the brake, so the owner knows the key.
- `ticker_thread` needs numbers in the plan: hold the mutex for 100 ms, wait at most 30 s for the 100 calls.

## The melodies
Compared by intervals with 28 well-known tunes, nearly all traditional, written from memory. HAYFIELD's notes 4 to 9 (E D B G A B) are the same steps as in "Oh! Susanna", and notes 3 to 9 as in "Loch Lomond". Both are old folk tunes, the rhythm differs, and the tune goes elsewhere before and after.
COPPER QUARRY shares at most 5 notes with any. Its first bar (A C D E) opens like many minor tunes. I found no copy. I could not compare with other racing games: I do not know their notes well enough to write them down.

## If notes or gains change after all
These would need new numbers: every sound hash, the 5 dB, the 15 %, the worst case, and `sounds finished` when a length changes. The rules (distance, side, contacts, pause, GO, 32 bars) would stay.

## Size of the plan
One ticket is enough and I would cut nothing. M2 makes it smaller.

## Still open
- The real port with the thread, in RPCS3 with firmware and on a real PS3. No lane has a port, so owner check 5 is the only test.
- The mixer's time on a real PS3. 0.7 % assumes one instruction a cycle. Even at three times that it is small.
- How the three lines look, and whether an old television cuts the 9 pixels at the edge of a quadrant at 720x480. The HUD starts at 12.
