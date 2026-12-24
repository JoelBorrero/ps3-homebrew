---
round: 1
decision: fix
---
# Triage

| Finding | Severity | Decision | Reason |
|---|---|---|---|
| M1. `realloc` gives NULL though the block could grow where it is | major | accept | A game can lose its data or stop while there is room |
| m1. One `malloc` can join very many waiting blocks at once | minor | accept | A pause of a whole frame is seen. A limit on how many may wait bounds it |
| m2. The heap's end is not tested for a `realloc` in place | minor | accept | A write past the heap would go unseen |
| m3. A growing block moves because of one small freed block | minor | accept | Needless copies of many MiB, and a higher top |
| n1. The address in the check word is not tested | nit | accept | One case |
| n2. The comment in `heap_budget` | nit | accept | |
| n3. `realloc` never grows into the free block before it | nit | accept, docs only | One line; moving down is not in the plan |

## Fix plan
1. M1: when `c_alloc` finds no place, `c_resize` looks once more before `ENOMEM`. The review's scenario goes in `heap_test`, and `step` compares a refused `realloc` with
   the room behind the block too.
2. m3: `c_resize` joins the waiting blocks first when `n >= C_JOIN_FROM`.
3. m1: a count of the waiting blocks; at a limit, a `free` joins them all. Choose the limit so that one join stays well under a millisecond on a PS3 by the
   counted instructions, and the cost of the small mix stays under the plan's 400. The plan's criterion and `docs/translator.md` say what one call can read at most.
   If this needs more than about 10 lines, stop at the docs and say so: it then goes to the backlog.
4. m2, n1: a case each, tried with the fault. n2, n3: the words.

# Round 2

The review approved the code: no blocker or major. What is left is small and needs no new round, then one complete run with `main` merged in.

| Finding | Severity | Decision | Reason |
|---|---|---|---|
| m1. Above 512 waiting blocks, small blocks cost about 4 times as much | minor | accept in the docs, defer the rest | About 0.4 ms a frame for 2,000 blocks. A pause was worse. The limit can change when a game shows it |
| n1. The loosened check in `heap_test` is not needed | nit | accept | The strict line comes back, and the report's sentence goes |
| n2. The runtime's blocks in the count are not tested | nit | accept | A few lines in one case |
| n3. The check of the block before the join in `c_resize` is not tested | nit | reject | It changes only which message a wrong program gets |
