---
round: 1
decision: fix
---
# Triage

The review approves. The fixes are small, so the implementer makes them and no second review round follows; the coordinator reads the difference.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| m1 The picture that changes the stage says "CPU VS CPU" | minor | accept | A wrong picture that everyone sees; a checkpoint guards it |
| m2 A pause from pulled-out pads can take 16.8 ms | minor | accept | The two pictures of a won round's canvas can do it for a pause too, if it stays that small; else the true numbers go into the docs and the speed check |
| m3 Four stages and player 4 are in no hashed picture | minor | accept | A committed list of the files' hashes costs nothing |
| m4 A sound that is cut short gives no message | minor | accept | The docs say it |
| m5 With three or four people TEAMS changes nothing on the screen | minor | defer | The next ticket of this game, with the music; the owner's check 5 names it |
| The faults that nothing catches: joining with Cross, PLAYERS below the people, stick up | - | accept | A second player joining is the point of this game, and the short script can show it. The rest stays as the review lists it |
| `generate.sh` inside the repo skips the patch without a word | nit | accept | One check with a message, here only; Starfall's goes to the backlog |
| `new-assets/` starts no new build | nit | accept | One line |
| `save` in the Pillow stand-in | nit | accept | Take it out if nothing needs it |
| The report on the ps3-emulator tests | nit | accept | One sentence |
| Two tests translate the same program | nit | defer | 100 s of each complete run; backlog |
| The winner's screen without a pad | nit | reject | It is the plan's table |

## Fix plan (if decision = fix)
1. m1, with `humans` kept and a checkpoint on that picture.
2. m2, then the numbers in `docs/capture.md` and one run with four pads and pulled-out pads in the speed check.
3. m3: the list of hashes, checked in `ticket_after`. m4: the docs.
4. The short script: a pad joins with Cross, PLAYERS goes below the number of people once, and stick up is used. Plant the review's faults again.
5. The accepted nits. Only the short script's expected hashes change, and each change is explained in the report.

## Usage
- Rounds used: 1
- Notes on quota cost: one implementer and one reviewer session; the implementer was stopped once by a usage limit.
