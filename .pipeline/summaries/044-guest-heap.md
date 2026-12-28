---
status: done
base_sha: 6cfcbdf
rounds: 2 of 3
---
# 044: A guest heap for larger games

**Goal:** a translated game can load, free and load again without the heap running out while most of it is free.

## What changed
- **The heap is 96 MiB**, 32 before, and one block can be larger than 16 MiB. 27 surfaces of 1280x720 fit; 7 did before.
- **Freed neighbours are joined.** After those surfaces are freed, one block of 90 MiB fits. Small freed blocks, up to 512 bytes, wait in lists of their own size
  and are taken again from there; when 512 wait, they are all joined.
- **`realloc`** stays in place when there is room behind the block. `realloc(NULL, n)` gives `n` bytes; it gave 16 whatever was asked.
- **Mistakes are named:** a second `free`, a `free` inside a block or a damaged header stops with `bad free`, `bad realloc` or `heap damaged`.
- **The RSX host buffer** in `engine/ps3/video.c` is 1 MiB, 128 before. Only its 512 KiB of commands were ever used, and that memory now holds the heap. All apps share it.
- Tests: `heap_test` (host, big-endian), the program `cheapbig` (host, big-endian) and `heap_budget` (ps3-emulator).
- Docs: `docs/translator.md`, with "Memory on the PS3 (044)".

## Decisions
- If a real PS3 refuses the 1 MiB buffer: 4, then 16 MiB, and the heap stays at 96.
- The heap has one size in every lane, so a program behaves the same everywhere.
- Above 512 waiting blocks a small `malloc` with its `free` costs about 4 times as much. Without that limit, joining very many blocks at once was a visible pause.

## Deferred (backlog, "From 044")
- Reading files at their real size; a PS3; the limit of 512.

## Lanes and results
- `tools/checks.sh 044-guest-heap`, complete, ended ALL CHECKS PASSED in 43 minutes: host 55 passed, switch-host 13, big-endian 40, ps3-emulator 13,
  switch-ps3-emulator 11, 0 failed.
- PowerPC instructions: `malloc(24)` with its `free` 243 (129 before), a random small mix 271 (168 before); the plan's limit is 400.
- `heap_budget`: 33 MiB free at the worst moment, while a file of 24 MiB is read, in RPCS3 without firmware.
- The review's random tests, with sanitizers, threads and both byte orders, found no overlap, no lost memory and no damaged list.
- Not tested: a real PS3, and anything on a screen.

## Owner's checks and results
Open at the close, as in 042. The packages are made with 045's `tools/package.sh`.
1. `starfall.pkg` in RPCS3 with the firmware: starts, looks and plays as before:
2. `kart.pkg` in RPCS3: 4 players, one full race, no missing or flickering parts: one player, one full race: "works good" (2026-12-28, 01.05, RPCS3). Four players: open.
3. Both on a real PS3, when one is at hand: they start, and the start takes no visibly longer. If not, look in the log for `out of memory for guest memory`
   (make `RT_HEAP_SIZE` smaller), or `out of memory for the RSX host buffer` or `rsxInit failed` (4, then 16 MiB):
4. `hello.pkg` and `sprites.pkg` in RPCS3: one look each, they draw as before:

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
