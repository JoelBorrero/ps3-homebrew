---
verdict: PLAN_OK
round: 1
---
# 054: plan review

The plan holds. Both tracks look like a farm and a quarry, nothing hides the road, and the cost is small. 0 blockers, 0 majors, 5 minors, 6 nits. Fold the minors in before the code: one of them is a fault that a player
sees (the lamps), and one makes `kart_rivals_frames` fail if the plan is followed to the letter.

"Measured" is the planner's prototype, copied and built again by me: on the Mac with the planner's software renderer, or in RPCS3 where it says so. No PS3 and no RSX picture was seen.

## Checked and found right
- **The pictures.** I looked at a lap of both tracks in 1, 2 and 4 views, and of HAYFIELD in 3, a picture every 1 to 5 s. Nothing floats or is cut off. The landmarks can be told apart, and three boards in a row read as one sign. The start line is free.
- **Hidden road.** The test samples a camera every 3 units on 3 lines. I sampled every unit on 5 lines, with road points every unit on 5 lines, against the built triangles: 1.41 and 1.67 million lines, 0 blocked. Nothing slips between the samples.
- **The rule that leaves an object out.** 10 races for each of the six models, 4 karts. Expert, good and casual never trigger it; beginner has 8 changes in 10 races on COPPER QUARRY and none on HAYFIELD. With the most slips something is left out 6 to 7 % of the time, two objects at once 0.1 %, never three. With that model an
  object vanishes for less than 12 ticks about once per kart and race. That needs no hysteresis. A softer way (blending) needs sorting and a second state, so it is not as cheap.
- **Anywhere, any direction.** 1,200 random places up to 25 units from the centre line, any heading, on each track: near objects cover at most 34 % of the picture on HAYFIELD and 15 % on COPPER QUARRY. Driving the whole lap the wrong way: at most 7 %, and nothing is left out from the road.
- **Text at the top left.** In 428 quadrant views of a lap, more than 5 % of the text box had a contrast under 1.8 in 4, at worst 13 % of the box. Trees and hills
  are dark enough.
- **Margins.** Far things are 14.4 and 17.6 units outside the world (needs 8), and 436 and 484 units away at most (needs under 500).
- **The same places everywhere.** The same two hashes with `-O0`, with unsigned `char`, with ASan and UBSan (no report), and in RPCS3.
- **What was not tried.** The normal program builds with `-Werror`. `kart_packs_frames` runs to its end in RPCS3; only the prototype's two lines differ.
- **The start.** `props_build` takes 0.08 and 0.05 s in RPCS3, which compiles with LLVM and does not interpret. See the table for the whole run.
- **PS3, read in the code.** The 512 KiB command buffer has room: a draw of 7,320 vertices is 29 batches. 17 packs of at most 2 MiB leave room for 512 KiB more. The palette is sampled with nearest filtering at texel centres, so no colour bleeds. The karts bind all four attributes again after the objects.
- **The lanes.** None is missing. `ticker_thread` does not build `audio.c`. The old audio line is only in `audio.c`, `audio.h`, `docs/kart.md` and `docs/input.md` (twice), as the plan says; no expected file has it.

## Minors
- **m1. The lamps do not light the road.** `props.c`, `face(..., side)` for `PROP_LAMP`. The arm points along the road, for all 20 lamps: the light is 0.00 units nearer to the centre line than the pole. Scenario: any lap of COPPER QUARRY; the lamps on the left seem to light the
  sand behind them (picture at 230 units). Turned to the road, the light is 1.45 units nearer, the hash of places stays, and the planner's test passes. It also passes now, so no check sees it.
  Change: turn the arm to the road, and test that every light is at least 1 unit nearer to the centre line than its pole.
- **m2. The new line would also come out of the rivals test.** Criterion 8 says "a new line of the replay build". `apps/kart/Makefile:65` defines `KART_REPLAY` for `kart_rivals_frames` too, and the planner's own run shows both lines there. Scenario: `#ifdef KART_REPLAY` makes `kart_rivals_frames` fail, and its expected file may not change.
  Change: say `KART_REPLAY` without `KART_RIVALS_TEST`.
- **m3. Two fixed arrays have no limit check.** "A third track gets its own" objects, but only the vertices are counted. `eyes` and `road` hold 256 places (a lap of 1,024 units; today 627 and 740), and the list holds `PROPS_MAX`. Scenario, measured: with a list of 70 the quarry's 74 objects write past its end (ASan). A third track with a longer lap does the same.
  Change: return -1 for both, as for the vertices, and add both to the edge cases.
- **m4. Two promises have no check.** (a) "Another object is there": with that rule switched off, the planner's test finds nothing; only the hash changes, and a new hash looks like a wanted change. (b) The colours of criterion 7 are not in the planner's test: a board in the asphalt's colour passes.
  Change: a check that no two near circles overlap, and the colour check from `kart_scene_test`. Plant both faults. Name the pairs: the light parts of the tree and rock colours are 0.01 from the ground's colour, and white is 0.05 to 0.09 from the light kerb, so "all differ" would fail. Yellow board against sky, ground, asphalt and kerbs is enough.
- **m5. The landmark criterion has little room.** HAYFIELD has a landmark in view on 86.6 % of the sampled lap; the limit is 85 %, so 4 more samples of 209 without one fail. That is fine as a guard, since nothing here is random. But it asks only for the landmark's middle and not for what stands before it. Say so in the test's comment.

## Nits
- The backs of the boards are nearly black. On HAYFIELD three stand at the left at 303 to 336 units, as dark empty boards. They face away and mislead nobody. A lighter grey, or the normal lifted as on the front, would look better.
- Driving the wrong way on HAYFIELD shows such backs in about half of the places. Fine.
- The skyline is drawn first. Near objects first would save the RSX some pixels at no cost.
- `props_in_the_way` in the prototype takes sine and cosine for every object. The plan already says once a view; `checks.sh` cannot see it.
- The plan's lane command stops at 60 s. Give it `PS3_TIMEOUT=300`, as `tools/checks.sh` does, for a busy machine.
- The audio line comes from the backlog, and 055 collects small fixes. The coordinator should make sure that only one ticket takes it.

## Size
It is one ticket. I would leave nothing out. If something must go, take the fences: 5 pieces for 11 % of the triangles on HAYFIELD.

## Measured in RPCS3
Headless, one run at a time, beside other agents' work (load 9 to 12). Without the build, which the lane's 60 s do not count.

| Program | Whole run, twice |
|---|---|
| `kart_frames` of today | 40 s and 46 s |
| `kart_frames` with the prototype | 40 s and 39 s |

Race hash and sound hash are the committed ones in all four. So the objects cost the lane nothing that can be measured. The planner's 254 s were two emulators at once, with their builds.

## Still open
- The picture on the RSX: thin things that shimmer (lamps, fences, the crane), and depth on real hardware. The software renderer has no smoothing either, but it is not the RSX.
- The frame time on a real PS3 and in RPCS3 with a real renderer. The plan's numbers are estimates.
- Whether an object that vanishes looks like a fault to a person: owner check 4.
- I did not run `input_frames` or the changed `audio.c`, and I did not repeat the planner's table of hidden pixels or the planted faults of the plan.
