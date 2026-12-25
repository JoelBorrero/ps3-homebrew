---
verdict: APPROVE
round: 1
---
# Code review

No blocker, no major, 2 minors, 5 nits. I found nothing that stops the game, hangs it or draws rubbish. Nobody has seen a picture from the RSX yet.

## Lanes run again
In the lanes container with 3 processors, on the uncommitted code. Emulator tests ran one at a time, with other agents' containers on the machine.
- host: `bash tools/host-lane.sh tests/host/kart_props_test.c tests/host/kart_scene_test.c tests/host/kart_replay_test.c` - 3 passed, 0 failed. The other host tests were not run.
- ps3-emulator: I built the four tests side by side, as the lane does, then ran each with `tools/rpcs3-run.sh` and a limit of 300 s. All four end with `rpcs3: ok` and print their committed output.

| Test | Run, without its build |
|---|---|
| `kart_frames`, nothing else in its container | 44 s |
| `kart_frames`, beside 3 busy loops on the same 3 processors | 101 s |
| `kart_rivals_frames` | 50 s |
| `kart_packs_frames` | 41 s |
| `input_frames` | 30 s |

- Normal builds of `apps/kart` and `apps/input`, on copies: both end with 0, and no line has "warning" or "error".
- `ticket_before` of `checks.sh`, UBSan and ASan included: nothing reported. I did not start `tools/checks.sh`.

## Plan conformance
- Acceptance criteria met / missed: all met.
- Out-of-scope changes: none. The three deviations in the report are sound.
- Owner's checks: all six are open. They do not block the verdict.

## What I checked
**Drawing, read against the library's machine code (`librsx.a`)**
- `bind_mesh` sets all four attributes that any pass uses, so none is left over from the pass before. The karts bind their own again, and so does the text.
- `rsxDrawVertexArray` empties the vertex cache itself, sends a first batch of 1 to 256 vertices and then batches of 256. Every start and every count above 0 is right, and `draw_props` never asks for 0.
- The palette has a pitch of 64 bytes and is written before the texture cache is emptied. It is read with nearest filtering at texel centres.
- Culling is off in `video_begin_frame`, so the winding of a shape does not matter. Normals point away from each shape's middle, and the model matrix is the identity.
- Depth test, function and write are set before the objects and stay for the karts. The next view and the text turn them off.
- The driver select draws portraits and text only: no karts and no objects. A change of track changes one index; both buffers exist from the start.
- Memory: 512 KiB more, beside at most 17 packs of 2 MiB.
- Split draws: the real `draw_props` with a stub for the draw call, 10,320 places beside or inside objects. 0 wrong vertices, at most 3 calls. The first object, the last near one and neighbours were among those left out.

**Pictures,** from a copy of the implementer's renderer with the final code. It is not the RSX.
- A lap of both tracks in 1 view (24 pictures each), the other way round (12 each), off the road (12 each), and 2, 3 and 4 views (14 each).
- Nothing floats, is cut off or stands on the road. Arrows point the right way. The backs are plain grey and mislead nobody.
- 5,000 random places within 10 units of an object, any heading: near objects cover at most 28 % of the picture, and the camera is never inside the circle of an object that is drawn.

**The race.** `game/kart`, `tests/kart` and `engine/src` have no change against the base, and nothing in them names the objects. Race and sound hashes are the committed ones.

**Places.** The same output with clang at `-O0`, `-O2`, `-O3 -ffast-math -funsigned-char` and with fused multiply-add, with GCC, with ASan and UBSan, and on the PS3's processor in RPCS3. The vertex count depends on a float test for flat triangles, but the smallest
one is 20,000 times above that limit.

**Room in `kart_props_test`**

| | HAYFIELD | COPPER QUARRY | Limit |
|---|---|---|---|
| Nearest vertex to the centre line | 10.33 | 10.04 | 9.4 |
| Gap between two circles | 0.52 | 3.46 | 0 |
| Light nearer than its pole | no lamps | 1.45 | 1 |
| Farthest vertex from a camera | 436 | 484 | 500 |
| Far things outside the world | 14.4 | 17.6 | 8 |

It reads the built triangles, except for the gap between objects, the landmark's middle and the strip, which use the list. Its expected output is the two lines the plan names.

**The audio line.** The old text is only in this ticket's folder. No test or tool reads it. `apps/sdlrender` has its own line, which is another one.

**`checks.sh` and its exact lines.** A renamed variable or a comment behind the call makes it fail. That is acceptable: the message names what is missing, and the file goes away with the ticket's folder at close.

## Faults I planted
One at a time on copies, none of them from the report.

| Fault | Caught by |
|---|---|
| normals inwards; trees twice as large; fences across the road's direction; landmark 4 units outside; strip mirrored; lap limit one unit too long; sight 20 units shorter; eye at 6 units | `kart_props_test` |
| skyline with a gap; barn without a roof; trees without a top; places rounded with floats; no gap between objects; road needs 8 units | the expected output only |
| leaves in pink; trees half as large; landmarks turned round; yellow and grey sides of a board exchanged; arrows inside the board | nothing |
| strip without its 1.1 units to the side; strip of 5 units instead of 7 | nothing |
| `main.c`: a left-out object is drawn after all; nothing is drawn after a gap; normals read from the positions; a palette 1 texel wide; the wrong matrix; no depth test; the first track's palette for both | nothing |

The third row and most of the last are pictures, which the plan leaves to the owner.

## Findings
### [minor] The split of the draw and the strip's size have no lasting check
- Where: `apps/kart/source/main.c:598`, `tests/host/kart_props_test.c:267`
- Failing scenario: a later change writes `first = p->first`. A kart in a tree then fills its own view with the tree again, and every lane passes. The same goes for a shorter or narrower strip. Today's code is right: see the 10,320 places above. The report's
  test for this is outside the repo.
- Suggested fix: move the loop that finds the runs into `props.c`, where `kart_props_test` can check that each vertex is in one run unless its object is left out. For the strip, test an object whose edge is just inside its side and its end.

### [minor] A longer third track meets other limits than the documented one
- Where: `docs/kart.md:164`, `apps/kart/source/props.h:17`
- Failing scenario: HAYFIELD's points times 1.2, a lap of about 750 units of the 1,024 allowed, need 8,664 vertices of 8,192, so `props_build` returns -1. With more room, COPPER QUARRY times 1.2 has a skyline beyond the far plane. HAYFIELD mirrored fits,
  but a fence is left out for a kart on the road's edge, because a fence may stand nearer than its circle. The host test reports all three, so no player meets them.
- Suggested fix: say in "A third track" that the vertices are about 90 % used and that the far plane limits the size of the world. No code change is needed now.

### [nit] Thin broken lines on the quarry's wall
- Where: `apps/kart/source/props.c:426`
- Seen from the far side of the track, beside the crane. They are the level parts of the steps, seen almost from the side and less than a pixel high, so they may flicker while driving. It belongs in the owner's check 3.

### [nit] White text over the balloon's yellow and a lamp's light
- Where: `apps/kart/source/props.c:280`
- For a moment one or two letters of the HUD are hard to read. The owner's check 5 names trees and hills; it could name these too.

### [nit] The sight rule looks 88 units ahead, not 90
- Where: `apps/kart/source/props.c:516`
- 90 / 4 is cut to 22 steps of 4 units. The test looks at 90 units and passes.

### [nit] The hash holds kinds and places, not sizes and directions
- Where: `apps/kart/source/props.c:666`
- An object of another size or direction on the PS3 only would not show. All of them come from the same integers, so I would leave it.

### [nit] The report's numbers for hidden road far away
- Where: `.pipeline/054-kart-scenery/02-impl-report.md`, "Known gaps"
- 21 to 29 % on HAYFIELD is above the plan's 7 to 26 %. It is road beyond the next 90 units, so no criterion is touched. I did not measure it again.

## Still open
- The one complete run of `tools/checks.sh`, with `main` merged in.
- The owner's six checks, among them the picture on the RSX, the frame time and a real PS3.
