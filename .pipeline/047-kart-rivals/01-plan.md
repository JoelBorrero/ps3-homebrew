---
status: approved
ticket: 047
base_sha: 07058358b4c5e7b614f6d93c0f5f094fbdde972c
lanes: host, big-endian, ps3-emulator
round: 1
---
# 047: Computer rivals in the kart racer

## Goal
Every race has 4 karts. The computer drives each kart that has no player, so one person with one controller has a race. The players choose
how good the rivals are: easy, normal or hard.

## Evidence
These are the draft's numbers. The review (`00-plan-review.md`) confirmed the rule in 5,184 more races and changed the level table (M1, M2),
so the times and places here are not the final ones: those are in the report. The emulator and big-endian runs used a rule that still had
the special cases left out below (m8), so step 1 repeats the hashes. A real beginner's time is unknown by 20 s or more (M2).

Measured on 2026-12-24 with a prototype in a scratch copy: the rule, the game around it and an emulator test. "Models" are scripts that
imitate a person (late reactions, D-pad or stick, a wandering line). No person drove, so the human times are estimates.

**The rule holds up.** No rival failed to finish 3 laps in any of these:

| Situation | Races | Slowest rival |
|---|---|---|
| Players who stand still, reverse, drive the wrong way, park on the road, hunt rivals head-on, crawl in front of them, or push them off; 1, 2 and 3 players, 3 levels | 630 | 84.6 s |
| Four karts dropped at any place and heading, or all on one point | 1,200 | 109 s |
| One kart moved up to 10 units and turned at random every 1.5 s | 600 | 135 s |

The autopilot's rule also always finished in a smaller run of the same behaviours. Its faults are others: one level, and the same race every
time.

**The levels** (whole race; 60 races a level with a parked player, 20 a model alone, 60 a model against its level)

| Rivals | 1st, 2nd, 3rd, mean | Fastest and slowest | Flying laps | Model of a person | Its race | Its mean place against that level |
|---|---|---|---|---|---|---|
| Easy | 72.2, 77.8, 82.7 s | 70.8 to 84.6 s | 22.8 to 28.4 s | beginner | 76.9 s | 2.2 |
| Normal | 61.3, 64.8, 69.0 s | 60.3 to 70.3 s | 19.5 to 23.4 s | casual | 64.3 s | 2.1 |
| Hard | 58.7, 59.6, 60.8 s | 57.8 to 61.4 s | 18.9 to 20.3 s | good | 60.0 s | 2.6 |

An expert model (57.9 s) beats hard every time. The fastest race a search found is 56.9 s, with laps of 18.65 s. Against its level a model
gains a place about 1.5 times a race and loses one 2.3 to 3.2 times. All 6 finishing orders of the three rivals occur. All three rivals were
in one line, nose to tail, for 0.2 % of the time on easy, 0.3 % on normal and 6 % on hard. Steering round other karts cuts contacts on
normal, with the casual model, from 401 to 149 a race.

**The same on every machine.** Three whole races gave the same hashes on arm64, x86-64, big-endian PowerPC and in headless RPCS3.

**What exists stays.** With the prototype in, `kart_frames` and `kart_packs_frames` print their committed output in RPCS3, and the normal
build compiles. `kart_packs_frames` timed out once at 150 s on an overloaded Mac, then passed; the base passed too (both with a limit of 200
s). The select, joining, results and early START were built but never seen or tried: headless RPCS3 has no pads and no picture.

**Cost.** Three rivals take about 920 PowerPC instructions a tick, and about 400,000 once at the start of a race. One tick of a 4-kart race
takes about 2,400. Drawing: 1 to 3 views draw 4, 8 and 12 karts, and the 4-player game already draws 16. So for karts and race logic the
worst frame is today's (reasoned, not measured: headless RPCS3 draws nothing, and no PS3 was used). Text can be more: with 4 players the
results add about 450 characters, once the race is over.

## Decision for the owner
None. The level numbers are one table, and the owner's play can change them.

## Non-goals
- Catching up: rivals never slow down or speed up because of where a player is. No items, no drafting, no change to the physics or `race.c`.
- A race without rivals, or a level for each rival.
- A pad that joins after GO, or a rival that takes over the kart of a pulled-out pad.
- The backlog's select fault (a pad pulled out before it confirms blocks the start), a second track, engine sound.

## Design
- **`bot.c`** has its own `struct bots` (level, seed, held inputs), outside `struct race`, so `race_hash` keeps its meaning. It writes only
  a `struct kart_input`, as a pad does. Integers only, `int64_t` products, no clock.
- **Line.** At the start of a race each control point's side offset is pulled onto the chord of its neighbours, 200 times, within 5 units of
  the centre (limited in 64 bits, m7). That gives the short way round for any track. Each rival follows a share of it, plus an offset that
  changes every eighth of a lap.
- **Speed.** Each rival has a pace. One part of it changes every eighth of a lap, another once a lap, by up to 2.5 units/s on every level
  (M1). Above its pace a rival lifts the throttle. It never brakes.
- **Who is who.** Each level has three paces and three shares of the line. The seed deals them to the karts.
- **Other karts.** A kart from 2 units behind to 4 units ahead, plus one second of closing speed, counts as near. The rival takes the
  cheapest of its own line and 2.6 units either side of each near kart: near its line, near where it is, on the road, and free.
- **Steering** is the autopilot's: aim 11 or 12 units ahead, steer by the sine. Each rival decides every 4 ticks, on its own tick. The
  autopilot's special cases for a target behind the kart are left out: without either of them 36 races and 20 random starts did not change
  by a bit.
- **Seed:** the number of frames shown so far, printed on the TTY. Tests give their own.

| Level | Pace, units/s (top speed 30) | Share of the line, % | Pace changes by, in an eighth of a lap | Offset, units | Aim, units |
|---|---|---|---|---|---|
| Easy | 24.5, 22.5, 20 | 40, 20, 0 | 2 | 2 | 11 |
| Normal | 28.5, 27.2, 26 | 70, 45, 20 | 2 | 1.5 | 12 |
| Hard | 30.5, 29.8, 29 | 95, 80, 60 | 1.5 | 1 | 12 |

**The game around it**
- **Level:** up and down (D-pad or left stick) in the driver select, by any player who has not confirmed. One level for all, normal at
  first, kept between races. Of the stick only the larger axis counts (m3). Each panel shows `UP DOWN: RIVALS NORMAL`; a player who has
  confirmed sees `RIVALS NORMAL`; with 4 players the line is not there. In RPCS3 the keyboard's D-pad and stick keys do it.
- **Drivers:** rivals take the first drivers that no player and no other rival has. They never change what a player chose.
- **Views and HUD:** one per player, as today. Positions count all 4 karts. Players keep the front of the grid.
- **Joining:** a pad that connects during the countdown takes over the next rival's kart. The player keeps its last choice when no other
  kart has that driver, and else takes the rival's (m5). The countdown runs on. The TTY names the new player's driver. Today it gets the
  first driver. After GO it waits for the next race, as today.
- **A pad pulled out** in a race leaves its kart without input, as today; rivals drive round it. Plugged in again, it drives on.
- **The end:** `race.c`'s rule stays: all 4 finished, or 60 s after the first finisher. This is new for a lone player, who had no limit
  before. From the first finish on, a player who still drives sees the seconds left (m1). The docs state the limits. When every player has
  finished, START goes to the select at once, without waiting for rivals. Until then START pauses.
- **Results:** once every player has finished, or the race is over, each view lists the 4 places with driver and time (`-:--.--` for a kart
  still driving).
- **Sounds:** laps and finishes of players only. TTY: `kart: rivals <n> <level> seed <s>`, `kart: rival <kart> finished <place> <time>`.

## Acceptance criteria (testable)
- [ ] Every race has 4 karts, for 1 to 4 players. `bots_drive` leaves the inputs below `first` as they were, and `main.c` has one call of it
      for the rivals, in `tick`, for every build. The emulator test fails when that call gets 0, or when a joining pad does not change the
      number of players (M3).
- [ ] Every rival finishes 3 laps with 1, 2 and 3 players who stand still, reverse, drive the wrong way, park on the road or drive at
      rivals, on each level; and from any place and heading, also after random pushes.
- [ ] For any level table (m10), over seeds 0 to 11 with the casual model: the mean race time of rivals on easy is at least 3 s above
      normal, and normal at least 3 s above hard. No rival is faster than 57 s. With a parked player, as in the review, the order among
      rivals changes at least once a race on average after the first 10 s, on each level (M1). Contacts stay at or below 200 a race on
      average. One seed always gives one race.
- [ ] A rival just behind the line steers round a kart just past it (m10).
- [ ] Rivals only write inputs: `kart.c`, `race.c` and `track.c` do not change, and `race_step` moves all 4 karts by the same rules.
- [ ] The race hashes of `kart_bot` are equal in the host, big-endian and PS3 emulator lanes.
- [ ] `replay1.h`, `replay1_hash.h`, `kart_frames.expected` and `kart_packs_frames.expected` do not change.
- [ ] `lineup.c` gives, for every number of players and choice: 4 karts, no rival with a driver already taken, and a joining pad that moves
      no other player. A diagonal push of the stick is one press.
- [ ] Three rivals take at most 2,000 PowerPC instructions a tick. The report gives the command and the number.

## Files in scope
- `game/kart/src/bot.c`, `game/kart/include/kart/bot.h`: new, the rule and the level table.
- `game/kart/src/lineup.c`, `game/kart/include/kart/lineup.h`: new and small. Who drives which kart: `join_players` moved out of `main.c`,
  the step "a pad joins" (count, pads, drivers), the rivals' drivers, "every player has finished", the seconds left, and the stick's larger
  axis. Pads cannot be tested in the emulator, so this part is kept where the host can.
- `apps/kart/source/main.c`: the points above, `TEXT_CHARS` 1,200, and `KART_RIVALS_TEST`. `apps/kart/Makefile`: that switch.
- `tests/kart/models.h` (the scripted players), `tests/kart/levels.c` (prints the level table, run by hand): new.
- `tests/host/kart_bot_test.c`, `tests/host/kart_levels_test.c`, `tests/host/kart_lineup_test.c`, `tests/big-endian/kart_bot.c`, their
  expected files, and `tests/ps3-emulator/kart_rivals_frames/` with its expected output: new.
- `docs/kart.md`: select, controls, players, rules, HUD, TTY, tests, checklist.
- `.pipeline/047-kart-rivals/checks.sh`: float-free builds and UBSan as in 017, and equal hash lines in the three expected files.

045 also changes `apps/kart/Makefile` and `docs/kart.md`. Its changes are elsewhere in both files: take them in after it merges, and move
`base_sha`.

## Steps
1. `bot.c` with its host and big-endian tests. Record the hashes.
2. `lineup.c` with its test.
3. `main.c`: 4 karts, rivals' inputs, drivers, events, joining. Then the level in the select, the results and the early START.
4. `KART_RIVALS_TEST` and the emulator test. Then the docs and `checks.sh`.
5. Plant the faults below, one at a time, and list in the report which test caught each.

## Tests
- **`kart_bot`** (host): the odd players on each level with 1, 2 and 3 players; starts from any place; pushes; inputs below `first`; the
  kart across the line; three whole-race hashes. Seeds are fixed. The level criteria are in a second file, `kart_levels` (host only), so
  that each has fewer than 100 races and fits the lane's 10 s (m6: about 40 ms a race in the container). Big-endian runs the hashes and a
  few of the races.
- **`kart_rivals_frames`** (RPCS3): `KART_RIVALS_TEST=1`, a variant of the replay build. Three races with 1, 2 and 3 views on easy, normal
  and hard, 48 ticks a frame (m2). The players' inputs are made before `tick`, as pads would, by a second `struct bots` with another seed.
  So a rival's rule on a player's kart changes the hash. The second race starts with 1 player, and the other joins in the countdown. It
  prints players, rivals, finishes and the three hashes, which are `kart_bot`'s. It shows no picture, and it tests neither pads nor the
  select.
- **Faults to plant.** Tried on the prototype, with what showed it: steering to the wrong side (80 of 80 not finished); one level for all
  (equal means); no pace limit (easy at 61 s); no seed (4 orders in place of 12, counting the player's place); no steering round karts (443
  contacts in place of 119); the wrong sign on a side that is taken (178); no wrap of the distance at the line, and a decision every 8 ticks
  (hash only). Not tried yet: `first` 0 in `tick`; a join that does not change the number of players; no part of the pace per lap; a
  big-endian slip such as reading the noise through bytes (hash); a rival given a taken driver; a joining pad that moves a player; an input
  written for a player's kart.

## Edge cases
- Two karts on one point; a kart exactly backwards, or in a corner of the world; a finished kart that rolls to a stop on the road.
- Dropped to 1 player after 4: the rivals' drivers must not replace the choices of players 2 to 4.
- 4 players: no rivals, no level line, no `kart: rivals` line.
- Pause: no tick, so no decision. The seed and the noise are unsigned; no shift of a negative value.

## Lanes and checks
Through `tools/checks.sh 047-kart-rivals`; it must end `ALL CHECKS PASSED`.
- host: `kart_bot`, `kart_levels`, `kart_lineup` and the four older race tests pass.
- big-endian: `kart_bot` prints the host's hashes; `kart_replay` passes.
- ps3-emulator: `kart_rivals_frames`, `kart_frames` and `kart_packs_frames` pass.

## Checks for the owner
RPCS3 with the keyboard is enough for 1 to 4. The coordinator makes the package.
1. In the driver select, up and down change the rivals' level. The line can be read.
2. Before any practice: one race on easy. Write down your place and time. Then one race on each level. Which one gives you a close race?
   Write down your time and place each time. Do rivals pass you, and do you pass them? Do they look like drivers, or like a queue?
3. Stand still on the grid, then drive the wrong way. Do rivals get round you?
4. The results: 4 places, names and times. START after your own finish goes to the select. The frame time in the race and on the results,
   next to the old 23 to 25 ms.
5. With a second controller: connect it during the countdown. It takes over a rival's kart and gets its own view.
6. Real PS3 (HEN), when there is one: one race with 1 view. Does it hold the speed of the old game?

## Risks
- **Fun.** The human times are models. If the owner's times differ, the level table changes, and with it the hashes, but not the other
  criteria.
- **Hard** still queues for 6 % of the time, because all three rivals drive near the limit. The owner's check 2 decides if it matters.
- **Time limits.** The emulator lane allows 60 s a test. The draft's `kart_rivals_frames` ran only with 150 s, on an overloaded Mac, at 24
  ticks a frame.
- **Small screens** (m4). At 720x480, 3 and 4 views are too narrow for the results and the select. The docs say that they need 720p.
- With 3 players the single rival is the fast, middle or slow one of its level by chance.
