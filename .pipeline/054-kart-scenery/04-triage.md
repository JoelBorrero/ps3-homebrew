---
round: 1
decision: fix
---
# Triage

The review approves. The fixes are small, so the implementer makes them and no second review round follows; the coordinator reads the difference.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| The split of the draw and the strip's size have no lasting check | minor | accept | A later change could fill a view with a tree and pass every lane |
| A longer third track meets other limits than the documented one | minor | accept | Docs only |
| Thin broken lines on the quarry's wall | nit | accept | Named in the owner's check 3 |
| White text over the balloon and a lamp | nit | accept | Named in the owner's check 5 |
| The sight rule looks 88 units ahead | nit | reject | The test looks at 90 and passes; a change would move objects |
| The hash holds no sizes and directions | nit | reject | They come from the same integers |
| The report's numbers for road far away | nit | reject | No criterion is touched |

## Fix plan (if decision = fix)
1. The loop that finds the runs goes into `props.c`; `kart_props_test` checks each vertex: in exactly one run, unless its object is left out. For the strip: an object whose edge is just inside its side and its end is left out, one just outside is not. Plant the review's faults for both.
2. `docs/kart.md`, "A third track": the vertices are about 90 % used, and the far plane limits the size of the world.
3. The two owner's checks name the wall's thin lines, the balloon and the lamps. No place, picture or expected output changes.

## Usage
- Rounds used: 1
- Notes on quota cost: one implementer and one reviewer session.
