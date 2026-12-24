---
status: awaiting-owner
round: 2
---
# Implementation report

The guest heap is now 96 MiB (was 32), its blocks have the size that was asked for, and freed neighbours join. The RSX's host buffer went from
128 MiB to 1 MiB, which makes the room for it on a PS3.

## Round 2: the review's findings
The cases are in `heap_test`. "Undone" is the fix taken out of a copy.

| Finding | Change | Case, and what failed with the fix undone |
|---|---|---|
| M1. `realloc` gives NULL though the block could grow in place | `rt_c_realloc` calls `c_resize` once more when `c_alloc` finds no place | "a full heap, and the only room is a waiting block behind: in place" failed. The random test failed too, at call 2,652: `step` now compares a refused `realloc` with the room behind the block. The review's scenario is the case "5/12 of the heap to 10/12"; it passes with either M1's or m3's fix |
| m3. A growing block moves because of a small freed one | `c_resize` joins the waiting blocks first from 64 KiB on, then reads the block's header again | "a large one does not move because of a waiting block behind" failed. Without the second read of the header, "nor does a waiting block before it do harm" failed |
| m1. One call can join very many blocks | A count of the waiting blocks: the `free` that makes it 512 joins them all. 6 lines of code | "20,000 small blocks freed: fewer than 512 wait at any time" and "no call reads more headers than 512 of them need" failed. With the count not lowered on reuse, "300 blocks freed and taken again, five times" failed |
| m2. The heap's end for a `realloc` in place | Tests only | "the last block grows to the heap's end, and not one byte more" failed with 16 and with 8 bytes too many, and with 8 too few |
| n1. The address in the check word | Tests only | "a free inside a block, where a copy of a header lies" failed without the address |
| After the review of round 2 | Tests and docs only: every third block of the 300 is the runtime's, and one sentence on the cost above 512 waiting blocks | "then 600 freed: 512 are joined, and the rest waits" fails when the runtime's blocks are not counted |
| n2, n3 | The comment in `heap_budget`; one sentence in `docs/translator.md` | none: words |

- **Why 512.** The join of 512 blocks freed in a scattered order takes 246,000 PowerPC instructions, about 480 for each. That is 0.08 ms on a PS3 at one instruction a cycle, and below 1 ms
  up to 13 cycles an instruction. Cache misses are not counted, and no PS3 was measured. The plan and the docs say what one call can read at most.
- **`heap_test` changed in two more places.** The random test has a fourth run, a full heap of 64 KiB with only small blocks: the three others never met M1.
  The case of 1,000 waiting blocks now has 500, below the limit.
- All 31 faults of round 1 were planted again in the new code: all caught. The test also passes with the address and undefined-behaviour sanitizers (Mac).
- Nothing was generated again: `regenerate.sh` makes files from the translator, not the runtime, and neither the translator nor its programs changed. The two `heap_test.expected` files are the
  test's own output, read line by line against the old ones: 15 lines more, none changed.

## Done (map to acceptance criteria)
- [x] **Sizes and memory.** `RT_HEAP_SIZE` is 96 MiB, `HOST_BUFFER_SIZE` 1 MiB. `tests/ps3-emulator/heap_budget` passes: the least free memory is
      33,840 KiB (33 MiB) of 214,016, while the file's block grows from 16 to 32 MiB. With the old 32 MiB heap and the 1 MiB buffer it was 97,328 KiB.
- [x] **Surfaces.** 27 of 1280x720 fit and the 28th stops (`sdl_surface_test`). After freeing all, a block of 90 MiB fits (`heap_test`).
- [x] **Joining.** `heap_test` frees everything in three orders; after the waiting blocks are joined the top is back at the heap's start.
- [x] **Refusals and searches.** Each refusal in `heap_test` is compared with a walk over the whole heap. With 5,000 holes of 1,030 bytes `malloc(1100)`
      reads at most 32 headers while there is room above the top; without room it finds the one hole that fits, behind the others.
- [x] **`realloc`** in place, copied and refused: `heap_test`, with contents.
- [x] **What stops.** Second free (also after joins, and at the top), free inside a block, the guest's `free` and `realloc` of a runtime block, changed
      header, forward link, back link and end size: each in a child process in `heap_test`.
- [x] **Messages** as the plan words them.
- [x] **The lock** is a counter in `heap_test`: 1 wherever a header, list or the top is used, 0 after each call, and taken once by a `free`.
- [x] **Cost**: 243 and 271 instructions after round 2, see below; the limit was 400.
- [x] **`cheapbig`** passes on x86-64 and big-endian with QEMU's output. On the base's runtime it ends normally and prints `race: block 1 of 3, 8294400 bytes,
      did not fit`, and two more levels that did not fit.
- [x] **Expected outputs**: only the four lines of `sdl_surface_test` changed (host and big-endian); `checks.sh` compares them by their text.

The three findings on order, lock and budget (M1, M2, M3) and all others are in `01-plan.md`. The waiting lists of m4 are in: they are 3 short places in
`libc.c` (put, take, join all), and did not make the allocator hard to check.

## PowerPC instructions of one malloc and free
| | Base | Round 1 | Now |
|---|---|---|---|
| `malloc(24)` + `free` | 129 | 233 | 243 |
| 16 to 255 bytes at random, 256 live | 171 | 261 | 271 |

Counted for 1,000 pairs, less a run with 0 pairs (3,000 pairs of the second line give 268 each); the second line includes about 5 of the random generator. A small `main` that includes `runtime.c`, built and run in the lanes container:

    powerpc64-linux-gnu-gcc -std=c11 -O2 -w -mcpu=cell -static ppc.c -lm -o p
    env -i K=<kind> N=<pairs> qemu-ppc64 -one-insn-per-tb -d exec -D /dev/stderr ./p 2>&1 >/dev/null | grep -c ^Trace

It is a count, not a time: cache misses and the lock (this build has no threads) are not in it. The limit of 400 has no automatic check, as planned.

## Faults planted
Each was put into a copy of `libc.c`, `heap_test` run, and the fault taken out. All were caught.

| Fault | First check that failed, or how it ended |
|---|---|
| no join with the block before | "all freed, one block of 6 MiB less than the heap" |
| no join with the block after | "all of it comes back" |
| top not lowered | "and all of it comes back" |
| "before is in use" not set again on reuse; the same in `realloc` | stops with `heap damaged` |
| rest of a split not made, or not freed | "32 bytes less: the rest is a free block" |
| rest of the own list not searched | "without, it finds the one that fits behind them" |
| rest of the own list searched before the top | "malloc reads at most 32 headers" |
| header not cleared on `free` | "a block freed twice, joined to the one before" |
| header left behind at the top | "the last block freed twice, inside another by then" |
| forward link not checked; back link not checked on a read | "a freed block's link changed to a live block: stops" |
| back link not checked on taking a block out | "the same, then the block after it freed: stops" |
| size at the end not checked | "a freed block's size at its end far too large: stops" |
| overlap of 16 bytes at the heap's end | crash |
| 16 bytes too few at the heap's end | "one block as large as the heap" |
| `realloc` copies the new size | stops: bad guest address |
| `realloc` to less keeps the rest | "realloc to less: in place, and the rest serves another block" |
| no lock in `free`; none in `malloc` | "malloc and free take the lock once each" |
| check and release of a `free` in two locked steps | the same |
| the lock kept after a refused `free` | the test does not end |
| no join before a refusal | "and so does a smaller one that would be refused" |
| no join before a large request | "a request of 64 KiB joins the blocks that wait first" |
| waiting mark not checked on `free` | "a small block freed twice: stops" |
| waiting mark not checked on `malloc` | "a waiting block's link changed to a live block: stops" |
| runtime's mark not checked | "a free of the runtime's block: stops" |
| `calloc` without zeros | "random calls agree with the model" |
| no overflow check of the size | "larger ones do not, up to the largest number" |
| `realloc(NULL, n)` as `malloc(0)` (the base's bug) | "realloc of NULL is malloc of the size" |
| header written in the CPU's byte order | `heap_test` in the big-endian lane (exit 3); it still passes on x86-64, as it must |

Two faults were not caught at first, and `heap_test` got a case for each: the header left at the top, and the back link when a block is joined. A third,
"header of the next block not cleared on joining", could not fail anything: that code was not needed, and it is gone.

`heap_test` against the old allocator fails 14 checks, for the reasons expected (sizes, joining, `realloc` in place).

## Deviations from plan (and why)
- **`realloc(NULL, n)` was wrong before this ticket** and is fixed: it called `malloc` with size 0, so the program got 16 bytes whatever it asked for.
  The plan says "as today", but such a program writes past its block, and now stops for a mistake that is ours.
- `files.c` changed in code, not only comments: `c_own` now takes the call's address for its message.
- `used_block` in `sdl_files_test` needed no change: the waiting lists give the same small block back.
- Step 1's lanes ran in groups side by side with `PS3_TIMEOUT=300`, not one by one with the default of 60 s: see "Lanes run".
- Step 4's `switch-ps3-emulator` with the new allocator was run for three programs at first, and for all 11 only in the complete run.

## Lanes run
**The complete run passed at the first try**, on 2026-12-24, 17:34 to 18:17 (43 minutes, 6 jobs at once), with `main` (6cfcbdf) merged in. HEAD was e6cde38, with the last changes of the
triage (`docs/translator.md`, `heap_test` and its two expected files) not yet committed. Nothing but this report has changed since.

    PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 044-guest-heap'

    slowest: tests-tools 1375 s, switch-ps3-emulator/starfall_frames 794 s, switch-ps3-emulator/sdlaudio_frames 789 s
    host: 55 passed (53 + 2), 16 by exit code only
    switch-host: 13 passed (13 + 0)
    big-endian: 40 passed (38 + 2), 7 by exit code only
    ps3-emulator: 13 passed (12 + 1)
    switch-ps3-emulator: 11 passed (11 + 0)
    ALL CHECKS PASSED

The times are those of whole jobs, the build included. The run also made the files of `regenerate.sh` in a copy: no difference to the committed ones.

What follows are the runs before it.

After round 2, before the merge, the tests this ticket touches, `PS3_TIMEOUT=300`:
- host: `bash tools/host-lane.sh tests/host/{heap,sdl_surface,sdl_files,sdl_audio,nx_framebuffer,files}_test.c tests/host/xlat_{cheap,cheapbig,clib,cthreads}` - `10 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh` with the same but `nx_framebuffer_test` (it has none there) - `9 passed, 0 failed`
- ps3-emulator: `bash tools/ps3-emulator-lane.sh tests/ps3-emulator/{heap_budget,xlat_cthreads}` - `2 passed, 0 failed`
- switch-ps3-emulator: `starfall_frames` - `1 passed, 0 failed` (150 s, load 12); `sdlsurface_frames`, `sdlfiles_frames` - `2 passed, 0 failed`.
- `regenerate.sh` in a copy, in round 1: no difference to the committed test files. Not run again, see "Round 2".

Step 1, the 1 MiB buffer alone with the old 32 MiB heap:
- ps3-emulator, whole lane - `13 passed, 0 failed`
- switch-ps3-emulator, whole lane, on the base and with 1 MiB: every test passed on both, but three only when repeated. No run gave a wrong output; every failure was a timeout.

### The timeouts, and what the `starfall_frames` comparison showed
**The 1 MiB buffer does not slow `starfall_frames`.** Run at the same time on a quiet machine, it passes on both. The limit was 300 s in all these runs, never more:

| Run | Load at the end | Base | 1 MiB |
|---|---|---|---|
| 1: six tests at a time | not recorded; 20 to 130 on the Mac | passed | **timeout** |
| 2: with another run of mine beside it | 36 | **timeout** | **timeout** |
| 3: only these two | 2.6 | passed, 80 s | passed, 78 s |

`sdlsurface_frames` and `sdlfiles_frames` timed out on both in run 1 and passed on both in run 2: 106 and 107 s, 76 and 74 s. In run 1 the container got about 3.3 processors for six tests.

An earlier run, with the lane's default of 60 s, was stopped: `nxhello_frames` had timed out on the base; it passed on both in run 1. `heap_budget` with the 96 MiB heap timed out once at 60 s, while
another ticket's lanes used nearly all processors. Run again with a time for each line, RPCS3 needed 111 s to start and the program 3 s.
So on a loaded machine these tests time out with or without this ticket: the complete run needs a quiet one.

## Known gaps / doubts
- No real PS3 and no picture was seen. All memory totals are RPCS3's without firmware; without firmware the sound port is not counted either.
- A file of 32 MiB or more uses nearly all of a PS3's memory while it loads, and one of 64 MiB does not load (docs, "Memory on the PS3 (044)"). For the backlog: read files at
  their real size.
- A write past a block's end is found when the next header is read, which can be much later.

## Owner's checklist and results
Headless RPCS3 draws nothing, so it cannot show a problem with the smaller RSX buffer.
1. `starfall.pkg` in RPCS3 with the firmware: starts, looks and plays as before.
   Result:
   Log or screenshot:
2. `kart.pkg` in RPCS3 with the firmware: 4 players, one full race, no missing or flickering parts.
   Result:
   Log or screenshot:
3. Both on a real PS3, when one is at hand: they start, and the start takes no visibly longer. If one does not start, look in the log for
   `out of memory for guest memory` (the heap is too large: make `RT_HEAP_SIZE` smaller) or `out of memory for the RSX host buffer` or `rsxInit failed`
   (the system wants another RSX buffer: 4, then 16 MiB).
   Result:
   Log or screenshot:
4. `hello.pkg` and `sprites.pkg` in RPCS3 with the firmware: one look each, they draw as before.
   Result:
   Log or screenshot:
