---
verdict: APPROVE
round: 2
---
# Code review

Every accepted finding of round 1 is closed, and I found no wrong result in the fixes. They cost speed in one case, which the docs should name.
0 blockers, 0 majors, 1 minor, 3 nits.

"Mac" is native ARM64 code (clang, `-O2`), on a busy machine. No PS3 was used.

## Lanes run again
Single tests only, in the lanes container. No whole lane was run.
- host: `bash tools/host-lane.sh tests/host/{heap,sdl_surface,sdl_files,sdl_audio}_test.c tests/host/xlat_{cheapbig,cthreads}` - `6 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/heap_test.c` - `1 passed, 0 failed`
- ps3-emulator, switch-ps3-emulator, switch-host: not run in this round. In round 1, on the code of that round, `heap_budget`, `kart_packs_frames` and `starfall_frames` passed.

## Plan conformance
- Acceptance criteria met / missed: met. The plan's words on 32 headers and on a refused `realloc` now say what the code does.
- Out-of-scope changes: none.
- Owner's checks: open. They do not block the verdict.

## Round 1's findings
| Finding | Closed? |
|---|---|
| M1. `realloc` refused though it could grow in place | Yes. My random test now stops on such a refusal: 0 in 5 runs, where round 1's code had 2 to 13 a run. 40 to 80 MiB fits at the first call |
| m1. One call joins very many blocks | Yes. `malloc(64 KiB)` after 1,000,000 scattered frees: 0.01 ms on the Mac (790 before). See m1 below for what it costs |
| m2. The heap's end for `realloc` | Yes. 8 bytes too many is caught |
| m3. A large block moves because of a small freed one | Yes. 30 to 40 MiB stays in place, and the top is at 40 MiB (70 before) |
| n1, n2, n3 | Yes: a case, a comment, a sentence |

## New findings

### [minor] m1. Above the limit of 512, small blocks cost about 4 times as much
- Where: `translator/runtime/libc.c:494`; `docs/translator.md:665-678`, which does not say it.
- Failing scenario: a program that frees more than 512 small blocks and then allocates them again, for example all its particles in each frame. PowerPC instructions for one `malloc` and `free`, 16 to 255 bytes:

  | Blocks freed, then taken again | Round 1 | Now |
  |---|---|---|
  | 503 | 254 | 264 |
  | 520 | 254 | 1,165 |
  | 2,000 | 254 | 956 |

  For 2,000 blocks a frame that is 1.9 million instructions, about 0.6 ms on a PS3 at one instruction a cycle (an estimate, without cache misses), against 0.2 ms. The plan's limit of 400 is for 256 live blocks, and is met.
  It is a steady cost, not a pause, and no pattern costs more than one join for each free.
- Suggested fix: one sentence in the docs. The limit can be chosen again when a game shows it; that is a line for the backlog. No other round is needed.

### [nit] n1. The loosened check in `heap_test` is not needed
`tests/host/heap_test.c:255-256`. It is right: a request larger than the whole heap can never fit, so it cannot hide a wrong refusal, and `w.largest` is still compared. But no run meets it. The largest request is 200,000
bytes in a heap of 2 MiB, and 600 in the one of 64 KiB. With the old, strict line the output is the same. So the report's "The new small heap was the first to meet it" is wrong for this version of the test. Take the old line back.

### [nit] n2. No test has the runtime's blocks in the count
`translator/runtime/libc.c:494`. If blocks released by the runtime are not counted, `heap_test` passes, and the counter goes below 0 when `malloc` reuses them. The code is right; my own test catches the fault.
A few `c_own` and `c_release_owned` in the case of 300 blocks would do.

### [nit] n3. The check of the block before the join in `c_resize` is not tested
`translator/runtime/libc.c:540`. Joining before the check of the header passes `heap_test` too. It changes only which message a wrong program gets.

## The fixes, looked at one by one
- **The second `c_resize`.** The lock is open between it and `c_alloc`, as it was between the first one and `c_alloc`. That is safe: it reads the header and the block after it again, under the lock, and keeps nothing from before.
  The block itself is in use, so a join never moves or frees it; only its flag for the block before can change. If another thread frees the block in that gap, which is the program's mistake, the call gives NULL and does not stop.
- **The join inside `c_resize`.** The header is read again after it. Without that, `heap_test` fails.
- **The counter.** It goes up in one place, down in one, and to 0 in the join; the runtime's blocks take the same way. I compared it with the lists after every call in 400 bursts of 505 to 520 blocks, a third of them the
  runtime's, and after every 7th call of the random mix: always equal, and always below 512.
- **Around the limit.** After a join the count is 0, so the next join needs 512 more frees. Two calls that alternate cannot set it off each time.

## What I ran
- **My random test**, with the new check and the bursts: 3 seeds with the address and undefined-behaviour sanitizers on the Mac, 1 shorter seed with them on x86-64, and the same seed on big-endian. All pass; x86-64 and big-endian print the same.
- **Threads**: 4 threads with the thread sanitizer: no report, contents kept, heap empty at the end.
- **Faults of my own** in the new code, against `heap_test`:

| Fault | Result |
|---|---|
| counter not lowered on reuse; not reset by a join | caught, both |
| no join at the limit | caught |
| no second look in `realloc` | caught |
| header not read again after the join | caught |
| no join in `c_resize` | caught |
| `realloc` 8 bytes past the heap's end | caught |
| requests below 1,000 bytes refused without a join | caught |
| the runtime's blocks not counted | **not caught** (n2) |
| the join before the check of the block | **not caught** (n3) |

- **`checks.sh`.** It fits 046's script: the same settings and two functions, and the scope names every changed file. The ticket's own checks are there: the two sizes, no name of the old allocator, no old number in the docs, the four lines
  of `sdl_surface_test` by their text, `cheapbig` failing on the base's runtime, and that the new tests ran. `CHANGED_EXPECTED` names only the two `sdl_surface_test.expected` files, which the plan explains.
  I ran `ticket_before` on this tree: no fault reported. `ticket_after` needs a complete run and was only read.

## Still open
- The complete `checks.sh` run with `main` merged in. `base_sha` must first name the merged commit of `main`, as the report says.
- `switch-host`, and 8 of the 11 `switch-ps3-emulator` programs with the new allocator: part of that run.
- The owner's checks, and a real PS3.
