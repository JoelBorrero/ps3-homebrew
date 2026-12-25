---
verdict: PLAN_CHANGES
round: 1
---
# 047: plan review

The driving rule is sound: I could not stop a rival, and the numbers are exact. The changes are about the race it gives, the easy level, and
what the tests can see. 0 blockers, 3 majors, 10 minors, 3 nits.

"Measured" is native ARM64 code on the Mac, with the planner's prototype in the plan's final form (`lab/bot2.c`, without the special cases for a
target behind the kart). I started no container and no emulator. The select, joining, results and early START were read, not run.

## Checked and found right
- **Rivals finish.** 10,368 rivals in 5,184 races, 72 seeds on each level, with 1, 2 and 3 players. None failed; the slowest took 85.0 s. The longest time a
  rival needed for 10 units of progress was 1.6 s. The players stood still, held a wall across the road at any of 24 places (the finish line too), held it facing the
  traffic, crept side by side, pushed one rival off all race long, hunted one rival together, boxed one in, or pressed random buttons.
- **Backwards.** 2,592 karts facing exactly backwards at full speed, on every segment, some of them close together: all finish, the slowest in 85.6 s. So the special cases can go.
- **Exactness.** 30 whole races with large seeds give one hash with `-O0`, `-O3` and x86-64 code. UBSan reports nothing, also with seeds round 2^32. No signed
  shift, and no result that depends on the order of evaluation. The number of frames is safe as a seed.
- **Contacts are gentle.** A contact never changes a kart's speed. With the good, casual and beginner models no player left the road within 0.5 s of one, in 540 races.
  The longest meeting was 4.7 s, and the largest push, added up, 6.3 units.
- **Joining** (read). Nothing moves in the countdown and the join comes before the ticks of its frame, so the last tick is safe. A pad that leaves and
  comes back in the same slot keeps its player. A stand-in for pad 1 is replaced as today. The default pack alone has drivers enough for 4 karts.
- **Text.** At 1280x720 the results (28 characters, 448 pixels) fit a quadrant of 638, and the level line ends inside the panel. 1,200 characters are enough.
- **Cost.** The planner's log agrees with about 920 instructions a tick and 400,000 at the start. Rivals decide on different ticks. 12 karts are fewer than today's 16.

## Majors

### M1. On easy and normal the rivals do not race each other
"Who is who" and "Speed" in the design; criterion 4; "All 6 finishing orders of the three rivals occur".
The orders come from the deal, not from the race. Each rival keeps one pace, and 24 small changes of it average out.
Failing scenario, measured, 60 seeds a level with a parked player:

| Level | The finishing order is the order of the paces | Passes between rivals after the first 10 s, a race |
|---|---|---|
| Easy | 60 of 60 | 0.5 |
| Normal | 60 of 60 | 0.4 |
| Hard | 25 of 60 | 1.6 |

So the winner among them is fixed at the start, and they drive apart. Criterion 4 passes all the same: it counts 6 deals.
**Change:** add a part of the pace that changes once a lap, from the same noise (one line). With 2.5 units/s and the easy level of M2, passes go to 1.4, 1.8 and 1.8,
and the casual model finishes 1st to 4th in 5, 37, 16 and 2 races, where it now finishes 2nd or 3rd only (52 and 8). No rival was faster than 57.6 s.
Replace the count of orders by: over the fixed seeds, rivals pass each other at least once a race on average after the first 10 s, on each level.

### M2. The easy level fits a model that makes no mistakes
"The levels", row Easy. The models know in advance where the kart will be when their late input arrives (`human.h` runs `kart_step` ahead), and they never leave the road
for long. The beginner's 60 races all take 74.9 to 78.4 s. No beginner drives like that. The ranking of the models can be trusted; the seconds cannot, and least for a beginner.
I gave the beginner slips: it holds its last input for a moment. These rates are my guess too.

| Beginner on easy | Mean time | Places 1 to 4 in 60 races | A rival within 50 units in laps 2 and 3 |
|---|---|---|---|
| The planner's | 77 s | 0, 50, 10, 0 | 97 % |
| Slips 0.5 s about every 8 s | 83 s | 0, 5, 27, 28 | 73 % |
| Slips 0.75 s about every 5 s | 94 s | 0, 0, 1, 59 | 10 % |

Failing scenario: a first-time player who runs onto the grass every few seconds is last, and alone from lap 2, on the easiest level. On normal and hard such a player sees even less.
**Change:** spread the easy level downwards. With paces of 24.5, 22.5 and 20 and M1's change, the three rows become: 7, 44, 9, 0; 1, 13, 42, 4; and 0, 0, 7, 53, with a rival
near for 74, 66 and 27 % of the time. With 24.5, 21.5 and 18.5 and 3 units/s a lap the last row becomes 0, 0, 31, 29 and 46 %, but the rivals drive farther apart. Either is better than now.
Put slips in the models, and say in "Evidence" that a beginner's time is unknown by 20 s or more.

### M3. No lane runs what the normal build does with a player
"`kart_rivals_frames`": "The players' karts are driven by the rule too"; criterion 1.
The prototype calls `bots_drive(&bots, &race, 0, all)` in the test build and `players` in the normal one. Failing scenario: the normal line says 0, or `players` is not updated when a pad joins. Then a rival's rule
drives a player's kart, and every lane passes. Criterion 1 ("driven by `bots_drive`", 1 to 4 players) has no check that can fail.
**Change:** the test build makes the players' inputs first, as pads would, with a separate call, and then goes through the same `tick` with `first = players`. The result is the same, so the hashes stay.
`kart_bot` checks that `bots_drive` leaves the inputs below `first` as they were, for 1 to 4 players. The step "a pad joins" (count, drivers, pads) is one function in `lineup.c`, so `main.c` only calls it.

## Minors
- **m1. The 60 s limit has no warning.** Measured with a steady driver, 30 races a level: at 18 units/s (100 s) nobody is cut off. At 14 units/s (124 s) it is 0 of 30 on easy, 28 on normal and all 30 on hard. The two slip models of M2
  are never cut off. So the limit is long enough for most, but a small child on normal sees the race stop in mid-lap. Change: keep the rule, and show the seconds left in the view of a player who still drives. State the limits in the docs: about 132, 121 and 118 s.
- **m2. The emulator test was never run within its limit.** It passed no run with the lane's 60 s: only one with 150 s. Change: use 48 ticks a frame from the start (about 280 frames). The hashes do not depend on it.
- **m3. One push of the stick changes two things.** Left and right pick the driver, up and down the level, each from 60 % of the travel. A diagonal push gives 70 % on both, so a player who picks a driver also changes everyone's level. Change: only the larger axis counts.
- **m4. Small screens.** `video.c` falls back to 720x480. A quadrant is then 358 wide, and a line of results 448: it runs into the next view. In the select the lines below the portrait already fall outside today, and the new level line does too. Change: say in the docs that 3 and 4 views need 720p, or leave out the name's padding there.
- **m5. "Never overwritten" is not true for a joining pad.** The prototype writes the rival's driver into the choice of a player who joins, so the driver that player had in the last race is lost. Today it is lost too (first driver). Change: say so, or keep the last choice when no other kart has it.
- **m6. The host test's time.** In the planner's container log 3 races took 0.117 s, about 40 ms each, not 4. The list in "Tests" is about 130 races, so 3 to 5 s of the 10 s, on a loaded Mac perhaps all. Change: at most 100 races, or two test files.
- **m7. A cast before the clamp.** In `bots_init`, `(int32_t)(-num * KART_ONE / den)` is cut to 32 bits before `kart_clamp`. On this track it is harmless. For "any track" with nearly parallel neighbours it can give a wrong side. Change: clamp in `int64_t`.
- **m8. The code that ran is not the code of the plan.** The emulator and big-endian runs used `repo/game/kart/src/bot.c`, which still has both special cases and a brake. The plan leaves them out. Change: say so in "Evidence"; step 1 repeats the hashes.
- **m9. "The worst frame is today's"** holds for the karts and for the race logic. It does not hold for text: with 4 players the results add about 450 characters a frame to today's most. The race is over then, so it hardly matters. Change: say it, and note the frame time on the results screen in owner check 4.
- **m10. Criterion 3 breaks when the owner tunes.** The plan expects the owner's play to change the level table, and then an approved range fails although nothing is wrong. With M1's and M2's change the mean on easy is 82.0 s, on the edge of 74 to 82.
  Change: keep what must hold for any table: easy slower than normal, and normal than hard, by at least 3 s in the mean (5.4 s or more in both tables), and no rival faster than 57 s (57.6 with the change). Today's times go in the docs and the report.
  Criterion 4's 200 contacts can stay: 157 now, 162 with the change, and 231 with the planted wrong sign, all with the casual model and seeds 0 to 11. With the beginner model it would not hold (234 to 446), so name the model in the criterion.
  The missing wrap at the line is shown by the hash only, and a hash is recorded again at every tuning. Add a small test: a kart just across the line, and the rival behind the line steers round it.

## Nits
- The emulator test ends with `kart: replay ended early after 3852 ticks`, which reads as a fault. Print another line in that build.
- A player who is ready still sees `UP DOWN: RIVALS ...`, but the buttons do nothing.
- After a join the TTY says `kart: players <n>`, but not which driver the new player has.

## Size of the plan
It fits the goal. The list of 4 places and the early START are needed once rivals still drive after the player. I would cut nothing. M1 to M3 add few lines.

## Still open
- Fun: only the owner's play can tell. Ask the owner for the place and the time of a first race on easy, before any practice.
- The emulator test's time on a quiet machine, and everything that needs a pad or a picture.
- The frame time on a real PS3. The start of a race costs about 400,000 instructions once; I expect no visible stop, but nobody has measured it.
