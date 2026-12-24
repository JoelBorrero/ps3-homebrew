---
verdict: CHANGES_REQUESTED
round: 1
---
# Code review

The allocator is sound: I could not make it give out memory in use, lose memory, damage its lists or stop a correct program.
One thing blocks: `realloc` can say that the heap is full when the room is there. The fix is one line and a test.
0 blockers, 1 major, 3 minors, 3 nits.

"Mac" is native ARM64 code (clang, `-O2`), on a busy machine. "Emulator" is headless RPCS3 without firmware. No PS3 was used.

## Lanes run again
Single tests only, in the lanes container. No whole lane was run.
- host: `bash tools/host-lane.sh tests/host/{heap,sdl_surface,sdl_files,sdl_audio,files,nx_framebuffer}_test.c tests/host/xlat_{cheap,cheapbig,clib,cthreads}` - `10 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/{heap,sdl_surface}_test.c tests/big-endian/xlat_{cheapbig,cheap,cthreads}` - `5 passed, 0 failed`
- ps3-emulator: `PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh tests/ps3-emulator/{heap_budget,kart_packs_frames}` - `2 passed, 0 failed`
- switch-ps3-emulator: `PS3_TIMEOUT=300 PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/starfall_frames` - `1 passed, 0 failed`
- switch-host: not run. The emulator runs used 300 s, not the default of 60, because other agents kept the machine busy.

## Plan conformance
- Acceptance criteria met / missed: met, but for the part of the fourth on 32 headers (m1). M1 is a case the plan's words on `realloc` allow, but its
  design says that waiting blocks are joined "before any refusal", and here the join comes too late to help.
- Out-of-scope changes: none. The deviations in the report are justified; `realloc(NULL, n)` was a real bug of the base.
- Expected files: only the four lines of `sdl_surface_test` that the plan names changed, the same in both lanes.
- Private words: none in the diff or the new files.
- Owner's checks: open. They do not block the verdict.

## Findings

### [major] M1. `realloc` gives NULL though the block could grow where it is
- Where: `translator/runtime/libc.c:646-660` (`rt_c_realloc`), with `c_resize` at `:526`.
- Failing scenario: `a = malloc(40 MiB)`, `s = malloc(24)`, `free(s)`, `realloc(a, 80 MiB)` gives NULL and `ENOMEM`, on an otherwise empty heap. The same call
  again succeeds. `s` waits behind `a` and counts as in use, so `c_resize` says "must move". `c_alloc` then joins the waiting blocks, finds no second
  place of 80 MiB, and refuses. By now `a` is the last block with 56 MiB above it, but nobody looks again.
  It is not only for large blocks: in a full heap of 64 KiB, 451 to 523 bytes was refused with 560 there. Each of my 6 random runs on the committed code hit it, 2 to 13 times.
  A game that checks the result loses its data or ends; one that does not writes to address 0. No test sees it: `heap_test`'s
  `step` compares a refused `realloc` only with the free blocks, not with the room behind the block itself.
- Suggested fix: when `c_alloc` gives 0, call `c_resize` once more before `ENOMEM`. I tried it in a copy: the scenario fits, my random test has 0 such
  refusals (13 before, same seed), and `heap_test` prints the same. Add the scenario to `heap_test`, and to `step`'s check of a refusal.

### [minor] m1. One `malloc` can read far more than 32 headers with room above the top
- Where: `translator/runtime/libc.c:453-454`; `tests/host/heap_test.c`, `holes`, which has no waiting blocks.
- Failing scenario: 100,000 freed blocks of 40 bytes wait, then `malloc(65536)` reads 300,001 headers, under the lock. The plan's criterion says at most 32,
  "however many free blocks there are"; its design asks for this join. The two disagree.
  One join takes 555 PowerPC instructions. Measured on the Mac, blocks freed in scattered order, for the one `malloc`: 0.6 ms after 10,000 frees, 3.5 ms after 50,000, 160 ms after 200,000,
  790 ms after 1,000,000. A PS3 is slower; how much was not measured. Each free is paid for once, so it is a pause (a level's end), not a steady cost.
- Suggested fix: say it in the criterion and in `docs/translator.md` ("Small blocks wait"). A limit on how many blocks may wait would remove the pause; that can go to the backlog.

### [minor] m2. No test has the heap's end for a `realloc` that grows in place
- Where: `translator/runtime/libc.c:541`; `tests/host/heap_test.c:380-386`.
- Failing scenario: with `+ 16` added to that limit, `heap_test` passes, and `realloc` gives a block one byte past the heap's end. The committed code is right: the last byte fits and one more is NULL.
  The same fault in `malloc` is caught.
- Suggested fix: in `resizes`, grow the last block to `c_heap_end - p - 8` bytes (fits) and to one more (NULL).

### [minor] m3. A growing block often moves because of one small freed block
- Where: `translator/runtime/libc.c:543-552`.
- Failing scenario: 30 MiB, a freed `malloc(24)` behind it, `realloc` to 40 MiB: it copies 30 MiB and the top goes to 70 MiB, though 40 would do. Nothing is lost, and the
  plan allows it ("free, not waiting").
- Suggested fix: join the waiting blocks in `c_resize` too when `n >= C_JOIN_FROM`, as `malloc` does. This does not replace M1's fix, which is also for small sizes.

### [nit] n1. The check word's use of the address is not tested
`translator/runtime/libc.c:239`. Without the address in it, `heap_test` passes. A header copied to another place would then look real. It weakens only the finding of mistakes.

### [nit] n2. A comment in `heap_budget` is too general
`tests/ps3-emulator/heap_budget/source/main.c`, `looking_realloc`: "The system does not get back what realloc frees". The report shows 33,840 KiB free, then 58,416 after the last `realloc`,
so the system does get back the end of the heap. The measured worst moment still holds, because the old block lies below the new one.

### [nit] n3. `realloc` never grows into a free block before it
In my 4 long runs 261 to 311 refusals of about 63,000 each had room only that way. The plan does not ask for it; one line in the docs is enough.

## What I tried
**Random test of my own** (12 heap sizes and mixes from 64 KiB to 90 MiB, up to 15,000 blocks, sizes near 0, powers of two, the heap's size, 2^32, 2^63 and 2^64, runtime-owned blocks,
a different byte pattern in each block, places compared with a model that does not read headers):
4 seeds with the address and undefined-behaviour sanitizers on the Mac, 1 shorter seed on x86-64 with them, and the same seed on big-endian. No overlap, no changed byte, no lost
memory; every refused `malloc` was right (to 16 bytes); every heap was empty at the end. x86-64 and big-endian printed the same counts. Only M1 was found.

**Threads.** 4 real threads, 60,000 random calls each, with the thread sanitizer: no report, contents kept, heap empty at the end. In the code, every public call takes the lock once per step and none takes it twice.

**Cost.** I count 235 instructions for `malloc(24)` + `free` and 259 for the mix (report: 233 and 261; limit 400).

**Faults of my own**, each in a copy, against `heap_test`:

| Fault | Result |
|---|---|
| the search of larger lists starts at the own list | caught |
| `realloc` takes a next block that is too small | caught |
| the next block's flag not cleared on a join | caught |
| the bit of an empty list not cleared | caught |
| a rest of 16 bytes split off | caught |
| no lock in `c_resize`; none in `c_own` | caught, both |
| no guard for huge sizes in `c_resize` | caught |
| a waiting block taken again loses the flag of the block before; or always sets it | caught, both |
| `realloc` copies 8 bytes too few | caught |
| blocks 8 bytes too small | caught |
| waiting blocks of 512 bytes never joined | caught |
| `realloc` keeps rests below 64 bytes | caught |
| the old block of a moved `realloc` not freed | caught |
| the flag of the block before lost on shrinking | caught |
| `ENOMEM` not set by `realloc` | caught |
| the runtime's mark kept on a waiting block | passes `heap_test`, caught by `sdl_surface_test` |
| `realloc` 16 bytes past the heap's end | **not caught** (m2) |
| check word without the address | **not caught** (n1) |
| a release of the runtime's block accepts the program's too | not caught; only a mistake in the runtime would show it |
| first fit for best fit; two list classes merged; a header read at the top | not caught; the results stay correct |

**The RSX's 1 MiB** (`engine/ps3/video.c:16`). Only the 512 KiB of commands are in it. Text, vertices, indices, fragment programs and textures of every app, the largest upload included, go to
`rsxMemalign` memory, which is the RSX's own, and each draw names `GCM_LOCATION_RSX`. The size of the command buffer did not change, so what happens when it is full did not either.
This is read in the code. No picture was seen.

**Memory left.** `heap_budget` with its report on: 208,944 KiB free after `video_init`, 101,424 after an arena with an 8 MiB image, 33,840 at the worst moment of a 24 MiB file.
I did not measure Starfall's own least free memory; the plan review has 92.7 MiB. On a real PS3 all of this is unknown.

**`files.c`.** Only the call of `c_own` changed. A file that does not fit stops with its size, as the docs say (`sdl_files_test`).

## Still open
- The complete `checks.sh` run with `main` merged in, by the coordinator's decision. It does not block.
- 10 of the 11 `switch-ps3-emulator` programs were not run by me; the report has 3 with the new allocator.
- The owner's checks, and a real PS3.
