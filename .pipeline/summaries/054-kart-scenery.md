---
status: done
base_sha: e4fade6
rounds: 1 of 3
---
# 054: Things beside the road in the kart racer

**Goal:** both tracks have something to see beside the road and in the distance, and the race does not change.

## What changed
- **Hayfield** has trees, hay bales, fences, hills, a barn with a silo, a windmill, a water tower and a hot-air balloon. **Copper Quarry** has rocks, ore heaps, lamps, a crane, a winding tower, a chimney,
  a rock arch and the quarry's steps.
- **Arrow boards** stand before every sharp bend and point the way.
- All of it is made in code (`apps/kart/source/props.c`) and placed by integer rules, so it follows a track that changes, and is the same on every machine.
- Objects are only seen. A kart drives through them, and a view leaves out an object between its camera and its kart.
- `engine/ps3/extra/audio.c` prints `audio: error ...` in every program, no longer `input: error audio ...`.

## Decisions
- One draw a view with the karts' shader, one buffer a track (512 KiB in all). No fog, no sky picture, no solid objects.
- No object hides the next 90 units of road, about 3 seconds, from any place on the road. The test reads the built triangles.

## Deferred (backlog, "From 054")
- A larger third track needs more room for vertices, or a farther far plane.

## Lanes and results
- `tools/checks.sh 054-kart-scenery`, complete, ended ALL CHECKS PASSED in 14 minutes: host 68 passed, ps3-emulator 4 (the kart racer's and Input and Sound's), 0 failed. The other 11 emulator tests and
  the switch and big-endian lanes were not run: none reads a changed file.
- The race and sound hashes are the old ones. The objects' hash is the same on the host and in RPCS3.
- Not tested: the picture on an RSX, the frame time, a real PS3. The pictures looked at came from a software renderer.

## Owner's checks and results
Open at the close. Handed over 2026-12-25: Kart Racer 01.05. RPCS3 with the keyboard is enough for 1 to 5.
1. One race on each track: do the places look like a farm and a quarry, and is anything ugly or in the way?
2. The boards: seen in time, or too many?
3. The landmarks help to know where you are; thin things (fences, lamps, the crane, the lines on the quarry's wall) do not shimmer much:
4. Off the road into a tree, a rock and a board: they vanish for your own view. Fine, or like a fault?
5. The frame time next to 01.04; the text at the top left over trees, hills, the balloon and the lamps:
6. Two to four players on one television, and a real PS3 (HEN):

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
