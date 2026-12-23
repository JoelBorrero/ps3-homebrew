---
status: draft
ticket: 041
base_sha: 1819d76
lanes: host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator
round: 1
---
# 041: Saving files

## Goal
Translated Switch programs save files and read them back after a restart, with the C library's `fopen` family and with SDL's
streams. Starfall keeps its high score with upstream's own code.

## Non-goals
- The PS3's save-data utility (icons, the XMB's save list), several users, cloud saves.
- `mkdir`, `stat`, `chdir`, `opendir`, `rename`, `fscanf`, `fileno`, `ungetc`, `setvbuf`, `freopen`, `tmpfile`, `errno`, `stdin`:
  translation still stops with the function's name, as today (`stdin` stops when used).
- Files of the glibc test programs (`--map`): the new names work with `--nx-map` only, as `rand` does.

## What a probe found (devkitA64's newlib, `-O2`)
- Upstream's `highscore.c` calls `fopen`, `fgets`, `fclose`, `fprintf`, `strtol`, and for `stderr` `__getreent`, whose block holds
  `stdin`, `stdout` and `stderr` at offsets 8, 16 and 24. Nothing else is missing.
- `feof`, `ferror` and `clearerr` are inline: they read `_flags`, 16 bits at offset 16 of the `FILE`: 0x20 is end of file, 0x40 error.
  `clearerr` writes them. So the flags live in guest memory, little-endian, and the runtime reads and writes them there.
- `getc`, `putc`, `getchar`, `rewind` and `ungetc` are calls.

## Design
- **Where (D28).** Everything a program saves goes to a folder `save` next to the PS3 program, so inside the package's `USRDIR`.
  Deleting the game from the XMB deletes it.
- **Paths.** `name`, `/name` and `sdmc:/name` are the same file: the Switch's current folder counts as the SD card's root
  (**deviation**, documented). The parts are joined by 039's romfs rules (`sdl_romfs_path`, moved to where both can use it): 255 bytes
  at most, `..` never leaves the folder. `romfs:/` stays read-only, and now also opens with `fopen`. Any other `device:` gives NULL.
  Names ending in the store's own `.new` and `.old` are refused with a message that stops.
- **Folders** in a path are made when a file is saved (**deviation**: on a Switch the open fails without them).
- **A file is whole in host memory while open**, as in 039, up to 64 MiB. A write goes to memory; the host hook saves the whole
  file at `fclose`, `fflush` and at the program's end (`exit`, a return from `main`), if it changed or was created or cut by its
  open. One layer in the runtime serves both `FILE` and `SDL_RWops` files. A second open of a file that is open for writing, or
  opening one for writing while it is open, stops with a message.
- **A save never damages the old file.** The store writes `x.new` and closes it, renames `x` to `x.old`, renames `x.new` to `x` and
  removes `x.old`. Reading takes `x`, or `x.old` when `x` is missing; `x.new` is never read. A leftover `x.old` or `x.new` is removed
  first where the PS3's rename needs it (it may refuse to replace), and never while it is the only good copy.
- **A failed save is normal** (full disk, read-only place): the hook gives -1, `fclose` and `fflush` give EOF and set the error flag,
  SDL's close gives -1, and the program goes on. An unreadable file or one over 64 MiB stops, as in 039.
- **Host hook**, one define, `RT_HOST_SAVES`: `rt_host_save_load(path, &data, &size)` with `rt_sdl_host_file`'s results,
  `rt_host_save_store(path, data, size)` (0 or -1) and `rt_host_save_remove(path)` (0 or -1). The defaults keep files in host
  memory until the program ends, so programs without a disk behave the same in every lane.

## Acceptance criteria (testable)
- [ ] `recomp.py`, for `--nx-map` only: `fopen`, `fclose`, `fread`, `fgets`, `fgetc`, `getc`, `putc`, `fseek`, `ftell`, `rewind`, `remove`,
      `__getreent`; and `fwrite`, `fputs`, `fputc`, `fprintf`, `fflush` take a file as well. `fflush(NULL)` saves every changed file.
      `--lib-list` and the docs agree. A `--map` program that calls `fopen` still fails to translate, as `err_lib` tests.
- [ ] The rules are newlib's, read from its disassembly in the lanes' toolchain and documented: modes `r w a` with `+` and `b`;
      append writes always go to the end; `fgets` with sizes 0, 1 and long lines; `fread`'s item count and the end-of-file flag; `fseek`
      past the end, then a write (the gap is zeros), and before the start (-1); `fseek` clears the end-of-file flag; reading a
      write-only file and writing a read-only one give the error value and set the error flag.
- [ ] `stdout` and `stderr` through `__getreent` print as they do for glibc programs. Any other `FILE` pointer, a closed one
      included, stops with 023's message.
- [ ] `SDL_RWFromFile` opens and creates such files in all modes; `SDL_RWwrite`, `SDL_RWseek`, `SDL_RWsize` and `SDL_RWclose` follow SDL's
      rules for them. `fopen("romfs:/...", "r")` reads a romfs file while it is mounted; writing modes give NULL.
- [ ] `apps/sdlrender/source/saves.h`, plain C beside `romfs.h`, is the store. `tests/host/saves_test.c` tests it in a folder of its
      own: save, replace, remove, folders made, an empty file, and every point where a save can be cut off (each prefix of the steps
      above, made by hand): the next read gives the whole old file or the whole new one, and the next save works.
- [ ] Unit test `files_test` on x86-64 and big-endian, same expected file: the rules above against values worked out by hand, each
      stop with its message in a child process, and a store that fails.
- [ ] New program `tests/switch/sdlsave`, SDL2 and stdio, written for this project, run by `tests/switch-host/xlat_sdlsave` and
      `tests/switch-ps3-emulator/sdlsave_frames` with identical expected files. It runs `main`'s work twice through a restart: the
      PS3 test cannot start twice, so the program reads back in one run, after closing everything, and prints the bytes; the
      switch-host test also runs a second process on the same folder, which prints what the first one saved.
- [ ] Starfall: the patch no longer touches `src/highscore.c`; `starfall.pkg` builds. `xlat_starfall_boss` also prints the bytes of
      `highscore.dat` at the end, and then runs a second process on the same folder whose title screen shows that high score (its
      frame hash differs from the one without a file, and equals the hash of the boss game's own title after GAME OVER, or the
      picture is looked at and described). `xlat_starfall.expected` and `starfall_frames.expected` do not change.
- [ ] The normal PS3 build prints once, on the TTY, the folder it saves in, and each failed save.
- [ ] Every existing expected output is unchanged, except `xlat_starfall_boss.expected`, which only gains lines.
- [ ] Docs: `docs/translator.md` (a section "Files (041)", the changed lines of 023 and 039), `docs/sdlrender.md`, `docs/starfall.md`,
      `ports/starfall/README.md`.

## Files in scope
- `translator/recomp.py`, `translator/runtime/{guest.h,runtime.c,libc.c,nx.c,sdl.c}`, new `translator/runtime/files.c`
- `apps/sdlrender/{Makefile,source/main.c,source/guest.c,source/saves.h}`
- `ports/starfall/{starfall.patch,README.md}`, `tests/switch-host/xlat_starfall_boss*`, `tests/switch-host/xlat_starfall/main.c`
- tests: `tests/host/{saves_test,files_test}.*`, `tests/big-endian/files_test.*`, `tests/switch/sdlsave/`,
  `tests/switch-host/xlat_sdlsave*`, `tests/switch-ps3-emulator/sdlsave_frames*`; existing SDL unit tests where a stop became a result
- docs above; `.pipeline/041-saving-files/checks.sh` (from 040's: `git show 1819d76^2~1:.pipeline/040-starfall/checks.sh`)

## Steps
1. Read newlib's and SDL's rules in the disassembly; write them down in the docs first.
2. The shared file layer with `files_test`; `saves.h` with `saves_test`. Check in RPCS3 whether `rename` replaces a file.
3. `recomp.py`, then SDL's streams on the same layer, then `sdlsave` in both lanes.
4. Starfall's patch and the boss test; the package; docs; `checks.sh`.

## Edge cases
- Byte order: the guest's `FILE` and reent blocks are little-endian; file bytes are never swapped.
- The sound callback runs inside common SDL calls: a save must not depend on it, nor change the virtual clock.
- `fclose(stdout)`, `fclose(NULL)`, a double `fclose`; `fprintf` with an empty result; `fwrite` of 0 items.
- A file opened for writing and never closed is saved at the program's end, but not after a stop with an error.
- The lanes' folders start empty and are temporary: no test reads what an earlier run left, and nothing is written in the repo.
- PSL1GHT's `rename`, `mkdir` and `remove`: check their results and `errno` in RPCS3; a real PS3 may differ, so the store must
  not count on `rename` replacing a file.

## Lanes and checks
`PRIVATE_WORDS=<word list> bash .pipeline/041-saving-files/checks.sh` in the lanes container ends with `ALL CHECKS PASSED`:
- host: `bash tools/host-lane.sh` - 52 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` - 37 passed, 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 12 passed, 0 failed
- ps3-emulator: its two `xlat_*` tests - 2 passed, 0 failed
- switch-ps3-emulator: all 10 - 0 failed
- the packages of `apps/starfall` and `sdlsave`, the privacy scan, the scope check, unchanged expected files
Independent parts run side by side within 5 processors.

## Checks for the owner
1. With 040's check, later: get a new high score in Starfall, quit, start it again: the title shows it.
