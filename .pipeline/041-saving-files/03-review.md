---
verdict: APPROVE
round: 1
---
# Code review

No blocker or major. The store and the file layer held under everything tried. Three minors: one newlib rule that differs and
is not documented, and two checks the tests do not make although the code is right.

## Lanes run again
All by `PRIVATE_WORDS=<word list> bash .pipeline/041-saving-files/checks.sh` in the lanes container: `ALL CHECKS PASSED`. It wrote
nothing in the repo (`git status --ignored` is the same before and after).
- host: `bash tools/host-lane.sh` - 52 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` - 37 passed, 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 12 passed, 0 failed
- ps3-emulator: `xlat_cthreads`, `xlat_cthreads_lse`, `saves_disk` - 3 passed, 0 failed
- switch-ps3-emulator: its 10 tests in three groups - 3, 4 and 3 passed, 0 failed
- `sdlsave_frames` twice in RPCS3 on one folder: the second run finds the first one's five files

## What was tried besides
- **Files against a real C library.** Random sequences of `fopen` (15 modes), `fread`, `fgets`, `fgetc`, `getc`, `fputs`, `fputc`, `putc`,
  `fwrite`, `fprintf`, `fseek`, `ftell`, `rewind`, `fflush`, `clearerr`, `remove`, `fclose` and SDL's streams, through `saves.h` with a
  `rename` that never replaces, compared after each call (result, bytes, position, flags) and on the disk. 450,000 calls against
  macOS's C library and 240,000 against glibc, all with the address and undefined-behaviour sanitizers. The one difference that is
  not the reference's own is minor 1. The harness put a seek between reads and writes, as C asks, and left out sizes below 2 for
  `fgets`.
- **The store.** 70,000 random saves and removals on four names, about half of them stopped or failing at a random call, one after another
  without repair, with both kinds of `rename`: every read gave the whole old file or the whole new one, and other files stayed.
- **Sanitizers** on `files_test` and `saves_test`: clean, the expected output.
- **44 planted mistakes**, one at a time, against `saves_test`, `files_test` and `sdl_files_test`. 33 are caught, among them the flags
  in the host's byte order, on the big-endian CPU. Of the other 11, 7 change nothing a program can reach, or leave a file that the
  next save deletes. The other four are minors 2 and 3.
- **Starfall** with bad score files, frame 60 of the title: an empty file, text, `-5`, zero bytes and bytes 0xff all show the picture of
  a score of 0; `500` with, without and with a `\r\n` line end the same picture; 5,000 nines the one of 2147483647. With a file in the save
  folder's place upstream's warning is printed, every frame hash is the usual one, and the game ends with 0.
- **The normal PS3 build** of `sdlsave` in RPCS3, three runs (new, again, and a file named `save` in the way): the TTY lines are what
  the docs and the report say, and each failed save is named.

Not tried: a real PS3, a full disk, Starfall's second start in RPCS3 (only on the host).

## Plan conformance
- Acceptance criteria met / missed: all met. "The rules are newlib's" has the exception of minor 1.
- Out-of-scope changes: none. `processes.h` and `tests/ps3-emulator/saves_disk` are explained in the report and fit the plan.
- No new third-party file. No game assets. Claims about RPCS3 were repeated here; the docs promise nothing about a real PS3's disk.
- Owner's checks: an empty owner result keeps the ticket In review. It does not block the verdict.

## Findings
### [minor] `fprintf` hides an earlier error that newlib reports
- Where: `translator/runtime/libc.c:1340` (`c_printf_file`); `docs/translator.md:2387`
- Failing scenario: a file open with `a`; `fgets` fails and sets the error flag; then `fprintf(f, "%d\n", 7)`. newlib's
  `_vfprintf_r` tests flag 0x40 at its end and gives -1, although the text was written (seen in the lanes' `libc.a`; macOS's C library
  does the same). Here it gives 2. The likely case is a program that checks only its last `fprintf` after an earlier failed write or
  `fflush`: on a Switch it sees the error, here not until `fclose`, or never if that one works. Neither the docs nor the
  deviations say so.
- Suggested fix: after the write, give `C_EOF` when the file's error flag is set, with one line in `files_test`. Or list it as a
  deviation.

### [minor] No test sees a save whose `fflush`, `fsync` or `fclose` result is ignored
- Where: `tests/host/saves_test.c:281` (`right`); the code is `saves_write` in `apps/sdlrender/source/saves.h`
- Failing scenario: change `return SAVES_FCLOSE(f) == 0 && ok ? 0 : -1;` to ignore `SAVES_FCLOSE`, or drop the check of
  `SAVES_FFLUSH` or `SAVES_FSYNC`: `saves_test` still passes. `test_fflush`, `test_fsync` and `test_fclose` fail after the bytes are whole
  on the disk, so a result of 0 with the new file looks right. On a full disk that mistake would replace a good save with a cut one and
  report success. The docs say "each result checked"; today that is true but not tested.
- Suggested fix: when one of the calls that write `x.ps3new` fails, also expect -1 and the old file.

### [minor] No test sees a failed save that is not tried again
- Where: `tests/host/files_test.c:500`; the code is `c_file_flush` in `translator/runtime/files.c`
- Failing scenario: set `f->changed = 0` also when the save fails: `files_test` still passes, because it writes `er` before the
  `fclose`. With that mistake `fflush` gives -1, `fclose` then gives 0, and nothing was saved. The docs promise that the next `fflush`
  or `fclose` tries again.
- Suggested fix: after the failed `fflush`, call `fflush` or `fclose` with no write between, and check what is saved.

### [nit] A folder can hide a file that is only there as `x.ps3old`
- Where: `apps/sdlrender/source/saves.h:81` (`saves_folders`)
- Failing scenario: a save of `slot` is stopped between its two renames, so only `slot.ps3old` is left. The program then saves `slot/1`:
  it works and makes the folder `slot`. From then on `slot` reads as missing and cannot be saved (reproduced). Without the stop the save of
  `slot/1` fails, as it should. It takes a program that uses one name as a file and as a folder.
- Suggested fix: do not make a folder whose name with `.ps3old` is a file; or leave it.

### [nit] The test program relies on the order in which arguments are evaluated
- Where: `tests/switch/sdlsave/source/main.c:133`, and the other `printf` calls with two calls on one file
- Failing scenario: `printf(", at %d, close %d\n", (int)SDL_RWtell(rw), SDL_RWclose(rw))`: C does not fix the order. A compiler that
  closes first makes the program stop on a closed stream. The pinned devkitA64 goes left to right, so it works today.
- Suggested fix: one call per statement, when the file is next touched.
