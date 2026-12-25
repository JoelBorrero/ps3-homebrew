---
status: approved
ticket: 049
base_sha: 042612db8244500f66494c63d2af019ba15371f7
lanes: host, big-endian, ps3-emulator
round: 1
---
# 049: A second track, and a choice of track

## Goal
The kart racer gets a second original track, with its own shape and colours. The players choose the track in the driver select. One ticket is enough.

## Non-goals
- Things beside the road (trees, signs, a skyline): the ticket after this one. The picture is flat layers without depth. Objects need meshes, depth and up to four
  times the drawing, and headless RPCS3 shows none of it.
- Tracks in packs, tracks of another width, a random track, a cup of several races.
- Any change to the physics, `race.c`, `bot.c`, the level table or the replay.

## Evidence
Measured on 2026-12-24 and 25 with a prototype on a copy, unless it says "estimated". Players are the models of 047, not people.

**The track.** COPPER QUARRY: an old quarry at dusk. Sand, dark asphalt, teal and cream kerbs, a violet sky. The first track gets the name HAYFIELD. It turns left; the new one turns
right: a straight, one long fast bend, a tight right-left, a fast sweep, a tight right-left-right, a fast way home.

| | HAYFIELD | COPPER QUARRY |
|---|---|---|
| Lap, units | 626.8 | 739.8 |
| Smallest distance between parts (must be over 16) | 21.5 | 17.5 |
| Tightest radius (circle through 3 neighbouring points) | 22.7 | 19.3 |
| Radius of the first big bend | 42 to 44 | 66 to 89 |
| Share of the lap with a radius under 32 | 26 % | 22 %, in two places |
| Largest corner | 58 degrees | 61 degrees |
| Lap of a scripted driver without mistakes | 18.7 s | 22.6 s |
| Vertices (room for 8,192) | 4,026 | 4,734 |

- **"Tight" has a limit.** A kart at top speed turns with a radius of 14.3, so no bend here forces a player to brake. That is also true of HAYFIELD. The 16-unit rule and the drawing (at a
  sharp corner the asphalt is drawn up to 1 unit past where the grass starts) allow little more.
- **Shortcuts.** A scripted driver tried straight cuts of 20 to 260 units in steps of 5, and of any length in steps of 10. None is more than 0.02 s a lap faster than the road.
  Some cuts count as driven: from point 9 to 14, over the first tight part, the tracker finds each next segment in its window, so the checkpoint is marked. That cut costs time.
- **Rivals.** The same level table works, so it needs no numbers per track:

| Rivals, 60 races a level | HAYFIELD 1st, 2nd, 3rd | COPPER QUARRY 1st, 2nd, 3rd | Casual model, places 1 to 4, HAYFIELD | COPPER QUARRY |
|---|---|---|---|---|
| Easy | 73.0, 79.5, 90.5 s | 86.9, 94.2, 107.2 s | 60, 0, 0, 0 | 60, 0, 0, 0 |
| Normal | 62.0, 65.1, 69.0 s | 74.3, 77.5, 81.9 s | 5, 37, 16, 2 | 6, 39, 14, 1 |
| Hard | 59.0, 60.0, 61.4 s | 71.0, 72.0, 73.4 s | 0, 0, 1, 59 | 0, 0, 3, 57 |

- **Slow players are cut off more often,** since the race is 18 % longer and the 60 s after the first finisher are fixed. The rule stays. Races of 60 that a beginner with slips of 0.75 s
  did not finish:

| | Easy | Normal | Hard |
|---|---|---|---|
| HAYFIELD | 1 | 6 | 12 |
| COPPER QUARRY | 1 | 20 | 29 |

- **They finish.** 5,600 rivals dropped anywhere, 2,800 pushed about, 630 races against players who do not race: none got stuck. 4 of the 5,600, all on easy, were cut off by the 60 s rule. With that
  rule off all four finish. On HAYFIELD it was 0 of 5,600.
- **Passes** among the rivals in 60 races: easy 89 (HAYFIELD 84), normal 107 (112), hard 184 (106).
- **What stays.** With the prototype, `kart_frames` and `kart_packs_frames` print their committed output in RPCS3, `kart_rivals_frames` prints its three old hashes, and the replay, `kart_bot_test`
  and `kart_levels_test` give their committed results on HAYFIELD.
- **The same everywhere.** With the draft's points, the race of step 5 had the same hash in RPCS3 and on the Mac, and ended inside the lane's 60 s.
- **Cost.** Both tracks have 24 points, so a tick costs the same (reasoned). The second vertex buffer takes 192 KiB of RSX memory. HAYFIELD draws what it draws today. COPPER QUARRY draws
  18 % more track vertices a view; the frame time should not change (estimated: headless RPCS3 draws nothing).

## Design
- **Data.** Every track has exactly 24 points, so no array and no loop changes. `track_points` becomes `[TRACKS][TRACK_POINTS][2]`, with `track_names[TRACKS]`, and `track_init(t, which)` returns -1
  for a number out of range. `scene.c` gets one row of colours and one sky per track. A third track is one row in each table. A track that needs more points can change that later.
- **Points of COPPER QUARRY:** {0,0}, {36,0}, {72,0}, {104,5}, {132,21}, {152,47}, {158,79}, {148,110}, {124,133}, {94,142}, {60,142}, {51,126}, {62,107}, {53,92}, {26,91}, {-4,95}, {-34,106},
  {-65,104}, {-94,90}, {-96,71}, {-112,63}, {-115,25}, {-92,8}, {-46,0}.
- **Colours** (red, green, blue): sand 0.66 0.40 0.24, asphalt 0.33 0.31 0.36 (dark tyres must stand out), kerbs 0.10 0.55 0.58 and 0.96 0.88 0.72, finish line as today, sky 0xff3f2c68 (the draft's 0xff4a3a6a is too close to the lighter asphalt).
- **Both tracks are built at the start,** each in its own vertex buffer. So nothing is written while the RSX reads it, and a race starts without a pause.
- **The choice: Triangle in the driver select** goes to the next track. It is one track for all players, as the rivals' level is, and it also works with 4 players, when there is no level. A player
  who has confirmed cannot change it. The rule is one function in `lineup.c`, so that the host tests it. Triangle is free today, and one key is enough on a keyboard.
- **The select shows** `TRIANGLE: COPPER QUARRY` (after confirming only the name) and a small map beside the portrait: 72 dots, the finish line in yellow. The name takes today's level line and
  the level moves 24 pixels down. The other way round, the name lies over the frame counter with 4 players.
  In a view under 340 pixels high (720x480 with 2 to 4 views) there is no map, and the name takes the pack's line.
- **After a race** the results stay as they are, and START goes back to the select with the same track chosen. The first select starts on HAYFIELD.
- **TTY:** `kart: track <name>` at each race start of the normal build. The test builds print it only for the new race, so the older expected outputs stay.

## Acceptance criteria (testable)
- [ ] `track_init` accepts both tracks and refuses -1 and `TRACKS`. No corner turns more than 62 degrees, which keeps the drawn asphalt within 1 unit of the real one.
- [ ] Triangle in the select goes to the next track, and from the last to the first. A player who has confirmed changes nothing, and can again after taking it back. Two in one frame move two steps.
  The same holds with 4 players.
- [ ] Laps, checkpoints, wrong way, reversing and cuts pass the same cases of `kart_laps_test` on both tracks.
- [ ] No cut across the grass or sand is more than 0.1 s a lap faster than the road, on either track.
- [ ] On the new track every rival finishes: against players who do not race, from the test's places, and pushed. Levels are in order, and rivals pass each other on each level.
- [ ] Both tracks fit their buffer, every layer has vertices and alpha 1. On each track the ground, asphalt, kerbs and sky differ clearly, the tracks' colours differ, and every dot of the map is inside its square.
- [ ] The new track's race hashes are the same on host, big-endian and in RPCS3.
- [ ] Unchanged: the replay and its hash, `race.c`, `kart.c`, `bot.c`, every older expected output except two. `kart_rivals_frames.expected` keeps all its lines but the last two (the
  counts at the end) and gets the new race. `kart_lineup_test.expected` is one line with the number of checks, which grows.
- [ ] The normal build compiles without warnings.

## Files in scope
- `game/kart/include/kart/track.h`, `game/kart/src/track.c` - the table, the names, `track_init(t, which)`
- `game/kart/include/kart/lineup.h`, `game/kart/src/lineup.c`, `tests/host/kart_lineup_test.c` and `.expected` - who may change the track
- `apps/kart/source/scene.h`, `scene.c` - colours and sky per track, `scene_map_dot`. `scene.h` includes `track.h` by its relative path, since the host lane has only `-I engine/include`
- `apps/kart/source/main.c` - two tracks and buffers, the choice, the name and the map, the fourth test race
- `tests/kart/autopilot.c`, `tests/host/kart_replay_test.c` - only the new argument, 0
- `tests/kart/levels.c` - prints both tracks
- `tests/host/kart_track_test.c`, `kart_laps_test.c` - loop over both tracks; cuts for the new one: points 1 to 15 and 5 to 15
- `tests/host/kart_bot_test.c`, `kart_levels_test.c` - take the track from a macro, 0 by default; their expected outputs stay
- new `tests/host/kart_bot_track2_test.c`, `kart_levels_track2_test.c`, `tests/big-endian/kart_bot_track2.c`, each a few lines that include the test above, with `.expected`
- new `tests/host/kart_cuts_test.c` and `kart_scene_test.c`, whose exit code alone decides
- `tests/ps3-emulator/kart_rivals_frames.expected` and the comment in its `Makefile`
- `apps/kart/Makefile` (comment), `docs/kart.md`, `.pipeline/049-second-track/checks.sh`

## Steps
1. `track.c` and `track.h`, then the callers with 0. All older tests must pass before the second row goes in.
2. The second row; the laps, track and cuts tests.
3. The rivals' tests on the new track. Use `KART_BOT_SHORT`, and 6 seeds for the races with a casual player (12 for the parked ones, which count the passes): the full ones need nearly all of the host lane's 10 s on a busy Mac.
   In `kart_levels_track2_test` scale the 57 s limit with the lap, and ask for at least one pass on each level in all races together, not one a race.
4. `scene.c`, its test, then `main.c`: buffers, the race, the select.
5. The fourth race in `kart_rivals_frames`: race 2 again (2 players, normal, seed 2, the players' seed 1002, one joins) on the new track. Its hash is the second one of `kart_bot_track2_test`.
   This saves a start of RPCS3 and also tests the change of track between two races. It adds about 110 frames to 304.
6. Plant the faults below, one at a time, and write in the report which test caught each. Then `docs/kart.md`.

**Faults to plant.** Those marked * were tried on the prototype and caught.
- The track's number is ignored in `track_init` *; point 13 moved to {53,94}, which breaks the 16-unit rule *; the dropped shape with stacked hairpins, for the cuts test *.
- `ready` is not asked when Triangle is pressed; the new number does not wrap.
- The rivals get their line from the other track *: only the hash shows it, since they still finish.
- `main.c` starts the race on the wrong track; a row of colours left empty; a map scaled by its width only, tested with a tall made-up track.

## Edge cases
- A pad that joins in the select or the countdown changes nothing about the track. Two players who press Triangle in the same frame move it two steps, as with the level.
- The track cannot change during a race: only the select writes it.
- If the owner's first races change the level table (047's open check), record the expected outputs of both tracks again. Nothing here depends on its numbers.
- At 720x480 with 2 to 4 views the select is already too tall: the lines for the driver's number, Cross and the level lie below the panel. This stays so.
- Integers only in `game/kart`; floats only in `scene.c`. No data crosses between byte orders.

## Lanes and checks
- host: `bash tools/host-lane.sh`, 0 failed, including the four new tests
- big-endian: `bash tools/big-endian-lane.sh`, 0 failed, including `kart_bot_track2`
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` for `kart_frames`, `kart_packs_frames` and `kart_rivals_frames`, 0 failed. No new test folder.
- `checks.sh`: `NO_EXPECTED` has the cuts and scene tests, `CHANGED_EXPECTED` has the two changed files, `PS3_TESTS` the three above, `PACKAGES` builds the normal program. It also checks that the
  files named "unchanged" are the base's, that the hashes agree between lanes, and builds `game/kart` without float registers and the new tests with UBSan, as 047 did.

## Checks for the owner
RPCS3 with the keyboard is enough for 1 to 4. Triangle is V in RPCS3's default keyboard setup (from memory, not checked).
1. In the select, Triangle changes the track, and the name and the map can be read (the map's dots are 2 pixels wide).
2. One race on COPPER QUARRY: does it feel different from the first track? Are the two tight parts fun, or too hard with a keyboard? Is the rest dull?
3. The colours: can the road, the kerbs, all four karts with their dark tyres, and the white and yellow text be seen well?
4. After the race START goes to the select with the same track. Change to HAYFIELD: it looks and drives as before. Write down the frame time on both tracks.
5. Real PS3 (HEN), when it is used next: one race on the new track.

Decision for the owner: none. The theme and the two names are easy to change if the owner wants others.
