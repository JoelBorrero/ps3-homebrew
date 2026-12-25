---
status: awaiting-owner
round: 1
---
# Implementation report

The complete run passed after the code review and its fixes: see "Lanes run".

## Done (map to acceptance criteria)
- [x] **Limits.** Both tracks fit: 65 objects and 7,320 vertices, 74 and 7,296, of 160 and 8,192. A buffer one vertex smaller, a list one object shorter and a longer lap are refused, and nothing is written past an end.
- [x] **On the ground, in their circles, off the road.** Every vertex of a near object is 9.4 units or more from the centre line.
- [x] **Nothing hides the next 90 units of road,** from the left, the middle and the right, every 3 units of the lap.
- [x] **Apart; lamps.** No two circles overlap. Every lamp has its light at least 1 unit nearer to the road than its pole.
- [x] **Boards.** One is in view before every sharp bend, and points the right way.
- [x] **Landmarks and skyline.** Out of reach, inside the far plane, a landmark in view on 85 % of the lap or more.
- [x] **`props_in_the_way`.** True from the camera to the kart, false elsewhere, never true from the road.
- [x] **Colours and normals.** The yellow keeps its distance from sky, ground, asphalt, kerbs and arrows.
- [x] **The same places on both machines.** `1559e686` and `23000f6a` in the host test and in RPCS3.
- [x] **The race did not change.** `game/kart`, `tests/kart` and the older outputs are the base's. `kart_frames.expected` has the two new lines and nothing else new.
- [x] **The audio line.** It is `audio: error <call> <code>` in the code and in both docs. `input_frames` prints its committed output.
- [x] **Builds.** Kart Racer and Input and Sound build without warnings.

### Pictures from the final code
In `/private/tmp/claude-501/ps3-054/final/pics/`, from a software renderer that uses the real `props.c`, `scene.c`, race, camera, views and kart meshes. It is not the RSX.
- `v_<hayfield|quarry>_<1|2|4>v_<before|after>_t<0500|0900|1500>.png`: both tracks with 1, 2 and 4 views, at three moments of a race, without and with the objects.
- `offroad_<hayfield|quarry>_<norule|rule>.png`: a kart that drives into an object, without and with the rule for near objects.

I looked at ten of the 18 "after" pictures, both tracks with 1, 2 and 4 views among them. Arrows point the right way, backs are grey, lamps hang towards the road, and the road ahead is free. The HUD's text lies over a tree in some of them, and stays readable.

### Measured again on the final code
Whole races of four "casual" models, seed 1, a frame every 40 to 80 ticks at 640x360, with objects compared with without:

| | 1 view | 2 | 3 | 4 |
|---|---|---|---|---|
| Pixels of the own road's next 90 units that are hidden, both tracks | 0 | 0 | 0 | 0 |
| Pixels of karts that are hidden | 0 | 0 | 0 | 0 |
| Views without a landmark, HAYFIELD and COPPER QUARRY | 8.4 and 7.0 % | 0 and 0 % | 8.5 and 7.8 % | 9.2 and 8.2 % |

- The farthest pixel on COPPER QUARRY was 347 units away; the far plane is at 500.
- In the worst frame found of a kart that drives into something, objects cover 75 % of the picture without the rule and 5 % with it.
- The draw: the real `draw_props`, with a stub in place of the RSX's draw call, for 10,320 karts beside or inside objects. Every vertex is drawn once, except those left out. At most 3 calls and 3 objects left out,
  with the first object, the last near one and neighbours among them.

### Planted faults
One at a time, on copies.

| Fault | Caught by |
|---|---|
| bales on the road, road and sight rules off | `kart_props_test`: 9.4 units; road hidden; left out from the road (see the note) |
| no sight rule for objects; sight of 28 units; height ignored | `kart_props_test`: road hidden (see the note) |
| no sight rule for boards | `kart_props_test`: road hidden |
| a rock sunk into the ground; a bale that floats | `kart_props_test`: on the ground |
| arrows the wrong way; boards on the inner side; boards turned round; boards for right bends only, for left bends only | `kart_props_test`: boards |
| lamps that light the sand; a lamp's arm along the road | `kart_props_test`: lamps |
| a landmark within reach; one landmark only | `kart_props_test`: out of reach; in view |
| a skyline beyond the far plane | `kart_props_test`: far plane |
| nothing left out near the camera; too much; not up to the camera | `kart_props_test`: left out |
| a full buffer or list not reported; one vertex, one object written past the end; a longer lap accepted | `kart_props_test`: limits |
| objects in one place | `kart_props_test`: apart |
| landmarks and skyline first | `kart_props_test`: near ones first |
| boards in the asphalt's colour; normals of another length | `kart_props_test`: colours; normals |
| no distance rule alone; another number in the choice of places | only the expected output (the hash) |
| `main.c`: the other track's list or vertices; nothing left out; every view leaves out for player 1; objects after the karts | `checks.sh`, `ticket_before` |
| one place or the race hash in `kart_frames.expected`; an older expected output; `race.c` changed; the old audio line | `checks.sh`, `ticket_before` |
| a read past a table in `props.c` | `checks.sh`: UBSan and ASan |

Note: these four put so many objects down that the buffer of 8,192 is full, and the test stops there. With room for 20,000 the checks named above catch them.

## Deviations from plan (and why)
1. **The test for a longer lap is stricter.** The first version passed without the limit: a longer lap also fills the buffer, which is another -1. Now the test asks that nothing was built.
2. **`checks.sh` also runs `kart_props_test` with ASan,** not only UBSan. The limits are about writing past an end.
3. **`main.c` has a small new function, `bind_mesh`,** taken out of `draw_kart`, since objects and karts have the same vertices.

## Lanes run
One test or build at a time in the lanes container, with other work on the machine, so the times are long. They include each test's build.
- host: `bash tools/host-lane.sh tests/host/kart_props_test.c tests/host/kart_scene_test.c tests/host/kart_replay_test.c` - 3 passed, 0 failed, 13 s. `kart_props_test` alone takes 0.24 s of processor time on the Mac. The other
  host tests were not run: they build nothing that changed.
- ps3-emulator: `PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh tests/ps3-emulator/<test>`:

| Test | Result | Time |
|---|---|---|
| `kart_frames` | 1 passed, 0 failed | 221 s, about 170 of them its build; 157 s on the final code |
| `kart_rivals_frames` | 1 passed, 0 failed | 147 s |
| `kart_packs_frames` | 1 passed, 0 failed | 65 s |
| `input_frames` | 1 passed, 0 failed | 75 s |

- After the first `kart_frames` only comments of `main.c` changed. It ran again at the end, on the final code.
- Normal builds of `apps/kart` and `apps/input`, on the final code: both end with 0, no line with "warning" or "error".
- `checks.sh`: `ticket_before` in the container on the final code reports nothing, UBSan and ASan included. `ticket_after` was tried with made-up logs only: silent with nine PASS lines, and it reports a missing one.

### Complete run
`PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 054-kart-scenery'` on `fd69d02`, after the round 1 fixes: passed at the first try, exit 0 after 852 s. No other container was running when it started.
Slowest jobs: `tests-tools` 829 s, `kart_frames` 229 s, `kart_rivals_frames` 226 s, `kart_packs_frames` 217 s, `package/kart` 193 s. `kart_props_test` took 8 s with its build. The last lines, without the names of the tests that were left out:

```
slowest: tests-tools 829 s, ps3-emulator/kart_frames 229 s, ps3-emulator/kart_rivals_frames 226 s
host: 68 passed (67 + 1), 18 by exit code only
ps3-emulator: 4 passed (15 + 0); left out by PS3_TESTS: 11 tests
switch-ps3-emulator: NOT RUN, the plan's lanes: line does not name it (13 tests)
switch-host: NOT RUN, the plan's lanes: line does not name it (15 tests)
big-endian: NOT RUN, the plan's lanes: line does not name it (46 tests)
ALL CHECKS PASSED
```

## Known gaps / doubts
- No lane sees the picture. The renderer is mine, not the RSX: thin things may shimmer in another way on a real screen.
- The frame time was not measured: headless RPCS3 draws nothing. The plan's estimate is that it does not matter.
- `checks.sh` looks for exact lines of `main.c`. A new form of those lines needs new patterns.
- Some pictures show one or two boards from behind or from the side, for a bend the kart has passed or will reach later. Their backs are plain grey.
- Road beyond the next 90 units may be hidden: 21 to 29 % of its pixels on HAYFIELD and 7 to 10 % on COPPER QUARRY (the plan: 7 to 26 %).

## Owner's checklist and results
RPCS3 with the keyboard is enough for 1 to 5. No lane sees the picture.
1. One race on each track: do the places look like a farm and a quarry, and is anything ugly or in the way?
   Result:
   Log or screenshot:
2. The boards: are they seen in time, and are three in a row too many?
   Result:
   Log or screenshot:
3. The distance: do the landmarks help to know where you are? Do thin things (fences, lamps, the crane, the thin lines on the quarry's wall) shimmer much?
   Result:
   Log or screenshot:
4. Drive off the road into a tree, a rock and a board: they vanish for your own view when they come between camera and kart. Is that fine, or does it look like a fault?
   Result:
   Log or screenshot:
5. The frame time on both tracks next to 01.04, and the text at the top left over trees, hills, the balloon and the lamps' lights.
   Result:
   Log or screenshot:
6. Two to four players on one television, and a real PS3 (HEN), when they are possible.
   Result:
   Log or screenshot:

## Round 1 fixes
The three points of the fix plan in `04-triage.md`, and nothing else. No place, hash or expected output changed.
1. **The draw and the strip have a lasting check.** `props_runs` in `props.c` finds the runs of vertices, and `main.c` only draws them. `kart_props_test` now checks:
   - every vertex is in exactly one run, unless its object is left out, for 40 karts at or near each near object. The first object, the last near one and two neighbours are among those left out;
   - an object whose edge is 0.05 units inside the strip's sides or ends is left out, and one 0.05 outside is not.

   `checks.sh` follows the moved lines.
2. **`docs/kart.md`, "A third track",** names both limits: the vertices are about 90 % used, and the far plane limits the size of the world.
3. **Checks 3 and 5 for the owner** name the thin lines on the quarry's wall, the balloon and the lamps' lights: in this report, the plan and `docs/kart.md`.

Faults planted again, one at a time, on copies:

| Fault | Caught by |
|---|---|
| an object left out is drawn after all; nothing drawn after a gap; a run that starts at the object left out, or goes on over a gap; a run twice; the last object forgotten | `kart_props_test`: every vertex in one run |
| strip without its 1.1 units; 1.0 or 1.2 instead of 1.1; 5 or 8 units long instead of 7 | `kart_props_test`: just inside, just outside |
| `main.c`: the first track's list or vertices for both; only the first run drawn; everything drawn; the heading turned round | `checks.sh`, `ticket_before` |

Results, in the lanes container:
- `kart_props_test`: 1 passed, 0 failed. It takes 0.26 s of processor time on the Mac.
- `kart_frames`: 1 passed, 0 failed, 167 s with its build, on a busy machine.
- Normal build of Kart Racer: ends with 0, no line with "warning" or "error".
- `ticket_before`: nothing reported, UBSan and ASan included.
- The other tests and the build of Input and Sound ran again in the complete run ("Lanes run").
