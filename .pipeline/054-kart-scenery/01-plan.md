---
status: approved
ticket: 054
base_sha: e4fade616a8e3433091341f7683f6ef197075e87
lanes: host, ps3-emulator
round: 1
---
# 054: Things beside the road in the kart racer

## Goal
Both tracks get objects beside the road, boards before sharp bends, and a skyline with landmarks that tell a player where they are heading. They are only seen: the race does not change. One ticket is enough.

## Non-goals
- Solid objects. Any change to `game/kart`, the rivals, the replay or a race hash.
- Fog, a sky picture, clouds, shadows, smooth edges, moving objects, objects from packs, glTF files.
- A third track.

## Evidence
Measured on 2026-12-25 with a prototype on a copy, unless it says "estimated". Pictures come from a software renderer that uses the real `scene.c`, race, camera, views and kart meshes. Players are the models of 047, not people.

**Where karts come.** Farthest from the centre line in 40 races of 4 karts for each model (the road ends at 6): rivals 6.1, expert, good, casual and beginner 5.5 to 7.4, on both tracks. Only the two models with slips go
further, up to 27: 13 to 35 % of their time is off the road. So near objects start 9.5 units from the centre line, and a kart still reaches one now and then.

**What is hidden.** Whole races on normal, a frame every 20 to 40 ticks, the picture with objects compared with the picture without:

| | Own road, next 90 units (3 s) | Own kart | Other karts |
|---|---|---|---|
| Casual, 1, 2, 3 and 4 views, both tracks | 0 pixels | 0 | 0 to 0.005 % |
| Many slips, 1 view, without the rule below for near objects | 0.03 to 0.06 % | 0.5 to 1.0 % | |
| Many slips, 1 and 4 views, with the rule below | 0.01 to 0.06 % | 0 | 0.01 to 0.15 % |

- **Driving into an object.** Karts pass through. Without a rule the camera then sits inside a tree, which filled 75 % of the picture in the worst frame looked at. With the rule the same frame has 5 %.
- Road far away, across the infield, may be behind a tree: 7 to 26 % of the road pixels beyond 90 units.
- A landmark is in view on 87 to 89 % of the lap for a quadrant (geometry), and in 90 to 100 % of the frames.

**Cost.**

| | Today | With objects |
|---|---|---|
| Triangles a view, HAYFIELD and COPPER QUARRY | 4,384 and 4,620 | 6,824 and 7,052 |
| Vertices for 4 views | about 55,000 | about 85,000 |
| Draw calls a view | 10 | 11, one or two more beside an object |
| Pixels written, 1 view, in screens | 1.23 to 1.33 | 1.39 to 1.49 |
| RSX memory | | 512 KiB for both tracks, plus two textures of 64 bytes |
| PowerPC instructions a view | | at most 11,000 for the rule, about 1,500 for the draw (estimated from the library's code) |
| Once at the start | | about 45 million a track (estimated from one counted call of 410,000 and about 110 calls) |

Four views at 60 frames a second are under 0.1 % of the main processor, and the RSX's extra work is well under 1 ms (both estimated: headless RPCS3 draws nothing, and no PS3 was timed). So nothing is left out
in 3 and 4 views.

**Distance.** The farthest object pixel was 396 units away, the far plane is at 500. With the drawing order of the objects turned round, 2 to 4 pixels of 921,600 change a frame, at most 13. So depth needs nothing: no fog, no second
pass, no other planes. The skyline hides the edge of the ground.

**In the real program.** With the prototype built in, `kart_frames` (4 views) and `kart_rivals_frames` (1, 2 and 3 views, both tracks) ran to their end in RPCS3. Their output differs from the committed one only
in the prototype's two new lines, so every race and sound hash is the same. The number of objects and the hash of their places are the same as on the Mac. The runs had a limit of 200 s on a busy machine, so
their time says nothing. The review ran `kart_frames` alone: 40 s with the prototype, 40 to 46 s without. It also built the normal program and ran `kart_packs_frames`.

## Design
- **New `apps/kart/source/props.c` and `props.h`,** plain C as `scene.c`, so that the host tests them. Objects are made in code from boxes, cones and a few triangles. A file format or the asset tools would add more than they save.
- **One vertex buffer a track, one draw call a view.** The vertices are the packs' 32 bytes, drawn with the karts' `kartlit` programs. The colour is a texel of a 16x1 palette, one a track. No new shader. Normals are tilted
  upwards (0.6, boards and lamps 6), or faces turned from the light are nearly black.
- **Order:** flat layers, objects, karts, all but the layers with the depth test. In the one draw the near objects come first, then the landmarks, then the skyline, so that the RSX skips what is behind. The ground writes no depth, so whatever is below it would show through: every object stands at y 0 and nothing goes below.

| | HAYFIELD | COPPER QUARRY |
|---|---|---|
| Near | 25 trees, 12 hay bales, 5 fences | 27 rocks, 9 ore heaps, 20 lamps |
| Boards | 18 | 13 |
| Landmarks: east, south, west, north on the map | barn with silo, windmill, water tower, hot-air balloon | crane, winding tower, chimney, rock arch |
| Skyline | hills | quarry steps |
| Vertices (room for 8,192) | 7,320 | 7,296 |

- **Placed by rules, not by hand,** from the lap distance and a fixed mix of numbers, so they follow the road when a track changes, and a third track gets its own. Integers only (1/16 unit), so that every machine places
  the same. A place is tried every 6.5 units, on both sides in turn. It is left empty when:
  - any part of the road is too near: 9.5 units plus the object's radius from the centre line;
  - it would stand before the next 90 units of road, seen from 7 units behind a kart at the left edge, the middle or the right edge, 3 units up;
  - another object is there.
- **Lamps** hold their light towards the road (review, m1). The **backs of the boards** are light grey: their normals are tilted as those of the front.
- **Limits:** vertices, objects and the length of the lap (1,024 units). `props_build` returns -1 when one is passed (review, m3).
- **Boards:** where 30 units of road turn by more than 55 degrees, up to three boards on the outer side, 12 units from the centre line, with two arrows that point the way. The same rules apply. A bend the other way gets its
  own, also straight after.
- **Landmarks** stand 24 units outside the world rectangle and the **skyline** from 32 to 68 units, where no kart or camera comes.
- **The rule for near objects:** in each view, an object that touches the strip from the camera to its kart, 1.1 units to either side, is not drawn. The other views still show it. One test function, `props_in_the_way`. Take
  the sine and cosine once a view.
- **The fences stay,** though they are 11 % of HAYFIELD's triangles.
- **Taken in from the backlog ("From 017"):** `engine/ps3/extra/audio.c` starts its error line with `input:` in every program. It becomes `audio: error <call> <code>`, which names no program, as `ticker.c` does. This also
  changes the package of Input and Sound. Ticket 055 leaves this line alone.

## Acceptance criteria (testable)
The host test reads the triangles that were built, not the rule that placed them.
- [ ] Both tracks fit. A buffer one vertex smaller, a list one object shorter and a lap over 1,024 units are refused, and nothing is written past an end.
- [ ] Every near object stands on the ground, inside its own circle and height, and every vertex is at least 9.4 units from the centre line of every part of the road.
- [ ] No triangle of a near object crosses a line from a camera (every 3 units of the lap; left, middle, right; 3 up, 7 behind) to the road up to 90 units ahead (left, middle, right).
- [ ] No two near objects' circles overlap. The light of every lamp is at least 1 unit nearer to the centre line than its pole.
- [ ] Every place where 30 units of road turn by 60 degrees or more has a board that points the right way, inside a quadrant's view from somewhere 10 to 40 units before the bend's first corner.
- [ ] Landmarks and skyline stay more than 8 units outside the world rectangle, and under 500 from any place a camera can reach. A landmark is in a quadrant's view on at least 85 % of the lap (its middle; what stands before it is not asked. HAYFIELD has 86.6 %).
- [ ] `props_in_the_way` is true for an object at the kart, at the camera and between them, false behind the camera and before the kart, and false for every object from every place on the road.
- [ ] The yellow of the boards differs from sky, ground, asphalt and kerbs by the distance that `kart_scene_test` asks for, and from the arrows. Normals have length 1.
- [ ] The number of objects and a hash of their places are the same on the host and in RPCS3 (a new line for each track, with `KART_REPLAY` and without `KART_RIVALS_TEST`, so that `kart_rivals_frames` stays).
- [ ] `game/kart`, `tests/kart` and every older expected output are unchanged, except `kart_frames.expected`, which gets that line for each track. So the replay's race and sound hashes stay.
- [ ] No program prints `input: error audio` any more; `input_frames` prints its committed output.
- [ ] The normal builds of Kart Racer and of Input and Sound compile without warnings.

## Files in scope
- `apps/kart/source/props.h`, `props.c` - new
- `apps/kart/source/main.c` - buffers and palettes at the start, one draw a view, the replay build's line
- `tests/host/kart_props_test.c` and `.expected` - new; the output is the two lines with number and hash
- `tests/ps3-emulator/kart_frames.expected` - the same two lines
- `engine/ps3/extra/audio.c`, `audio.h` (comment) - the error line
- `docs/kart.md` (the objects, a third track, tests, checklist, the audio line), `docs/input.md` (the audio line, twice)
- `.pipeline/054-kart-scenery/checks.sh`

`apps/kart/Makefile` takes every file of `source/`, so it does not change.

## Steps
1. `audio.c`, its comment and the docs.
2. `props.c`: shapes, skyline, landmarks, then the rules. `kart_props_test` beside it.
3. `main.c`, then the line in the replay build and `kart_frames`.
4. Plant the faults, one at a time, and write in the report which check caught each.
5. Render both tracks in 1, 2 and 4 views again from the final code, outside the repo, for the report. Then `docs/kart.md`.

The prototype is a starting point while it exists: `/private/tmp/claude-501/ps3-054/props.c` (the objects), `ptest.c` (the test), `faults.py` and `lib.h` (the renderer). It is dense; write it again in the repo's style. Its test for two objects in one place still uses floats; make it integers.

**Faults to plant.** Tried on the prototype and caught, each by the check it is meant for:
- hay bales on the road; no sight rule, for objects and for boards; sight of 28 units; the height ignored;
- a rock sunk in the ground; a bale that floats;
- a board that points the wrong way, two ways (the board's side, the arrow); boards on the inner side; a bend without a board;
- a landmark that a kart can reach; a skyline beyond the far plane; one landmark only;
- nothing left out near the camera; too much left out; only what is behind the kart left out; a full buffer that is not reported.

Not caught alone: no distance rule, since the sight rule already refuses everything on the road of these two tracks. With both rules off the test fails.
New: lamps that light the sand; two objects in one place; boards in the asphalt's colour; an object too many and a lap too long that are not reported; another number for one place (the hash), an older expected output, and in `main.c` the objects of the other track. No lane sees that last one, nor a missing `props_in_the_way` in the draw: `checks.sh` looks for both calls.

## Edge cases
- The kart at the edge of the world: the camera is up to 7 units outside, the nearest landmark part more than 8, the skyline 32.
- Karts that touch or slide through an object: nothing happens, in the race or in the sound.
- Two players near one object: each view decides for itself.
- More runs than one: an object left out splits the draw call. The first and the last object, and two neighbours, must work.
- A track change in the select: both buffers are built at the start, as the tracks are.
- A third track with more objects or a longer lap than there is room for: `props_build` says so, and the host test fails.
- Not enough RSX memory: the program says so and stops, as for the track's buffer.
- Floats only for shapes and drawing, never to choose a place. Vertices and palette are in the machine's own order, as in `scene.c`.

## Lanes and checks
- host: `bash tools/host-lane.sh`, 0 failed, including `kart_props_test`
- ps3-emulator: `PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh` (as `tools/checks.sh`) for `kart_frames`, `kart_packs_frames`, `kart_rivals_frames` and `input_frames`, 0 failed. No new emulator test.
- No `big-endian` lane: no test or source that it builds changes, and `kart_frames` compares the places on the PS3's own processor.
- `checks.sh`: `CHANGED_EXPECTED` has `kart_frames.expected`, `PACKAGES` builds `kart:HBKR00017:Kart Racer` and `input:HBKR00013:Input and Sound`. It also compares `game/kart`, `tests/kart` and the older expected outputs with the
  base, the two lines between host and emulator, and runs `kart_props_test` with UBSan.

## Checks for the owner
RPCS3 with the keyboard is enough for 1 to 5. No lane sees the picture.
1. One race on each track: do the places look like a farm and a quarry, and is anything ugly or in the way?
2. The boards: are they seen in time, and are three in a row too many?
3. The distance: do the landmarks help to know where you are? Do thin things (fences, lamps, the crane, the thin lines on the quarry's wall) shimmer much?
4. Drive off the road into a tree, a rock and a board: they vanish for your own view when they come between camera and kart. Is that fine, or does it look like a fault?
5. The frame time on both tracks next to 01.04, and the text at the top left over trees, hills, the balloon and the lamps' lights.
6. Two to four players on one television, and a real PS3 (HEN), when they are possible.

Decision for the owner: none. Objects, colours and landmarks are easy to change after the first look.
