---
status: approved
ticket: 044
base_sha: 66555165bf43cfbecb5312ff765228111e960d6a
lanes: host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator
round: 2
---
# 044: A guest heap for larger games

## Goal
A translated game can load, free and load again without the heap running out while most of it is free. The heap grows from
32 to 96 MiB, joins freed neighbours, and holds single blocks above 16 MiB.

## Evidence
"Measured" ran on 2026-12-24 with scratch code. "Emulator" is headless RPCS3 without firmware. No PS3 was used.

**Memory of a PS3 program**

| What | MiB | How known |
|---|---|---|
| Total for a program | 209 | measured, emulator |
| Free at the start of `sdlsurface` (its own code is about 5) | 202 | measured, emulator |
| The RSX host buffer (`engine/ps3/video.c`) | 128 | measured; only its 512 KiB command buffer is used (read in the code) |
| Free after `video_init` | 73 | measured, emulator |
| Guest arena today: image and stack 7.5, heap 32 | 39.5 | measured |
| Free at the end of `sdlsurface` today, for the host's copies of textures, files and sound | 32 | measured, emulator |
| The same with a 1 MiB RSX buffer and a 96 MiB heap | 97, in one block | measured, emulator, with the prototype |
| Least free in Starfall, read at every frame, same changes | 92.7 | measured by the review, emulator |
| Least free while a file of 16 or 24 MiB is read, same changes | 51 | measured by the review, emulator |
| The same for a file of 32 to 56 MiB | 3.3 | measured by the review, emulator |
| A file of 64 MiB | does not load | measured by the review, emulator |

All totals are RPCS3's. Its built-in libraries take no memory from the program, and how much the system's own take on a PS3 is unknown.
A file is read into a block that doubles, so its old and new block exist together: that is the worst moment.

So the RSX buffer, not the heap, takes most of the memory. `rsxInit` accepts any multiple of 1 MiB (its header says so), and
every buffer the engine and the apps make is in the RSX's own memory. Without that change a heap of about 48 MiB is the most
that leaves room for the host. 96 MiB leaves the host about as much again: it keeps a second copy of each texture and
whole files.
With the 1 MiB buffer nine programs of the `ps3-emulator` lane passed (every one that draws or saves files). With the
96 MiB heap and the prototype too, `sdlsurface_frames` and `starfall_frames` printed their expected output. Starfall needed 104 s (169 s on the
base) on a busy Mac: under the lane's limit it timed out, on the base as well. The other Switch programs were not run to an end.

**The allocator** (a prototype of the design below against today's, both with 32 MiB)

| Measured | Today | Prototype |
|---|---|---|
| Surfaces of 1280x720 that fit | 7 | 9 |
| Then all freed: one of 1920x1080 | refused | fits |
| One block of 16 MiB + 1 byte | refused | fits |
| 1,000,000 random calls (16 bytes to 1.7 MB), most bytes live | 6 MiB; refused at 8 | 16 MiB; refused at 18 |
| PowerPC instructions, `malloc(24)` + `free` | 129 | 294 |
| The same, 16 to 255 bytes at random, 256 live | 168 | 827 |

With waiting lists for small blocks (see "Design") the review measured 280 and 305 instead of 294 and 827. For 1,000 pairs a frame
that is about 0.15 million instructions more than today, under 0.1 ms on a PS3 (estimate). It is a lower bound: cache misses are left out.

**Guest addresses.** The first block keeps its address; later ones move. With the prototype, `xlat_cheap`, `xlat_clib`,
`xlat_cthreads`, `files_test`, `nx_framebuffer_test` and `sdl_view_test` print the same (x86-64 rules, run on ARM64). No expected
output holds a heap address. What changes is in three tests that look inside the allocator or pin its limits: see "Tests".

**A full heap on the Switch.** Read in devkitPro's libraries: libnx gives newlib all the memory the system leaves, `sbrk` fails with
`ENOMEM` at its end, and `malloc` returns NULL. Our `malloc` family does the same already.

## Decision for the owner
None needed to start. The RSX buffer change also touches the kart racer and the other PSL1GHT apps (they share `video.c`), so it
is checked in both emulator lanes, and by the owner.

## Non-goals
- `memalign`, `malloc_usable_size` and other calls that are not on the wrapper list.
- A heap whose size depends on the machine: the same program must behave the same in every lane.
- Fewer host copies of textures or files. SDL wrappers that return NULL when the heap is full: they still stop, by name.
- Per-thread caches, or giving heap memory back to the host.

## Acceptance criteria (testable)
- [ ] `RT_HEAP_SIZE` is 96 MiB and `HOST_BUFFER_SIZE` 1 MiB. In the PS3 emulator, after `video_init`, an arena of a 96 MiB heap and
      an 8 MiB image, 16 MiB of other host blocks and 8 thread stacks, `romfs.h` loads a file of 24 MiB. The least free memory is reported.
- [ ] On a fresh heap, 27 surfaces of 1280x720 fit. After freeing them all, one block of 90 MiB fits.
- [ ] Freeing every block, in any order, and joining the waiting blocks leaves `c_heap_top` at `c_heap_lo`: everything joined.
- [ ] `malloc` returns NULL with `ENOMEM` only if no free block, nor the space above the top, holds the request.
      While there is room above the top, one `malloc` that joins no waiting blocks reads at most 32 headers, however many free blocks there are. One call
      joins at most 512 waiting blocks, and reads at most 11 headers for each (round 2, m1).
- [ ] `realloc` stays in place when it shrinks (the rest is freed), or when the next block is free, not waiting, and large enough, or when it is the
      last block and there is room. Otherwise it copies. When refused, the old block is untouched, and there was no room behind it either,
      waiting blocks joined (round 2, M1). A request of 64 KiB or more joins them first (m3).
- [ ] A second `free`, also after the block was joined to a neighbour, a `free` inside a block, and the guest's `free` or `realloc` of a
      runtime block stop with today's `bad free` and `bad realloc`. A damaged header, link or size
      stops when it is next read: with `heap damaged`, or with `bad free` when it is the freed block's own header.
- [ ] The two messages keep their start and say what else can cause them: "(not a block, freed already, or the bytes before it were
      overwritten)". `heap damaged` no longer blames only a freed block.
- [ ] Every read or write of a header, a list or the top happens under the lock, each public call leaves it open, and one `free` takes it once.
- [ ] `malloc(24)` + `free`, and the random mix above, take at most 400 PowerPC instructions each. The report gives the command and numbers.
- [ ] The new program `cheapbig` stops on the base commit and passes on x86-64 and big-endian, equal to QEMU's output.
- [ ] No committed expected output changes except the lines listed under "Tests".

## Design
- **Blocks.** An 8-byte header in guest memory just before each block, as newlib has: the size (a multiple of 16) with four flags
  (in use, the block before is in use, the runtime's own, waiting), and a check word made from the address and the first word. Blocks stay
  16-byte aligned; the smallest takes 32 bytes and holds 24. The first header fits in the 64 reserved bytes. Everything goes through
  the little-endian helpers. The host table `c_heap_cls` goes away (it would be 6 MiB).
- **Free blocks** hold the links of a two-way list and, in their last 8 bytes, their size, so that the block after finds them.
- **Lists.** One per size below 1 KiB, then 8 per power of two, with a bitmap. First the request's own list (the best of the first 32),
  then the next non-empty one, then the space above the top, and only then the rest of its own list. A remainder of 32 bytes or more is split off.
- **Waiting blocks.** A freed block of at most 512 bytes, header included, is not joined at once. It is marked in its header, still counts as in use
  for its neighbours, and waits on a list of its own size, where the next `malloc` of that size takes it. All are joined before a
  request of 64 KiB or more, before any refusal, and when 512 wait (round 2, m1).
- **Free** of any other block clears the check word, joins both neighbours, and lowers the top if the block was the last.
- **Checks.** Every header, link and size read back is checked before use, and no address from guest memory is followed unchecked.
- **Threads.** One lock around each whole operation, as today; `realloc` copies outside it. The check and the release of a `free` are one
  locked step, so that two threads freeing one block always stop.

## Files in scope
- `translator/runtime/libc.c`: the allocator, `realloc`, `RT_HEAP_SIZE`, `c_block` and `c_release` without a class.
- `translator/runtime/{nx,pthread}.c`: their calls to `c_release`. `sdl.c` and `files.c`: comments only, if any.
- `translator/runtime/guest.h`: the comment that says 32 MiB.
- `engine/ps3/video.c`: `HOST_BUFFER_SIZE`.
- `tests/host/heap_test.c` and `tests/big-endian/heap_test.c`, new, with one expected output. `tests/translator/libsrc/cheapbig.c`, new,
  its line in `regenerate.sh` and the files that makes.
- `tests/ps3-emulator/heap_budget/`, new: the first criterion.
- `tests/host/sdl_{surface,files,audio}_test.c` and `sdl_surface_test`'s two expected files, as below.
- `docs/translator.md`: every place that says 32 MiB, 34 MiB for the arena or about 120 threads, "Memory allocation" (powers of two), the surface
  limits, the largest block of 16 MiB for files, and the 213 MiB line. It says which numbers are RPCS3's, and that files up to 24 MiB have room to
  spare, 32 MiB and more use nearly all of it, and 64 MiB does not load on a PS3. `docs/rpcs3.md` if a number there changes.

## Tests
- **`heap_test`**: fixed-seed `malloc`, `calloc`, `realloc` and `free` against a model (a list of address, size and fill byte). After each call: aligned,
  inside the heap, contents kept, zeroed for `calloc`. Every 1,000 calls: walk the heap from bottom to top; blocks touch, no two
  free ones are neighbours, live ones equal the model's, and the lists hold exactly the free and the waiting ones.
  The walk builds each size from single bytes, so a wrong byte order cannot agree with itself. A refusal is right only if the walk finds no
  room. At the end free all in three orders. A small heap end makes refusals common. Then the stops, each in a child process, and the exact
  fits: a request equal to a free block, 16 bytes less, 16 more; the last bytes of the heap.
  The lock, under `RT_THREADS`, is a counter in this test (`libc.c` has an `#ifndef` around its macros): 1 inside, 0 after each call.
  5,000 holes of 1,030 bytes between live blocks, then `malloc(1100)`: the headers read are counted. Limits come from `RT_HEAP_SIZE` where they can.
  The whole test under 5 s.
- **`cheapbig`**: loads and frees "levels": 7 blocks of 3,686,400 bytes, then 3 of 8,294,400, then one of 20 MiB, and a random mix with 10 MiB
  live. It checks each `malloc` and prints which level did not fit, so the base fails on its output. It prints checksums, never an address.
- **Lines that change**, because they state today's limits: in `sdl_surface_test`, "8 surfaces of 1280x720", "4 surfaces of 1920x1080",
  "a surface over 16 MiB" and "7 surfaces of 1280x720, 3 of 1920x1080 and one of 2048x2048 fit". They become the new
  ones, exact on both sides: 27 of 1280x720 fit and the 28th stops, 12 of 1920x1080 fit and the 13th stops, a surface over 16 MiB fits, and one
  just too large for the heap stops, each with its byte count.
- **Lines that stay**: the five `out of guest heap` stops of `sdl_files_test` (and audio's) first take the heap with one large block. The other
  checks look at the header instead of a size class or `c_heap_cls`: `blocks` and `is_block_free` in `sdl_files_test`, and the callback's buffer in
  `sdl_audio_test`. `used_block` keeps its point: the block held bytes other than 0, and the 0 after the file is written. `SDL_malloc(1 << 25)` becomes a
  size above the heap. `open_without_heap` in `sdl_audio_test` takes the heap with `malloc`. None is removed.
- **Faults to plant** (each must fail a test): no join with the block before; none with the block after; top not lowered; the "before is in use" flag not
  set again on reuse; remainder not freed; the rest of the own list not searched; header not cleared on joining; a link not checked; an
  overlap of 16 bytes at the heap's end; `realloc` copying the new size; a big-endian write of the size (big-endian lane); no lock in `free`; check and
  release of a `free` in two locked steps; the rest of the own list searched before the top; no join before a refusal; none before a large
  request; the waiting mark not checked.

## Steps
1. `HOST_BUFFER_SIZE` to 1 MiB and `heap_budget`. Run `switch-ps3-emulator` alone, under the lock, on the base and then with 1 MiB; and
   `ps3-emulator` with 1 MiB. If 1 MiB fails, try 4, then 16 MiB, with the heap still at 96. The heap changes only if memory runs out. A timeout on a
   quiet machine is a stop, never a longer limit.
2. `heap_test` and `cheapbig` against today's allocator: see them fail for the right reason.
3. The allocator at 32 MiB, then the three existing tests. Then `RT_HEAP_SIZE` to 96 MiB.
4. `switch-ps3-emulator` again with the allocator at 96 MiB. Faults, instruction counts, docs, all lanes.

## Edge cases
- Sizes 0, 1, 24, 25, the heap's size and above, `UINT64_MAX` (no overflow when the header is added). `calloc` overflow as today.
- `realloc(NULL, n)` and `realloc(p, 0)` as today. `qsort` and thread stacks take and give back blocks from any thread.
- `malloc`'s bytes are not zero after reuse, as today: a program that reads them sees other values than before.
- A program that wrote past its block into today's unused power-of-two rest now hits a header, and stops at a later call. On a
  Switch it damages newlib's heap in the same way.
- The arena (96 MiB, image, stack) stays under the 192 MiB limit up to an image of about 94 MiB; on a PS3 `calloc` fails first, with its message.
- The start clears 64 MiB more: some tens of ms on a PS3 (estimate).

## Lanes and checks
- host: `bash tools/host-lane.sh`: 0 failed
- switch-host: `HOST_TIMEOUT=60 HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`: 0 failed
- big-endian: `bash tools/big-endian-lane.sh`: 0 failed
- ps3-emulator: `bash tools/ps3-emulator-lane.sh`: 0 failed
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`: 0 failed

## Checks for the owner
Headless RPCS3 draws nothing, so it cannot show a problem with the smaller RSX buffer.
1. `starfall.pkg` in RPCS3 with the firmware: starts, looks and plays as before.
2. `kart.pkg` in RPCS3 with the firmware: 4 players, one full race, no missing or flickering parts.
3. Both on a real PS3, when one is at hand: they start, and the start takes no visibly longer. If one does not start, look in the log for
   `out of memory for guest memory` (the heap is too large: make `RT_HEAP_SIZE` smaller) or `out of memory for the RSX host buffer` or `rsxInit failed`
   (the system wants another RSX buffer: 4, then 16 MiB).
4. `hello.pkg` and `sprites.pkg` in RPCS3 with the firmware: one look each, they draw as before.
