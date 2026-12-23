---
ticket: 041
verdict: PLAN_CHANGES
round: 1
---
# Plan review: 041 Saving files

Checked against the repo at the draft-plan commit, and the disassembly of newlib, libnx and SDL2 in the lanes' toolchain.
Two experiments. A small PSL1GHT program ran file calls in RPCS3, twice on the same `.self`. The boss test was timed: 26 s
to generate, 2.5 s to run. No PS3 was used, so nothing here says what a real one does.

What RPCS3 gave (errno in brackets):

| Call | Result |
|---|---|
| `rename` onto an existing file | -1 (`EEXIST`), both files unchanged |
| `rename` of a folder with a file in it to a free name | 0 |
| `remove` of a folder | -1 (`EISDIR`) |
| `mkdir` of an existing folder; with a missing parent | -1 (`EEXIST`); -1 (`ENOENT`) |
| `fopen` for writing on a folder; below a file | NULL (`EISDIR`); NULL (`ENOTDIR`) |
| `fsync` | 0 |
| `fopen` of a 256-byte file name | RPCS3 ends the program's thread with a fatal error; no error comes back |
| the same `.self` run again | reads the file the first run wrote |

The basic design holds: save steps in that order, whole files in memory, saving in `c_exit_status`.

## Findings

### M1 (major): the cut-off tests cannot see the PS3's `rename`
Plan: "A save never damages the old file" and the `saves_test` criterion; `tests/host/saves_test.c` runs on Linux only.

On Linux `rename` replaces the target; in RPCS3 it fails. Scenario: a save is cut off after step 3, leaving a whole `x` and
an old `x.old`. A store that forgets to remove `x.old` first passes every host test, because Linux replaces it. On the PS3
`rename(x, x.old)` then fails, and every later save of that file fails.

Change:
- `saves.h` calls `rename` through a macro the test can replace. `saves_test` runs every cut point twice: with the host's
  `rename`, and with one that fails with `EEXIST` when the target exists.
- Run the same cut points once in RPCS3, inside `sdlsave_frames`' program or a small `tests/ps3-emulator` test.
- Write the rule per state. `x` there: remove `x.old`, then rename. `x` missing and `x.old` there (cut after step 2): skip
  step 2 and leave `x.old` alone until the new `x` is in place.
- Add failures to the cut points: if step 3 fails after step 2, rename `x.old` back and return -1. If only step 4 fails, the
  save succeeded: return 0.

### M2 (major): saving to a folder's name loses every file in that folder
Plan: "Folders in a path are made when a file is saved", and the save's four steps.

Scenario: the program saves `slots/1`, then does `fopen("slots", "w")` and `fclose`. On a Switch the open fails. Here step 2
renames the folder `slots` to `slots.old` (RPCS3 and Linux both allow it) and step 3 puts a file there. `slots/1` can no
longer be read. On the PS3 `slots.old` cannot be removed either, so every later save of `slots` fails too.

Change: the store looks at `x` and `x.old` first, and returns -1 without touching anything if either exists and is not a
regular file. Test it in `saves_test`, and check that the files inside are still there. Use `unlink`, not `remove`, in
`saves.h`: on Linux `remove` also deletes an empty folder, on the PS3 it does not. Document that the program sees the
failure at `fclose`, not at `fopen`, or have the hook report it at the open.

### M3 (major): a removed file can come back
Plan: `rt_host_save_remove(path)`, "Reading takes `x`, or `x.old` when `x` is missing"; the cut points cover a save only.

Scenario: a save is cut off before step 4, so `x` and `x.old` both exist. The program calls `remove("x")` and gets 0. If only
`x` goes, the next `fopen("x", "r")` reads `x.old`: the deleted file is back, in its older version. The same happens if the
removal is cut off after `x`.

Change: removing deletes `x.new`, then `x.old`, then `x`, and gives -1 only if neither `x` nor `x.old` existed or one could
not be deleted. Add its cut points to `saves_test`. Also say what `remove` does to a file that is open: today's text allows
`fopen("x", "w")`, `remove("x")`, `fclose` to save it again. Suggested: stop with a message, as for a second open.

### M4 (major): a long file name ends the program in RPCS3, and `.old` is a name games use
Plan: "255 bytes at most", "Names ending in the store's own `.new` and `.old` are refused with a message that stops".

- The limit is on the joined path, but the suffix is added after it. `fopen` of a 252-byte name passes the check, then the
  store opens a 256-byte name. RPCS3 ended the program there. On Linux it is an error, so every such save fails.
- A game that keeps its own backup as `save.old`, a common name, stops at its first save.
- "Names ending in" does not say whether folders count. With `x.old/a` allowed, `x.old` is a folder and saving `x` fails.

Change: use a suffix no game picks (for example `.ps3new` and `.ps3old`), refuse it in every part of the path, and limit each
part to 255 bytes less the suffix. Test a name at the limit and one over it.

### M5 (major): two acceptance criteria cannot be met as written
1. "Every existing expected output is unchanged, except `xlat_starfall_boss.expected`". But `tests/host/sdl_files_test.c:343`
   and `:344` expect `SDL_RWFromFile: writing files is not supported`, printed at lines 46 and 47 of
   `tests/{host,big-endian}/sdl_files_test.expected`. Those two stops are what this ticket removes. The implementer would
   break the criterion, or keep the stop for some paths. Change: name these two files as the other exception, with the
   lines that change and what replaces them.
2. `xlat_sdlsave` and `sdlsave_frames` have "identical expected files", yet only the host test prints a second process's
   lines. Both lanes compare the whole output, so one of them fails.

For the second one: "the PS3 test cannot start twice" is true of `tools/ps3-emulator-lane.sh`, which calls `rpcs3-run.sh`
once, but not of RPCS3. The probe's second run on the same `.self` read the first run's file (17 s, then 12 s). Reading back
in one run does not show that a restart works on PSL1GHT, which is the ticket's goal. Change:
- The host test compares the second process's lines itself and prints nothing extra when they are right, so the files can be
  the same.
- `checks.sh` builds `sdlsave_frames` in a temporary folder and runs `tools/rpcs3-run.sh` on it twice. The second run must
  show what the first one saved. No change to `tools/` is needed.
- Say that the PS3's test build uses `saves.h` and the disk, not the in-memory default. The plan only speaks of the normal
  build.

### N1 (minor): "never damages the old file" says nothing about a power cut
Plan: "The store writes `x.new` and closes it".

Closing a file does not promise that its bytes are on the disk. If the power goes soon after step 4, `x` may be incomplete
and `x.old` is gone. Change: `fsync` `x.new` after `fflush` and before `fclose`, and check the results of the writes, `fflush`,
`fsync` and `fclose` before step 2. PSL1GHT has `fsync`, and it returns 0 in RPCS3. Word the claim as "when the program is
stopped at any point"; a power cut on a real PS3 is not tested.

### N2 (minor): newlib rules the list leaves out
- Mode `x`: `__sflags` sets `O_EXCL` for it anywhere after the first letter. `fopen("save", "wx")` on an existing file gives
  NULL on a Switch. If `x` is ignored here, the old save is overwritten. Support it (one check) or stop.
- End of file is sticky: `__srefill_r` returns at once while flag 0x20 is set. In `a+` or `r+`, a read at the end, then a
  write, then `fseek` must be right in both flag and data. Starting a write clears 0x20 (`__swsetup_r`). Add it to
  `files_test`.
- Writing right after reading, without `fseek`: newlib drops its read buffer, so the write lands after the buffered bytes, not
  where the program stopped reading. C leaves this undefined. List it as a deviation (the write goes to the position).

### N3 (minor): the path rules are romfs's, not the SD card's
Plan: "The parts are joined by 039's romfs rules".

libnx's `fsdev_fixpath` does not split or normalise: it adds the current folder and passes the text on. Romfs's rules
refuse an empty part, so a program that builds `dir/` + `/save.dat` gets NULL and silently never saves. Whether the
Switch's file service accepts that path cannot be seen in the toolchain. Change: call the rules a **deviation**, and skip empty
parts for save paths instead of failing. Also document that letter case counts here and does not on a Switch's SD card (a
program that writes `Save.dat` and reads `save.dat` finds nothing), and that `sdmc:name` without a slash is the same file.

### N4 (minor): the Starfall title check does not decide by itself
Plan: "equals the hash of the boss game's own title after GAME OVER, or the picture is looked at".

The title at frame 60 of a new process and the one at frame 2880 of a long game come after different numbers of `rand` calls
and at different times, so their hashes will hardly be equal. "Differs from the one without a file" also passes when the
title shows a wrong number. Change: compare the second process's frame 60 with the same frame without a file, and require
that all changed pixels lie in the high score's line. Look at that picture once, describe it in the report and freeze its
hash. The second process needs its own short script, which quits right after that frame. Time is not a problem: the boss
game runs 2.5 s of the lane's 10.

### N5 (minor): results left open
The edge cases name calls without saying what they give, so a test can record any result. Please decide:
- `fclose(NULL)` (newlib: 0), and `fclose(stdout)` and later prints (suggested: stop).
- A write or a seek-then-write that would pass 64 MiB, and no host memory while a file grows. "Over 64 MiB stops" only covers
  reading. A failing write that sets the error flag fits "a failed save is normal"; a stop would lose the other open files.
- `fprintf` to a read-only file: -1, not the number of characters `c_format` counted (`translator/runtime/libc.c`,
  `c_printf_to`).

### N6 (minor): the in-memory default drops saves without a word
`apps/nxhello` and `apps/breakout` build the same runtime and will not define `RT_HOST_SAVES`. A program built that way gets 0
from `fclose` and loses the file at exit. Change: list this in the docs beside the hook, and in `apps/sdlrender` define the
hook in both builds.

### Nits
- `tests/switch-host/*/main.c` build with `-std=c11`, so `mkdtemp`, `fork` and `execv` need `_POSIX_C_SOURCE` or
  `_XOPEN_SOURCE` before `runtime.c` is included, as `romfs_test.c` does. The lanes mount the repo read-only: use a folder
  under `$TMPDIR` or `/tmp`, and remove it.
- `files.c` needs `nx_romfs_mounted`, which `nx.c` defines after `libc.c`. Moving that state into `files.c`, included right
  after `libc.c`, avoids forward declarations.
- 040's `checks.sh` fails if the game calls `fopen`, and counts 50 and 11 tests. Turn the first around; the counts become 52
  and 12.
- A program that calls `fflush` after every log line rewrites the whole file each time. One line in the docs is enough.

## What can be cut
- `sdlsave`'s package from the checks: `starfall.pkg` already covers saving from a package, and the owner checks only Starfall.
- `fopen("romfs:/...")`: neither the goal nor Starfall needs it. Keep it only if it stays a few lines; else defer.
- `getc`, `putc` and `rewind` are one line each: keep them.
- Do not cut the second runs (host and RPCS3) or the cut-off tests: they are what shows the goal is met.

## Checked, no finding
- **Streams today:** for `--nx-map` programs `recomp.py` finds no glibc stream objects, so both addresses are 0 and every
  `FILE` stops. `__getreent` is the right way in, and nothing existing depends on it.
- **glibc programs:** a `LIB_NEWLIB`-style list keeps the new names out of `--map`. An unknown `FILE` can still reach 023's
  message. `err_lib` is a `--map` program and keeps failing on `fopen`.
- **Leaving:** `exit` and a return from `main` both go through `c_exit_status`, before the host's `atexit` handlers, so a save
  there comes before `done` prints or closes the video. Quitting from the XMB only reaches the program as `SDL_QUIT`, so it ends
  the same way. `rt_fatal` calls `exit(3)` directly and saves nothing, as the plan wants; so the save must not go in an
  `atexit` handler.
- **SDL:** `SDL_RWFromFile` calls `fopen(file, mode)`, and the stream functions call `fread`, `fwrite`, `fseeko`, `ftello` and
  `fclose`. One layer for both is right.
- **newlib:** `fgets` with a size below 2 gives NULL and reads nothing. Reading a write-only file and writing a read-only one set
  0x40. The flag values and offsets in the plan are right.
- **Counts:** 52 host, 37 big-endian and 12 switch-host tests are right with the plan's new tests.
