---
verdict: APPROVE
round: 1
---
# Code review

I found no way for a player to meet a broken race or select because there are two tracks. 0 blockers, 0 majors, 2 minors, 4 nits. "Natively" is ARM64 code on the Mac, on copies.
Nobody has seen the new pictures on a screen: headless RPCS3 draws nothing, and neither did I see them.

## Lanes run again
In the lanes container with 3 processors. Only the kart racer's tests.
- host: `bash tools/host-lane.sh tests/host/kart_*.c tests/host/kart_default_pack` - 13 passed, 0 failed. The longest test runs 0.6 s (`kart_cuts_test`), so the 10 s are far away.
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/kart_*.c` - 4 passed, 0 failed
- ps3-emulator: `kart_rivals_frames`, `kart_frames` and `kart_packs_frames`, one at a time - each passed. These ran with `PS3_TIMEOUT=300`, as `tools/checks.sh` does, since a build ran beside them.
  `kart_rivals_frames` also passed alone with the lane's own limit of 60 s.
- normal build: `make pkg` in a temporary folder - built, no warnings
- `ticket_before` of the ticket's `checks.sh` - no failure, with its UBSan builds

## Plan conformance
- Acceptance criteria met / missed: all met. The picture's criteria hold for what `kart_scene_test` checks; see minor 1.
- Out-of-scope changes: none. Nothing in the diff is unneeded.
- Owner's checks: open. They do not block.

## The track's number, followed by hand
- **Select.** `track` is written only in `select_step` and in the rivals' test. A pad that joins starts not ready and changes nothing unless its own Triangle is pressed. A dropped pad has no presses. Triangle is read before Cross
  and Circle of the same frame, so the state from before the frame counts.
- **Race.** `start_race` gives the same `tracks[track]` to `race_init` and `bots_init`. The sky, the buffer, the ranges and the colours all use `track`. During a race and its results it cannot change.
- **After a race.** START opens the select, which keeps `track`. `race.track` still names the old track then, but nothing reads the race until `start_race` replaces it.
- **HUD and results** use nothing of the track. The replay stays on HAYFIELD, and so does the packs test, whose build never writes `track`. Race 4 of the rivals' test sets it before both `bots_init` calls.
- **Simulated pads,** with the select's own code from `main.c`, under the address and undefined behaviour sanitizers: 20,000 selects, pads that come and go, 483,593 presses that count, 17,696 races. The track was always the one of my own
  model of the rule.

## The track's final shape
My own script and programs, not the ticket's.

| | HAYFIELD | COPPER QUARRY |
|---|---|---|
| Lap, closest parts, largest corner, tightest radius | 626.8, 21.5, 57.9 degrees, 22.7 | 739.8, 17.5, 61.0 degrees, 19.3 |
| Shortest inside edge of the asphalt | 16.4 | 10.7 |
| Spots on the asphalt (every half unit) where the tracker, from the right segment or a neighbour, finds another place than the whole track gives | 0 of 30,164 | 0 of 35,718 |
| Largest jump along the lap for a step of half a unit, inside a corner | 6.7 | 7.5 |

- **Rivals:** 1,350 races a track, all levels, 1 to 3 players who stand still, reverse, wander or drive as the casual model. Every rival finished, none needed more than 1.2 s for 10 units, and no place was ever wrong.
- **Cuts:** the ticket's test passes. It does not try cuts over the finish line. I did, about 4,500 on COPPER QUARRY and 3,400 on HAYFIELD: none is faster than the road.
- **Tables:** `tests/kart/levels.c` prints the numbers of `docs/kart.md` for both tracks.

## The drawing (read and calculated)
- **Buffers:** each has 8,192 vertices of 24 bytes, 192 KiB, aligned to 128. Both are written before the first frame and never again or freed. So the RSX never reads a buffer that is being written.
- **HAYFIELD:** the track's data, all 4,026 vertices, the ranges, the colours and the sky are the base's, byte for byte. In the select its texts are the same but for the track's line and the level, which is 24 pixels lower.
- **Select's text:** at 1280x720, 1920x1080, 960x1080, 1440x1080 and 1600x1080 nothing leaves its view or lies on another text, with 1 to 4 players, the frame counter included. At 720x480 with one player the same.
  With 2 to 4 views there the name fits its view, and the lines below it leave theirs, as the plan says.
- **Text buffer:** at most 579 characters of 1,200 with the default pack. With the longest names a pack may have it is about 700 (estimated).

## Old tests
They still test all they did. `kart_laps_test` and `kart_track_test` run every old check on each track (47 to 94, and 19 to 38 with the new ones). `kart_bot_test` and `kart_levels_test` give their old output with the default macros.
One start point in `kart_track_test` moved from z -60 to the middle of the track, still in the infield.

## Planted faults
Mine, one at a time on copies. The host's kart tests of the race, select and picture ran natively for each; "RPCS3" is `kart_rivals_frames`.

| Fault | Caught by |
|---|---|
| The rivals get HAYFIELD's line (`main.c`) | RPCS3: other times and hash in race 4 |
| A resync marks the checkpoint | laps, cuts |
| Only the first press in a frame counts | lineup |
| One point of COPPER QUARRY moved by 1 unit | bot and levels on that track |
| One point of HAYFIELD moved by 1 unit | replay, bot, levels |
| A corner of the second tight part moved | track, bot and levels on that track |
| Both tracks with the same ground | scene |
| The map mirrored left to right | scene |
| The two names swapped | not on the host. RPCS3 would, since it prints the name (reasoned, not run) |
| **The map upside down** | nothing |
| **The finish line drawn at point 1** | nothing |
| **The kerbs outside the asphalt** | nothing |
| **The ground smaller than the track's world** | nothing |
| **The two skies swapped; HAYFIELD's red kerb orange** | nothing |
| **`main.c` draws HAYFIELD's buffer, colours and sky for both tracks** | nothing. RPCS3 passed with it |

## Findings
### [minor] The picture's test does not see a map upside down or layers in the wrong place
- Where: `tests/host/kart_scene_test.c:123` checks only x of dot 0. `vertices` (line 42) checks the place of no layer.
- Failing scenario: `scene_map_dot` returns y the other way up. The map then shows COPPER QUARRY turning left, while the race turns right. All host tests pass. The same holds for a finish line at point 1. The code is right today.
- Suggested fix: check y of dot 0 as well. I tried it: it passes now and fails with the map upside down. Also check that the finish line's vertices lie within 7 units of point 0.

### [minor] No check sees `main.c` draw the wrong track
- Where: `apps/kart/source/main.c:565`, `:578` and the loop after it
- Failing scenario: one of these uses track 0. The players drive COPPER QUARRY and see HAYFIELD. `kart_rivals_frames` passes, since the race is right and headless RPCS3 draws nothing. The report names the select as untested, not this.
- Suggested fix: a line for the backlog's entry "From 047" is enough. Owner check 2 shows it at once.

### [nit] The cuts test does not say that it leaves out cuts over the finish line
- `tests/host/kart_cuts_test.c:108`: `to` ends with the lap. None helps today (above). One sentence in the head comment would do.

### [nit] The name's line is not "the last one that fits" in every low view
- `apps/kart/source/main.c:610`: at 720x576 with 2 to 4 views the driver's number fits too. The picture is right.

### [nit] `docs/kart.md` names only 720x480 for a select without a map
- 720x576 with 2 to 4 views has none either, and there only the lines from Cross on do not fit.

### [nit] A comment line of 201 characters
- `tests/ps3-emulator/kart_rivals_frames/Makefile:3`

## With 048 merged
049 fits. The two change no file in common apart from what the coordinator edits at close (`docs/plan.md`, the backlog, `apps/versions.txt`). 048 touches neither the kart racer nor what it uses of the engine.
The private words are in no changed or new file.

## Still open
- The one complete run of `tools/checks.sh`, with `main` merged in, and with it `ticket_after`.
- The owner's checks: the pictures, the map, the colours, the feel of the track, the frame time, a real PS3.
