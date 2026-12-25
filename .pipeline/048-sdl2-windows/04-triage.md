---
round: 1
decision: fix
---
# Triage

The review approves. The fixes are small, so the implementer makes them and no second review round follows; the coordinator reads the difference.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| In fullscreen, a size over the limit changes the window | minor | accept, as a listed deviation | The picture is complete; stopping the game would be worse for a player |
| Flags that SDL refuses together make a window | minor | accept | Test with one of the three, and list the refusal as a deviation |
| Six planted faults pass every test | minor | accept, all six | The first guards memory |
| The logical size's deviation is a little larger than the docs say | nit | accept | One sentence |
| An old comment in Starfall's patch | nit | defer | A change to the patch changes the port; next time it is edited |
| Two units in one list | nit | accept | One word |
| `picture_copy`'s promise and odd widths | nit | accept | The comment only |
| Three long lines | nit | accept | Wrap them |

## Fix plan (if decision = fix)
1. One check for each of the six faults in `sdl_window_test`, host and big-endian; plant each fault again and see it caught by name.
2. The flags test, and both deviations in `docs/translator.md`.
3. The accepted nits.

## Usage
- Rounds used: 1
- Notes on quota cost: one implementer and one reviewer session.
