---
status: awaiting-owner
round: 1
---
# Implementation report

Translated Switch programs save files and read them back after a restart, with `fopen` and its family and with SDL's streams.
Starfall keeps its high score with upstream's own code. Everything automatic passes. Only the owner's check on the screen is open.

## Done (map to acceptance criteria)
- [x] **`recomp.py`.** The 12 new names are replaced with `--nx-map` only; `fwrite`, `fputs`, `fputc`, `fprintf` and `fflush` take a
      file too, and `fflush(NULL)` saves every changed file. The docs hold `--lib-list`'s output. `checks.sh` builds `err_lib.c` and
      checks that a `--map` program's `fopen` still stops the translation.
- [x] **newlib's rules**, read in the disassembly of the lanes' `libc.a`, are in `docs/translator.md`, "Files (041)", with the
      deviations. `files_test` checks each one.
- [x] **`stdout` and `stderr` through `__getreent`** print. Every other pointer, `stdin` and a closed `FILE` stop with 023's message.
      A closed `FILE`'s block rests until 64 more were closed; a pointer kept longer could name a new file.
- [x] **SDL's streams** open and create these files in all modes. `fopen` reads `romfs:/` while it is mounted; it took few lines, so
      it is in.
- [x] **`apps/sdlrender/source/saves.h`** is the store. `saves_test` runs everything twice, with the host's `rename` and with one
      that gives `EEXIST`: every call of a save and of a removal is stopped once, fails once, and fails with all after it. The same
      file runs in RPCS3, on its disk, as `tests/ps3-emulator/saves_disk`.
- [x] **`files_test`** passes on x86-64 and big-endian with one expected file, against values worked out by hand from the
      rules, with each stop in a child process and a host whose saves fail.
- [x] **`sdlsave`** runs in `xlat_sdlsave` and `sdlsave_frames` with identical expected files. The switch-host test runs a second
      process on the same folder and compares. `checks.sh` runs the PS3 build twice in RPCS3 on one folder: the second run finds the
      five files the first one saved, two of them saved by the program's end.
- [x] **Starfall.** The patch has no hunk for `src/highscore.c`, and `checks.sh` compares the built copy with upstream's.
      `starfall.pkg` builds. `xlat_starfall_boss.expected` gained two lines: `highscore.dat: 35 30 30 0a, 500`, and frame 60 of a second
      process, which differs from the same frame without a file only in rows 276 to 317. `xlat_starfall.expected` and
      `starfall_frames.expected` are unchanged.
      The picture, looked at once: white pixel letters on black with scattered stars. From the top: STARFALL, HIGH SCORE, 500, PRESS START,
      DPAD MOVE, CROSS FIRE. The 500 is centred under its label. Without a file there is a 0 in its place.
- [x] **The normal PS3 build** prints the save folder once and each failed save. The lanes run
      the test build only, so the normal build of `sdlsave` was run by hand in RPCS3, three times:
      with a file in the save folder's place, `sdlrender: scores.txt was not saved (26 bytes)`, `fclose` gave -1 and the program went on to its next file;
      then a first and a second run, which saved and found the five files. Each printed `sdlrender: saves in /app_home/save` once.
- [x] **Expected outputs** are unchanged but for the ones the plan names; `checks.sh` compares them.
- [x] **Docs**: `docs/translator.md`, `docs/sdlrender.md`, `docs/starfall.md`, `ports/starfall/README.md`.

### Planted mistakes
On a scratch copy, one at a time. Each made its test fail:

| Mistake | Test |
|---|---|
| a leftover `x.ps3old` is not removed | `saves_test` |
| `remove()` leaves `x.ps3old` | `saves_test` |
| append writes at the position | `files_test` |
| no save at the program's end | `files_test` |
| no folder check in a save | `saves_test` |
| `x.ps3old` deleted before the new file is in place | `saves_test` |
| a read ignores `x.ps3old` | `saves_test` |
| a failed rename is not undone | `saves_test` |
| a stop with an error saves too | `files_test` |
| the `FILE`'s flags in the host's byte order | `files_test`, big-endian |

Two of them, the folder check and the undone rename, were **missed** at first. `saves_test` now also checks that a save to a
folder's name leaves the files beside it alone, and that after one failure the old file has its own name again.

## Deviations from plan (and why)
- `tests/switch-host/xlat_sdlsave/processes.h` is an extra header: the temporary folder and the child processes, shared by
  `xlat_sdlsave` and `xlat_starfall_boss`. It is inside a folder the plan lists.
- `tests/ps3-emulator/saves_disk` is the "small `tests/ps3-emulator` test" the plan allows, so `checks.sh` runs 3 tests of that lane,
  not 2.
- `checks.sh` also builds `sdlsave`'s own package.
- `fread`, `fwrite` and SDL give the documented deviations of the plan. Two small ones were added to the docs: `SDL_RWwrite` with a size
  of 0 to a file open for reading gives 0, as 039 has it (SDL gives the count), and `errno` is not set.

## Lanes run
In the lanes container with 5 processors, all by `PRIVATE_WORDS=<word list> bash .pipeline/041-saving-files/checks.sh`, on the
final code: `ALL CHECKS PASSED`, in about 25 minutes. After it only the text of this report changed.
- host: `bash tools/host-lane.sh` - 52 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` - 37 passed, 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 12 passed, 0 failed
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` with `xlat_cthreads`, `xlat_cthreads_lse` and `saves_disk` - 3 passed, 0 failed
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`, its 10 tests in three groups -
  3, 3 and 4 passed, 0 failed

## Known gaps / doubts
- **Not run on a real PS3.** `rename`, `mkdir`, `stat` and `fsync` were only checked in RPCS3. The store does not count on `rename`
  replacing a file, but a power cut is neither tested nor promised.
- The other tests of the `ps3-emulator` lane (the engine's and the samples') were not run: the plan names the `xlat_*` ones, and
  nothing they use changed.
- The normal build's line about a failed save can land in the middle of a line the program is printing.
- Starfall's second start was checked on the host, not in RPCS3. There `sdlsave` stands for it, through the same hooks.
- Upstream writes its warning about a failed save to `stderr`; no test makes Starfall's save fail.
- A program that calls `fflush` after every line writes the whole file each time, which may be slow on a PS3.
- `.gitignore` names `apps/sdlrender/romfs/`, not `apps/sdlrender/save/`. The docs say to build outside the repo, but whoever runs the
  `.self` from inside `apps/sdlrender` would see its saves in `git status`. The file is not in scope; one line would do.
- `docs/plan.md` does not have decision D28 yet: the main session refreshes it at close.

## Owner's checklist and results
1. With 040's check, later: get a new high score in Starfall, quit, start it again: the title shows it.
   Result:
   Log or screenshot:
