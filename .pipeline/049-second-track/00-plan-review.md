---
verdict: PLAN_CHANGES
round: 1
---
# 049: plan review

The track is safe: I found no useful shortcut and could not stop a rival, and the hashes agree. Two things must change before the code: one test cannot be built as
planned, and the choice of track has no check. 0 blockers, 2 majors, 8 minors, 5 nits.

"Measured" is native ARM64 code on the Mac, on a copy of the planner's prototype, unless it says RPCS3. I made one RPCS3 run. The select with pads, the buffers and the
colours on a screen were read or calculated, not seen.

## Checked and found right
- **Shortcuts.** About 47,000 straight cuts with entry and exit at the middle or 5 units to either side, and 8,205 cuts through the infield of any length, straight or bent. The best gains
  0.03 s a lap on the new track (0.04 s on HAYFIELD). A search over the whole driving line, which could leave the road by up to 24 units, gained 0.06 s and 0.05 s.
- **Rivals finish.** 1,728 races on the new track with 1 to 3 players who build a wall at any control point, creep side by side, push one rival off all race long, or press random buttons. None failed.
  The longest time a rival needed for 10 units was 1.6 s, as on HAYFIELD.
- **Dropped anywhere.** Seeds 0 to 11, which the test may use, end at most 37.9 s after the first finisher. The limit is 60 s, so the test has a margin. In seeds 12 to 299 two rivals were cut off. A real race starts on the grid, so it cannot happen there.
- **The fourth race.** The plan's form of it (seed 2, players' seed 1002, one joins) differs from the prototype's (seed 4). I ran the plan's form in RPCS3: hash `75f8b112fc459a05`, the second one of
  `kart_bot_track2_test`, after 416 frames. The three old hashes stay. It ended inside the lane's own 60 s limit on a busy machine.
- **The tight part** (points 10 to 13). The inside edges are at least 10.7 units long, so asphalt and kerbs neither overlap nor leave gaps. The drawn corner is at most 0.96 units past the real edge. HAYFIELD has the same kind of corners.
- **Vertices:** 4,638 of 8,192. **Text:** 575 characters with 4 players, room for 1,200. The map is part of the same draw call.
- **Text at 1280x720.** With 4 players the name ends 5 pixels above the frame counter, with 2 and 3 players nothing meets. It also fits at 960x1080.
- **Buffers** (read). Both are written before the first frame and only read later, so a change of track between races is safe.
- **Time.** On the Mac the cuts test takes 0.9 s a track, the short rivals' test 0.1 s, the levels test with 6 seeds 0.2 s.

## Majors

### M1. `kart_scene_test.c` cannot be built by the host lane
"Files in scope" and step 4. `apps/kart/source/scene.h:10` includes `"kart/track.h"`. The host lane passes only `-I engine/include` (`tools/host-lane.sh`).
Failing scenario, measured with the lane's own flags: `scene.h:10:10: fatal error: 'kart/track.h' file not found`. The test holds criterion 5 and two of the planted faults, and the prototype never had it.
**Change:** let `scene.h` include `"../../../game/kart/include/kart/track.h"`, as `game/kart` does with its own headers. With that the test builds with the same flags. The test must also include `engine/src/mat4.c`.
Do not change the lane.

### M2. The choice of track has no criterion and no test
"The choice" in the design, and the acceptance criteria. Half of the goal is that players choose the track in the select. No criterion names it, and no lane compiles `select_step`: only the normal build has it
(the backlog says so since 047).
Failing scenario: the test for `ready` is left out or stands after the Cross line, or the new number is not wrapped at `TRACKS`. Then a player who has confirmed changes the race for all, or `tracks[2]` is read.
Every lane passes, and owner check 1 only asks whether Triangle changes the track.
**Change:** put the rule in one small function that the host can test, for example in `lineup.c` beside the other select rules: the track, who is ready, who pressed, giving the next track. Test it in `kart_lineup_test`: it wraps, a
confirmed player changes nothing, one who takes it back can again, two in one frame move two steps, also with 4 players. Add the criterion, the files to the scope and one planted fault (without `ready`).

## Minors
- **m1. The new track is calmer than the first one, not only longer.** This is a judgement, and the one I would take first. Only 12 % of the lap has a radius under 32, on HAYFIELD 26 %, and all of it is in one place.
  I drove it with a D-pad player who sees only where the kart is now. The reaction times are my guess:

  | Leaves the road, times a race | HAYFIELD | COPPER QUARRY | With a second tight part |
  |---|---|---|---|
  | 150 ms late | 1.4, at 3 points | 1.6, only at points 10 and 12 | 4.9 |
  | 200 ms late | 12.0, all round | 6.2, mostly at 10 to 12 | 9.9 |

  So the right-left is a real test, but the other 88 % asks little of a player who knows HAYFIELD. Change: a left-right in the wide bend home. These last points stay inside every limit of the plan (24 points,
  17.5 units apart, largest corner 61 degrees): from point 17 on {-65,104}, {-94,90}, {-96,71}, {-112,63}, {-115,25}, {-92,8}, {-46,0}. Lap 740 units. Measured: every rival finishes, passes on easy go from 1.0 to 1.5 a race,
  the casual model's places stay the same on easy and normal, and no cut gains more than 0.03 s. If the planner keeps the shape, owner check 2 should ask whether the rest of the lap is dull. With the new points the hashes and tables must be recorded again.
- **m2. Slow players are cut off much more often.** "The same level table works" shows only the casual model. The planner's own `lv0.txt` and `lv1.txt` have the beginner with slips of 0.75 s: not finished on normal in 6 of 60 races on HAYFIELD and in 20 on the new track,
  on hard in 12 and 25. The race is 15 % longer and the 60 s are fixed. Failing scenario: a child on normal sees one race in three stop before the end. Change: put these rows in the evidence and in `docs/kart.md`, and a line in the backlog. The rule itself can stay.
- **m3. "The two sets of colours differ" does not see an empty row.** An empty row is all zeros, which differs from HAYFIELD's. So the planted fault "a row of colours left empty" passes, and the track is drawn black. Change: on each track every layer has alpha 1, and
  ground, asphalt and both kerbs differ from each other and from the sky by a fixed amount.
- **m4. Cutting off the tight part counts as a full lap.** On HAYFIELD the cut from 9 to 14 gains no checkpoint. On the new track the same cut does, because the tracker finds each next segment in its window. The plan only
  picks other points (1 to 15 and 5 to 15), and `docs/kart.md` says a cut "earns nothing". It costs time, so it is no shortcut. Change: say it in the plan and the docs. The cuts test then guards it, so name 9 to 14 in its comment.
- **m5. The cuts test stops at 260 units.** The prototype's loop has `B<A+260`. The infield is only 79 units of sand between the start straight and point 13, against about 340 units of road, so by time alone that cut would win by about 2 s (my estimate). Only the checkpoints stop it.
  Failing scenario: a third track, or a change of the points, puts a checkpoint so that such a cut counts, and the test does not try it. Change: no upper limit, in steps of 10 to 12 units. My search did that with 5 bends each in a few seconds.
- **m6. Six seeds are few for the passes.** On easy, seeds 0 to 5 give 3 passes and the limit is 1. Of 50 other groups of six seeds, one had none. After the owner tunes the table the test can fail with nothing wrong. Change: 12 seeds for the parked races, which take a fraction of a second.
  Also, over 300 races easy has 1.00 passes a race against 1.14 on HAYFIELD. The gap of 62 to 84 in the evidence is mostly chance.
- **m7. Dark karts on dark asphalt.** The tyres and dark parts of all four karts are about (24, 24, 28). Calculated contrast with the asphalt: 1.6 on the new track, 2.4 on HAYFIELD. There are no shadows to help. Change: a lighter asphalt, about 0.33 0.31 0.36, or name the tyres in owner check 3.
  Text is better than today: white, yellow and three driver names have more contrast with the violet sky than with the blue one. Basalt's name stays at 2.0.
- **m8. 720x480.** With 3 or 4 views the map ends 37 pixels past the panel: into the next view, or off the screen for players 2 and 4. With 2 to 4 views the track's name is below the panel, so player 1's lies on another portrait. The plan mentions only the height.
  Change: in a view under 340 pixels high draw no map and put the name on the pack's line, or say in the docs that the choice needs 720p there.

## Nits
- "A fourth race, on the new track, has the same hash" was measured with seed 4, not with the race of step 5. The result above replaces it.
- Step 5 should say that the players' seed is 1002 and that the join, now `test_race == 2`, must also hold for race 4. A mistake shows in the hash.
- A player who has confirmed gets no sign when another one changes the track. The level behaves the same.
- The first lines of `main.c`, `track.h` and `docs/kart.md` say "one original track" and describe its bends.
- "Can the map be read" is a good owner question: its dots are 2 pixels wide and 4 apart.

## Size of the plan
It fits the goal, and one ticket is enough. I would cut nothing. The map is the only extra, and it is about 15 lines.

## Still open
- Fun, and whether the tight part is too hard with a keyboard: only the owner's play can tell. My players and the models are guesses.
- Everything that needs a screen or a pad: colours, the map, the select. Also the frame time on a real PS3.
- The time of the new host tests in the container on a busy Mac. I measured native code only.
