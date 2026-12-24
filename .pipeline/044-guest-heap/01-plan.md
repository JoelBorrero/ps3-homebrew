---
status: draft
ticket: 044
base_sha: 66555165bf43cfbecb5312ff765228111e960d6a
lanes: host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator
round: 1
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
| Free with a 1 MiB RSX buffer and a 96 MiB heap | 97, in one block | measured, emulator, with the prototype |

So the RSX buffer, not the heap, takes most of the memory. `rsxInit` accepts any multiple of 1 MiB (its header says so), and
every buffer the engine and the apps make is in the RSX's own memory. Without that change a heap of about 48 MiB is the most
that leaves room for the host. 96 MiB leaves the host about as much again: it keeps a second copy of each texture and
whole files, up to 64 MiB each.
With the 1 MiB buffer `triangle_frames` and `kart_frames`, and with the 96 MiB heap and the prototype too `sdlsurface_frames`, printed
their expected output in the emulator. The other PS3 programs were not run that way.

**The allocator** (a prototype of the design below against today's, both with 32 MiB)

| Measured | Today | Prototype |
|---|---|---|
| Surfaces of 1280x720 that fit | 7 | 9 |
| Then all freed: one of 1920x1080 | refused | fits |
| One block of 16 MiB + 1 byte | refused | fits |
| 1,000,000 random calls (16 bytes to 1.7 MB), most bytes live | 6 MiB; refused at 8 | 16 MiB; refused at 18 |
| PowerPC instructions, `malloc(24)` + `free` | 129 | 294 |
| The same, 16 to 255 bytes at random, 256 live | 168 | 827 |

The extra cost is at most about 660 instructions a pair. 1,000 pairs a frame would be about 0.7 million instructions: some
0.2 to 0.4 ms on a PS3 (estimate).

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
- [ ] `RT_HEAP_SIZE` is 96 MiB and `HOST_BUFFER_SIZE` 1 MiB. In the PS3 emulator, after `video_init` and an arena of a 96 MiB heap and
      an 8 MiB image, the host can still allocate 64 MiB in one block.
- [ ] On a fresh heap, 27 surfaces of 1280x720 fit. After freeing them all, one block of 90 MiB fits.
- [ ] Freeing every block, in any order, leaves `c_heap_top` at `c_heap_lo`: everything joined.
- [ ] `malloc` returns NULL with `ENOMEM` only if no free block, nor the space above the top, holds the request.
- [ ] `realloc` stays in place when it shrinks (the rest is freed), or when the next block is free and large enough, or when it is the
      last block and there is room. Otherwise it copies. When refused, the old block is untouched.
- [ ] A second `free`, also after the block was joined to a neighbour, a `free` inside a block, and the guest's `free` or `realloc` of a
      runtime block stop with today's `bad free` and `bad realloc`. A damaged header, link or size
      stops when it is next read: with `heap damaged`, or with `bad free` when it is the freed block's own header.
- [ ] `malloc(24)` + `free` takes at most 400 PowerPC instructions, and the random mix above at most 1,000.
- [ ] The new program `cheapbig` stops on the base commit and passes on x86-64 and big-endian, equal to QEMU's output.
- [ ] No committed expected output changes except the lines listed under "Tests".

## Design
- **Blocks.** An 8-byte header in guest memory just before each block, as newlib has: the size (a multiple of 16) with three flags
  (in use, the block before is in use, the runtime's own), and a check word made from the address and the first word. Blocks stay
  16-byte aligned; the smallest takes 32 bytes and holds 24. The first header fits in the 64 reserved bytes. Everything goes through
  the little-endian helpers. The host table `c_heap_cls` goes away (it would be 6 MiB).
- **Free blocks** hold the links of a two-way list and, in their last 8 bytes, their size, so that the block after finds them.
- **Lists.** One per size below 1 KiB, then 8 per power of two, with a bitmap. First the request's own list (the best of the first 32),
  then the next non-empty one, then the rest of its own list, then the space above the top. A remainder of 32 bytes or more is split off.
- **Free** clears the check word, joins both neighbours, and lowers the top if the block was the last.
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
- `tests/host/sdl_{surface,files,audio}_test.c` and the expected files, as below.
- `docs/translator.md` (every place that says 32 MiB, "Memory allocation", the surface limits, the 213 MiB line), `docs/rpcs3.md` if a
  number there changes.

## Tests
- **`heap_test`**: fixed-seed `malloc`, `calloc`, `realloc` and `free` against a model (a list of address, size and fill byte). After each call: aligned,
  inside the heap, contents kept, zeroed for `calloc`. Every 1,000 calls: walk the heap from bottom to top; blocks touch, no two
  free ones are neighbours, live ones equal the model's, and the lists hold exactly the free ones. A refusal is right only if the walk finds no
  room. At the end free all in three orders. A small heap end makes refusals common. Then the stops, each in a child process, and the exact
  fits: a request equal to a free block, 16 bytes less, 16 more; the last bytes of the heap. The whole test under 5 s.
- **`cheapbig`**: loads and frees "levels": 7 blocks of 3,686,400 bytes, then 3 of 8,294,400, then one of 20 MiB, and a random mix with 10 MiB
  live. It prints checksums, never an address.
- **Lines that change**, because they state today's limits: in `sdl_surface_test`, "8 surfaces of 1280x720", "4 surfaces of 1920x1080",
  "a surface over 16 MiB" and "7 surfaces of 1280x720, 3 of 1920x1080 and one of 2048x2048 fit". They become the new limits.
- **Lines that stay**: the five `out of guest heap` stops of `sdl_files_test` (and audio's) first take the heap with one large block. The other
  checks there that use a size class (`c_block(a) == 4`) or `c_heap_cls` ask the new helpers instead. None is removed.
- **Faults to plant** (each must fail a test): no join with the block before; none with the block after; top not lowered; the "before is in use" flag not
  set again on reuse; remainder not freed; the rest of the own list not searched; header not cleared on joining; a link not checked; an
  overlap of 16 bytes at the heap's end; `realloc` copying the new size; a big-endian write of the size; no lock in `free`.

## Steps
1. `HOST_BUFFER_SIZE` to 1 MiB and `heap_budget`. Run both emulator lanes. If a program fails, stop and report: the heap is then 48 MiB.
2. `heap_test` and `cheapbig` against today's allocator: see them fail for the right reason.
3. The allocator at 32 MiB, then the three existing tests. Then `RT_HEAP_SIZE` to 96 MiB.
4. Faults, instruction counts, docs, all lanes.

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
3. Both on a real PS3, when one is at hand: they start (enough memory) and the start takes no visibly longer.
