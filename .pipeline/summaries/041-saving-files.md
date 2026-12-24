---
status: done
base_sha: 1819d76
rounds: 1 of 3
---
# 041: Saving files

**Goal:** translated Switch programs save files and read them back after a restart, with the C library's `fopen` family and with
SDL's streams. Starfall keeps its high score with upstream's own code.

## What changed
- `recomp.py`: `fopen`, `fclose`, `fread`, `fgets`, `fgetc`, `getc`, `putc`, `fseek`, `ftell`, `rewind`, `remove` and `__getreent`, for
  libnx programs; `fwrite`, `fputs`, `fputc`, `fprintf` and `fflush` take files too.
- `translator/runtime/files.c`, new: the open files, whole in memory, shared by `FILE` and `SDL_RWops`; saved at `fclose`, `fflush` and
  the program's end.
- `apps/sdlrender/source/saves.h`, new: the folder `save` next to the program, with a save that can be stopped at any point.
- `ports/starfall/starfall.patch` no longer touches `src/highscore.c`.
- Tests: `files_test` (host and big-endian), `saves_test` (host, and in RPCS3 as `saves_disk`), the program `sdlsave` with
  `xlat_sdlsave` and `sdlsave_frames`; `xlat_starfall_boss` starts the game a second time.
- Docs: `docs/translator.md`, "Files (041)"; `docs/sdlrender.md`, "Saved files"; `docs/starfall.md`.

## Decisions
- D28: saved files live in `save`, next to the PS3 program.
- RPCS3's `rename` does not replace a file, so a save moves the old file away first and never deletes it before the new one is in place.

## Deferred (backlog, "From 041")
- `mkdir`, `stat`, `rename`, `fscanf` and others; the save-data utility; a folder and a file of the same name.

## Lanes and results
- checks.sh printed ALL CHECKS PASSED for the implementer and for the reviewer. On the final code, after the review's fixes, it
  passed but for one test: with the machine very busy, `xlat_starfall_boss` was stopped at the lane's 10 s limit (it takes 4.5 s
  alone, 24 s with all processors taken). The whole switch-host lane, run again at that limit on the same code, passed. So: host
  52 passed, big-endian 37, switch-host 12, ps3-emulator 3, switch-ps3-emulator 10, 0 failed. `sdlsave` started twice in RPCS3
  finds its files.
- The reviewer ran 690,000 random file calls against two C libraries and 70,000 random saves and removals, about half of them stopped or
  failing: one difference in `fprintf`, fixed. Four planted mistakes that the tests missed are caught now.
- Not tested: a real PS3, a power cut, a full disk, and Starfall's second start in RPCS3 (it was checked on x86-64).

## Owner's checks and results
- Passed, 2026-12-23, in RPCS3 on the owner's Mac: get a new high score in Starfall, quit, start it again: the title shows it.

## Plan doc update
The online doc gets this ticket's row, D28 and the "Where we are" changes right after the merge.
