---
verdict: PLAN_CHANGES
round: 1
---
# 044: plan review

The two main ideas are right: the RSX buffer is far too large, and joining neighbours fixes the reported problem. The plan needs changes
in the order of the search, in what is tested with threads, and in what happens if a real PS3 disagrees.
0 blockers, 4 majors, 9 minors, 3 nits.

"Measured on a Mac" is native ARM64 code, `-O2`, with the planner's prototype. "Emulator" is headless RPCS3 without firmware. No PS3 was used.

## Checked and found right
- **1 MiB for the RSX.** PSL1GHT's `rsx/rsx.h` (`rsxInit`) asks for a 1 MiB aligned buffer of a multiple of 1 MiB, and the 512 KiB of commands fit.
  Nothing else uses it: every surface, texture, vertex and index buffer in `apps/` and `engine/` has `GCM_LOCATION_RSX`, and none maps main memory.
- **The PS3 apps the planner did not run**, with the 1 MiB buffer: `hello_frames`, `sprites_frames`, `basics3d_frames`, `split_frames`, `input_frames`,
  `kart_packs_frames` and `saves_disk` pass in the emulator. This shows set-up and command flow, not a picture.
- **Existing outputs.** With the prototype and 96 MiB, 25 host tests that the planner did not name print the same (measured on a Mac), among them
  `picture_test`, `sdl_audioblocks_test`, `sdl_wrappers_test`, `xlat_cstr`, `xlat_cfbench` and `xlat_cthreads_lse`. `sdl_audio_test` does too, once its two looks inside the
  allocator are changed. `romfs_test` and `saves_test` fail on a Mac in the same way with and without the prototype, so they say nothing yet.
- **Headers in guest memory.** One byte past a block, a changed check word, a changed link, back link or end size, and a second free after a join all
  stop the prototype (7 cases, one process each).
- **Capacity.** 27 surfaces of 1280x720 and 12 of 1920x1080 fit in 96 MiB.

## Majors

### M1. A search can walk the whole list on every `malloc`
"Lists", bullet 3 of the design: "then the rest of its own list, then the space above the top".
From 1 KiB up, a list holds 8 different sizes or more, so a block in the right list can be too small. When no larger list has a block, each `malloc` reads every header
of its own list before it takes the free space above the top, under the heap's lock.
Failing scenario, measured on a Mac: blocks of 1,030 bytes freed between live ones, then 1,000 calls of `malloc(1100)`:

| Free holes | Today | Prototype | Prototype, order below |
|---|---|---|---|
| 5,000 | 0.01 ms | 84 to 98 ms | 0.3 ms |
| 40,000 | 0.1 ms | 3,900 to 4,200 ms | 0.5 ms |

At 40,000 holes that is about 4 ms for one `malloc`, a quarter of a frame, on a CPU much faster than a PS3's. The random mix of the plan has at most about 1,200 live blocks, so it cannot show this.
**Change:** the order becomes: the best of the first 32 of its own list, the next non-empty list, the space above the top, and only then the rest of its own list.
`malloc` still refuses only when nothing fits. The planner's mix (4 to 30 MiB live) ends with the same heap top in both orders, and `model.c` passes.
Add this scenario to `heap_test` with a count of the headers read (not a time): at most 32 while there is room above the top.

### M2. The lock is tested by nothing
"Faults to plant": "no lock in `free`"; criterion 6; "Threads" in the design.
`heap_test` as described has one thread. Failing scenario: with the lock taken out of the prototype's `c_release`, `xlat_cthreads` still passed 10 of 10 runs on a Mac.
So the planted fault passes, and so would a real one. "Two threads freeing one block always stop" has no test either, and a test that waits for a race is not deterministic.
**Change:** check the rule, not the race. Under `RT_THREADS`, `heap_test` defines the lock as a counter (0 or 1). Every function that reads or writes a header, a list or the top asserts that it is 1,
and every public call must leave it at 0. For the double free, assert that one `free` takes the lock exactly once: check and release cannot then be split.
Say how the test gets in (for example an `#ifndef` around `C_LOCK`).

### M3. The memory criterion does not measure the worst moment
Criterion 1; "Memory of a PS3 program"; "whole files, up to 64 MiB each".
The 97 MiB were read at the end of `sdlsurface`, which opens no file, starts no thread and has no sound. Starfall, with the full change, never has less than 92.7 MiB free (emulator, read at every frame). The worst case is a large file:
- `apps/sdlrender/source/romfs.h` reads a file into a block that doubles by `realloc`. When the block must move, the old and the new one exist together: 32 + 64 MiB for a file just over 32 MiB.
  One free block of 64 MiB does not show that such a file loads. After it, the program's copy goes to the guest heap.
- Each thread takes 256 KiB of host stack besides its 256 KiB of guest heap (`thread_ps3.c`, `RT_TH_STACK`).
- `audioInit` fails without the firmware (`docs/rpcs3.md`, "Limits"), so no headless run counts the memory of the sound port.

Measured in the emulator: `video_init` with 1 MiB, an arena of 105 MiB, then `romfs.h`'s steps for files of 8 to 64 MiB, one at a time. 99 MiB were free before.

| File | Result | Least free memory on the way |
|---|---|---|
| 16 and 24 MiB | loads | 51 MiB |
| 32 to 56 MiB | loads | 3.3 MiB |
| 64 MiB | **does not load** | 3.3 MiB |

In the same run `malloc(64 MiB)` works, so criterion 1 passes while a 64 MiB file stops the game. From 32 MiB on, a system that takes 4 MiB more than RPCS3's could fail too.
Today only about 33 MiB are free, so 96 MiB is still better than now, and I found no reason to lower it.
**Change:** `heap_budget` repeats `romfs.h`'s steps for a file of 24 MiB with 16 MiB of other host blocks and 8 thread stacks taken, and prints ok or not. Report the least free memory, not the last.
Write in the docs that files up to 24 MiB have room to spare, that 32 MiB and more use nearly all of it, and that 64 MiB does not load on a PS3. Reading a file at its real size, without doubling, removes the peak: a line for the backlog, not for this ticket.

### M4. Nothing is planned for a real PS3 that disagrees, and the fallback is undefined
Step 1: "If a program fails, stop and report: the heap is then 48 MiB"; "Checks for the owner" 3.
- All totals are RPCS3's own: 209 MiB here, 213 in `docs/translator.md`. Its built-in libraries (HLE) are not loaded into the program's memory. How much the system's own take on a PS3 is unknown.
- A failure in the null renderer says little about the size, and the likely real failure appears only after the merge, on the owner's PS3.
- 48 MiB and 128 MiB are the only alternative. With 48 MiB, criteria 1, 2 and 8 and the new test lines (27 surfaces, 90 MiB) are all wrong.
- The two changes are separate risks: a problem with the RSX buffer does not need a smaller heap.

**Change:** if 1 MiB fails, try 4 MiB, then 16 MiB, with the heap still at 96: that costs at most 15 MiB. Change the heap only if memory runs out. `heap_test` and `cheapbig` take their limits
from `RT_HEAP_SIZE` where they can. Say in the docs which numbers are RPCS3's. In owner check 3, name the messages to look for (`out of memory for guest memory`, `out of memory for the RSX host buffer`) and what each one changes.

## Minors

- **m1. The tests that change are not all listed.** Besides size classes and `c_heap_cls`: `tests/host/sdl_files_test.c:561` (`used_block` expects a freed block of 16 bytes to be the next one given; it fails in the
  planner's own log, `t_sdl_files_test_96.diff`), `:608` (`SDL_malloc(1 << 25)` must give NULL, and now fits), and `sdl_audio_test.c:1311-1312` (sets the top and `c_free_head`). Change: name them, and what replaces each.
  For `:561` keep the point of the check: the bytes were not 0 before, and the 0 after the file is written. For `:608` use a size above the heap.
- **m2. The four lines of `sdl_surface_test`.** Changing them is honest: they state the size of today's heap. It would weaken the test if only the text changed or a limit became loose. Change: keep both sides exact: 27 fit and the 28th stops, 12 of
  1920x1080 fit and the 13th stops, each with its byte count. "A surface over 16 MiB: stops" becomes "fits", with a new stop for one just too large for the heap. Both `.expected` files stay equal.
- **m3. Header bytes.** "A big-endian write of the size" is found only if the test reads the header's bytes itself. If it uses the allocator's helpers, a wrong order agrees with itself. Change: `heap_test`'s walk builds the size from
  single bytes; say that the fault is planted in the big-endian lane.
- **m4. The cost of small blocks.** Confirmed in QEMU: 294 and 827 PowerPC instructions, against 129 and 168 today. Reading the header with `memcpy` and `G_LE32` in place of four byte loads gains nothing.
  What does help: a freed block of at most 512 bytes is not joined at once. It waits, marked in its header, on a list of its own size, and the next `malloc` of that size takes it. All waiting blocks are joined before a request of 64 KiB or more,
  and before any refusal. I tried it (about 45 lines): 305 instructions instead of 827 for the random small mix and 280 instead of 294 for `malloc(24)` + `free`. 32 ns an operation instead of 108 on a Mac. `model.c` passes, 30 MiB live still fits, and the top is up to 13% higher or lower.
  A second `free` of a waiting block still finds the mark. Change: add it, or say why not; it is not needed for correctness. With it, criterion 3 reads "after the waiting blocks are joined", criterion 7 can be 400 for both, and
  the faults to plant include "no join before a refusal" and "the mark not checked".
- **m5. The instruction limits have no check.** 400 and 1,000 are measured by hand once. Change: say in the plan that the report gives the command and numbers. Take "0.2 to 0.4 ms" as a lower bound: it leaves out cache misses,
  and each pair now touches the neighbours' and list neighbours' headers. No thread build was measured; there the new `free` takes the lock once instead of twice.
- **m6. The Switch programs.** The planner's run of `starfall_frames`, even "as today", ended in a timeout (`log/starfall_frames`), and the plan does not say so. I ran it with a limit of 500 s, only to compare, on a busy Mac:
  the base ends in 169 s, and the full change (1 MiB, 96 MiB, prototype) in 104 s, both with the expected output. So the change does not break it. Under the lane's 60 s it timed out here, as did `sdlfiles_frames`, `sdlaudio_frames`, `sdlsave_frames` and `sdlview_frames`:
  the load was 9 or more each time, and for those four there is no longer run and no run of the base. `sdlcolours`, `sdlinput`, `sdlrender`, `nxhello` and `breakout` were not run to an end.
  Change: say so in the evidence. In step 1, run `switch-ps3-emulator` alone, under the lock, on the base and then with the 1 MiB buffer; run it again with the new allocator at 96 MiB. A timeout on a quiet machine is a stop, never a longer limit.
- **m7. A misleading message.** A program that writes one byte past a block may stop with `bad free` of a pointer that is right (seen with the prototype: 24 characters and their NUL in `malloc(24)`, the next block freed first). Someone who ports a game would look for a double free.
  Change: keep the start of the message and add "(not a block, freed already, or the bytes before it were overwritten)", and the same for `bad realloc`.
- **m8. The docs list is short.** `docs/translator.md` also has: blocks of a power of two and one list per size (653), an arena of about 34 MiB (755), about 120 threads (1203), the largest surface and "never split or joined" (1759 to 1763), and "the largest block is
  16 MiB" (2209). `tests/host/sdl_files_test.c:570` has the old rule in a comment.
- **m9. `cheapbig` on the base commit.** "Stops" must be a clean result. Change: it checks each `malloc` and prints which level did not fit, so the base fails on output and not on a write to address 0.

## Nits

- `heap damaged (a freed block was written)` is no longer the only cause: a live block's end can be the culprit. Change the words in brackets.
- The comment `/* 32 MiB */` next to `RT_HEAP_SIZE`, and `C_CLASSES`, `C_FREE`, `C_OWNED`, go with the old allocator.
- Owner check 1 and 2 use Starfall and the kart racer. `hello` and `sprites` share `video.c` too; one look at each is enough.

## Guest addresses
Every block but the first moves. No committed expected output holds one, and all outputs compared so far are the same. The bytes of a reused block differ from today's, as the plan says.

## Can be cut
Nothing needs its own ticket: the heap does not fit without the RSX change, and that is one line. If the ticket grows too large, `realloc` in place when the next block is free can wait.
Keep shrinking and growing at the top.
