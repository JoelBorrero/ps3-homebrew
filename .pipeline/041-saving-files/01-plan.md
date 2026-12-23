---
status: approved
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
  (**deviation**, documented). `sdmc:name` is too. The parts are joined as 039 joins romfs paths (`sdl_romfs_path`, moved to where both can
  use it), but an empty part is skipped (`dir//save.dat` works): 255 bytes in all at most, `..` never leaves the folder. These rules
  are a **deviation** (libnx passes the text on), and so is letter case, which counts here and not on a Switch's SD card. `romfs:/`
  stays read-only, and now also opens with `fopen` if that takes only a few lines (else backlog). Any other `device:` gives NULL.
  The store's own suffixes are `.ps3new` and `.ps3old`: any part of a path that ends in one stops with a message, and so does a
  part longer than 255 bytes less the suffix (RPCS3 ends the program at a 256-byte name).
- **Folders** in a path are made when a file is saved (**deviation**: on a Switch the open fails without them). If the path, or
  the path with a suffix, is there and is not a regular file, a save gives -1 and touches nothing; the program sees it at `fclose`,
  not at `fopen` (**deviation**).
- **A file is whole in host memory while open**, as in 039, up to 64 MiB. A write goes to memory; the host hook saves the whole
  file at `fclose`, `fflush` and at the program's end (`exit`, a return from `main`), if it changed or was created or cut by its
  open. One layer in the runtime serves both `FILE` and `SDL_RWops` files. A second open of a file that is open for writing, or
  opening one for writing while it is open, or `remove` of an open file, stops with a message.
- **Stopping the program at any point of a save leaves the whole old file or the whole new one** (a power cut on a real PS3 is not
  tested, and not promised). `x.new` and `x.old` stand for the two suffixed names. RPCS3's `rename` never replaces a file (`EEXIST`):
  1. remove `x.new` if there; write it, `fflush`, `fsync`, `fclose`, each result checked;
  2. if `x` is there: remove `x.old` if there, then rename `x` to `x.old`. If `x` is missing, leave `x.old` alone;
  3. rename `x.new` to `x`. If that fails after 2 moved `x`, rename `x.old` back and return -1;
  4. remove `x.old` if there. If only this fails, the save succeeded.
  Reading takes `x`, or `x.old` when `x` is missing; `x.new` is never read. `remove` deletes `x.new`, then `x.old`, then `x`, and gives -1
  only if neither `x` nor `x.old` was there or one could not be deleted. `unlink`, never `remove`, in the store.
- **A failed save is normal** (full disk, read-only place): the hook gives -1, `fclose` and `fflush` give EOF and set the error flag,
  SDL's close gives -1, and the program goes on. An unreadable file or one over 64 MiB stops, as in 039. A write that would pass 64 MiB, or finds no host
  memory, writes nothing, gives the error value and sets the error flag.
- **Host hook**, one define, `RT_HOST_SAVES`: `rt_host_save_load(path, &data, &size)` with `rt_sdl_host_file`'s results,
  `rt_host_save_store(path, data, size)` (0 or -1) and `rt_host_save_remove(path)` (0 or -1). The defaults keep files in host
  memory until the program ends, so programs without a disk behave the same in every lane; `apps/nxhello` and `apps/breakout` use
  them, which the docs say (their programs save nothing). `apps/sdlrender` defines the hook in both its builds, normal and test.

## Acceptance criteria (testable)
- [ ] `recomp.py`, for `--nx-map` only: `fopen`, `fclose`, `fread`, `fgets`, `fgetc`, `getc`, `putc`, `fseek`, `ftell`, `rewind`, `remove`,
      `__getreent`; and `fwrite`, `fputs`, `fputc`, `fprintf`, `fflush` take a file as well. `fflush(NULL)` saves every changed file.
      `--lib-list` and the docs agree. A `--map` program that calls `fopen` still fails to translate, as `err_lib` tests.
- [ ] The rules are newlib's, read from its disassembly in the lanes' toolchain and documented: modes `r w a` with `+` and `b`;
      append writes always go to the end; `fgets` with sizes 0, 1 and long lines; `fread`'s item count and the end-of-file flag; `fseek`
      past the end, then a write (the gap is zeros), and before the start (-1); `fseek` clears the end-of-file flag; reading a
      write-only file and writing a read-only one give the error value and set the error flag (`fprintf` -1). Mode `x` with `w`: NULL if the file is there. End of file
      is sticky until a seek, a write or `clearerr`. A write right after a read lands at the position (**deviation**: newlib drops
      its buffer). `fgets` with a size below 2 gives NULL and reads nothing. `fclose(NULL)` gives 0; `fclose` of `stdout` or `stderr` stops.
- [ ] `stdout` and `stderr` through `__getreent` print as they do for glibc programs. Any other `FILE` pointer, a closed one
      included, stops with 023's message.
- [ ] `SDL_RWFromFile` opens and creates such files in all modes; `SDL_RWwrite`, `SDL_RWseek`, `SDL_RWsize` and `SDL_RWclose` follow SDL's
      rules for them. `fopen("romfs:/...", "r")` reads a romfs file while it is mounted; writing modes give NULL.
- [ ] `apps/sdlrender/source/saves.h`, plain C beside `romfs.h`, is the store. `tests/host/saves_test.c` tests it in a folder of its
      own: save, replace, remove, folders made, an empty file, a folder where the file should be (its files stay), a name at the length
      limit and one over, and every point where a save or a `remove` can be cut off or fail: the next read gives the whole old file or
      the whole new one (after a `remove` that finished, none), and the next save works. All of it runs twice: with the host's `rename`
      and with one that fails with `EEXIST` when the target is there (a macro in `saves.h` the test replaces). The cut points
      also run once in RPCS3, in `sdlsave_frames`' host side or a small `tests/ps3-emulator` test (then its lane counts one more).
- [ ] Unit test `files_test` on x86-64 and big-endian, same expected file: the rules above against values worked out by hand, each
      stop with its message in a child process, and a store that fails.
- [ ] New program `tests/switch/sdlsave`, SDL2 and stdio, written for this project, run by `tests/switch-host/xlat_sdlsave` and
      `tests/switch-ps3-emulator/sdlsave_frames` with identical expected files. The switch-host test then runs a second process on the same folder and
      compares what it reads with what the first saved, printing nothing more when it is right. `checks.sh` builds `sdlsave_frames`
      in a temporary folder and runs `tools/rpcs3-run.sh` on it twice: the second run must show what the first one saved.
- [ ] Starfall: the patch no longer touches `src/highscore.c`; `starfall.pkg` builds. `xlat_starfall_boss` also prints the bytes of
      `highscore.dat` at the end, and then runs a second process, with a short script of its own, on the same folder: frame 60 of the title
      differs from the same frame without a file only inside the high score's line, and its hash is printed. The picture is looked at
      once and described in the report. `xlat_starfall.expected` and `starfall_frames.expected` do not change.
- [ ] The normal PS3 build prints once, on the TTY, the folder it saves in, and each failed save.
- [ ] Every existing expected output is unchanged, except `xlat_starfall_boss.expected`, which only gains lines, and lines 46 and 47 of
      `tests/{host,big-endian}/sdl_files_test.expected`: the two "writing files" stops this ticket removes. Their cases become the new
      behaviour's (a write mode opens), in both files alike.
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
- The save at the program's end goes in `c_exit_status`, never in an `atexit` handler: `rt_fatal` must not save.
- `nx_romfs_mounted` may move into `files.c`, included right after `libc.c`. Test mains need `_XOPEN_SOURCE` for processes and folders,
  and make their folder under `$TMPDIR` or `/tmp` and remove it.
- PSL1GHT's `rename`, `mkdir` and `remove`: check their results and `errno` in RPCS3; a real PS3 may differ, so the store must
  not count on `rename` replacing a file.

## Lanes and checks
`PRIVATE_WORDS=<word list> bash .pipeline/041-saving-files/checks.sh` in the lanes container ends with `ALL CHECKS PASSED`:
- host: `bash tools/host-lane.sh` - 52 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` - 37 passed, 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 12 passed, 0 failed
- ps3-emulator: its two `xlat_*` tests - 2 passed, 0 failed
- switch-ps3-emulator: all 10 - 0 failed
- the package of `apps/starfall`, the second RPCS3 run of `sdlsave_frames`, the privacy scan, the scope check, unchanged expected files
Independent parts run side by side within 5 processors.

## Checks for the owner
1. With 040's check, later: get a new high score in Starfall, quit, start it again: the title shows it.
