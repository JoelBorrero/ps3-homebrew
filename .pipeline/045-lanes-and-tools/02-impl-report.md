---
status: awaiting-owner
round: 2
---
# Implementation report

`tools/package.sh <program>` is now the way to make a package for the owner. It gives a version higher than every one before, builds in an
empty folder, reads the package back, and only then writes the row and the packages. No real number was raised: every row says 01.00.

## Round 2: the fixes of `04-triage.md`
Each case fails when its fix is undone on a copy of `package.sh`; that was run for every row. `T` is `tests/tools/package_test.sh`.

| Finding | Change | Case in `T` |
|---|---|---|
| M1 | of `xlat_cthreads` only `Makefile` and `source` are copied | `old_build_folder`: an old `build/`, then the normal and the report build |
| m1 | the table of each folder in `git worktree list --porcelain` counts. A missing folder is skipped only when git calls it prunable | `other_worktrees`: a row not committed; a folder that is gone, and the same one locked; a bad row |
| m2 | git's own variables are unset, but not `GIT_CONFIG...`, with which 046's container allows `/src`. It stops unless git's top folder is the repo | `another_repo`: `GIT_DIR` and `GIT_WORK_TREE`; a copy without `.git` inside another repo |
| m3 | commit and changes are read again after the build | `changed_meanwhile`: a new file; a new commit |
| m4 | `make` tells its flags and the title with all settings, and again without each one. If they are equal, that setting does nothing, and it stops | `arguments`: a misspelt name, a value without effect, one of two settings |
| m5 | settings lost in `docker run` | `with_docker`: a stand-in that runs the command the container would run |
| m5 | the row written first; packages not taken back | `a_rename_fails` |
| m5 | the SHA-256 of another file; `.gnpdrm.pkg` a copy | every case that makes a package compares with the sums that the build wrote |
| m5 | new files do not count as changes | `twice_then_an_old_package` |
| m5 | no signal traps | `stopped_between_the_renames`: a `TERM` there must not leave packages without their row |
| m6 | `TEST_JOBS` is read | none: it is the name of the variable |
| nits | four docs name the script; the test says how long it takes; the clean-up removes a container only by docker's own id, and the part folder only when the script made it; the volumes are read-only | `with_docker` checks the volumes and `--network none` |

- `SDLRENDER_PROGRAM=...` given to another program still fails, at the title or the APPID.
- The other two signal traps (exit codes 130 and 143) have no case: without them bash ends and cleans up all the same.
- `checks.sh` has 046's form. `ticket_before` compares the table with the Makefiles; `ticket_after` builds the packages. What 046 checks for every
  ticket is no longer in it.

### What ran in round 2
On the final scripts, in the lanes container with 3 processors, while another ticket's lanes ran:
- `bash tests/tools/package_test.sh` - 31 passed, 0 failed, in 3 min 9 s
- each of the fixes undone, 16 changes to copies of the script - all found by the case named above
- `ticket_before` and `ticket_after`, on a copy with `main` (6cfcbdf) merged in, started by a small script and not by `tools/checks.sh` - both returned 0 with no
  failure, in 21 s and 20 min 34 s. That is `make -j4 pkg` twice for 13 programs, and the hand-over of `starfall`, `kart KART_REPLAY=1`,
  `breakout BREAKOUT_PROFILE=1` and `xlat_cthreads CTHREADS_SB_REPORT=1`, all on copies
- 046's own code that reads the settings loads this `checks.sh`, and no changed file is outside `SCOPE`
- six faults planted for `ticket_before` were found; so was the old `pkg` rule by `ticket_after`
- on the Mac, bash 3.2, with the real docker and the volumes read-only: `package.sh breakout BREAKOUT_PROFILE=1` on a copy gave 01.01, "Switch Breakout Profile", in
  1 min 50 s. `BREAKOUT_PROFILE=yes` then stopped after 2 s, and left no 01.02

The lanes were not run in round 2. The complete run came after the merge of `main`: see "Lanes run".

## After the review of round 2
- **m7**: `package.sh` stops when no folder in git's list of worktrees is this repo, as in a container started from a worktree. The case is
  `worktree_elsewhere`, a worktree that was moved. It fails when the check is taken out.
- **m9**: `ticket_after` hands over `sdlfiles` in place of `starfall`, by its own name, and looks for the romfs files in that package too.
- **`ticket_after`** has six chains, and each program has its own copy of the repo. The plain builds only copy the program where the SDK would sign it; the four
  hand-overs sign. It still checks the end of every job, now 17 because `sdlrender`, `sdlfiles` and `starfall` are three jobs and not one, and the two packages of
  each of the 13 programs.

Tried with up to 3 processors, beside the complete run of 044:
- `worktree_elsewhere` and `other_worktrees` pass. All 32 cases passed later, in the complete run.
- of `ticket_after`, 4 of the 17 jobs: the plain builds of `sdlfiles` (338 s), `xlat_cthreads` (416 s) and `hello` (68 s), and the hand-over of `sdlfiles` (312 s). All
  passed, and it reported that not all 17 jobs came to their end, as it must with 4
- planted: the old `pkg` rule in `hello`, and `sdlfiles` without its romfs files. Both were reported

The six chains together, with all 17 jobs, passed in the complete run in 11 min 50 s.

## Done (map to acceptance criteria)
`T` is `tests/tools/package_test.sh` (32 cases on small copies of the repo), `C` is this ticket's `checks.sh`.
- [x] **Run twice, second higher by 0.01, both fields equal; 01.99 gives 02.00**: `T` `twice_then_an_old_package`, `carry_and_spaces`. The test reads the packages with
      the SDK's `pkg -x` and `sfo -l`, not with the script's own reader. File name, title, APPID and CONTENTID as in `base_sha`: `C` asks `make`
      for them with the Makefiles of `base_sha` and of now, for all 19 programs, and compares both with the table.
- [x] **Two branches, also one only on the remote; a variant**: `T` `local_branch_and_variant`, `remote_branch`, `branch_without_table_and_chance_variable`. `C` also makes the
      real `kart KART_REPLAY=1`, `breakout BREAKOUT_PROFILE=1`, `xlat_cthreads CTHREADS_SB_REPORT=1` and `sdlfiles` on copies of the repo.
- [x] **Plain `make pkg` gives 01.00**: `T` `plain_make`, and `C` for every program it builds.
- [x] **Each fault fails and leaves nothing**: the table below.
- [x] **`make -j4 pkg` in a clean folder, and again after a source change**: `C`, for the 11 apps, `sdlfiles` (its romfs is in the package) and `xlat_cthreads`.
      The new program is found by a mark in the ELF that is signed, and the package must be newer and different.
- [x] **One test script, a small app**; not "about a minute": see "Known gaps" for the time.
- [x] **No `main.c` and no expected file changes**: `C`, part 2.

### Planted faults
`package.sh` must fail with the right message, and the table, `git status` and the output folder must be as before. All in `T`.

| Fault | Message |
|---|---|
| only `APP_VER` raised; only `VERSION` raised | `the package says VERSION 01.00, not 01.01`; the same for `APP_VER` |
| the package of the number before | `the package says APP_VER 01.01, not 01.02` |
| a Makefile that ignores `SFOXML` | `the package says APP_VER 01.00, not 01.01` |
| another title; a variant's title that is not the program's plus a word | `the package has the title ...` |
| another APPID; another CONTENTID, in either package | `TITLE_ID ...`; `has the content id ...` |
| each of `git for-each-ref`, `ls-tree`, `show`, `status`, `rev-parse` fails; no `.git`; a broken branch that git would skip | stops before the build |
| no row; two rows; `1.02`, `01.2`, `01.02a`, `v01.02`, `0102`, `001.02`; a conflict mark; a bad row in a branch; 99.99 | `has no row`, `bad row`, `no version after 99.99` |
| a failed build; no package made; an output folder that cannot be made | `the build failed` and so on |
| two runs at once; a branch that gets the same number during the build | the second stops at a lock; `was given to another package meanwhile` |

In round 1 `checks.sh` was tried too, on copies of the worktree. Its quick parts found each of these, and passed on the copy without a fault: a changed `main.c`; a
changed expected file; an expected file without a test; a wrong title and a version under 01.00 in the table; a file outside scope; a private
word; the profiling title taken out; a build output; the old `pkg` rule. Its package part, on a small `hello` with `base_sha`'s `pkg` rule, says
`make -j4 pkg fails in a clean folder`, and in a folder built before `hello.pkg is older than the program`. With the new rule it passes.

### Starfall, on a copy
`tools/package.sh starfall` ran on the owner's Mac (bash 3.2, build in the lanes container, no network) in a copy of the repo with its own `git`:
```
package: building starfall 01.01
program:    starfall
version:    01.01
variant:    none
title:      Starfall
content id: UP0001-HSTF00040_00-0000000000000000
ELF SHA-256: 3789ed85c7fa272ce46b55554c4ee756897f1cc5cc1325462bbba55ee9701690
changes:    none
checked:    starfall.pkg was unpacked and read. starfall.gnpdrm.pkg cannot be unpacked: only its content id was read, not its version.
```
Only Starfall's row changed in the copy. It took 6 min 11 s while other tickets' lanes ran. `hello` was made the same way from a `git worktree`, with spaces
in the paths, in 33 s.

## Deviations from plan (and why)
- **The output folder** is the variable `PACKAGE_OUT`, because the arguments after the program go to `make`. Without it the packages go to
  `build/packages/` in the repo, which git ignores. Each hand-over has a folder `<program>-<version>/` with a `package.txt`.
- **The environment does not reach `make`**: a `KART_REPLAY` that is set by chance would change the program. Only the settings given to the
  script count.
- **A variant's title** must be the table's title, or begin with it and a space. The table has no titles of variants.
- **`xlat_cthreads` has a row** (HBKR00033): its report build is for the owner too.
- **The small repo of the test copies the program where the SDK would sign it**, to save time: `package.sh` never looks at the signed program.
  `sfo`, `pkg` and `package_finalize` are the SDK's. Two cases use all the real tools.
- **From round 2: the script also stops when files or the commit change during the build**, also when the change has nothing to do with the program.

## Lanes run
**The complete run passed** on 2026-12-24, at commit 5022850 with `base_sha` 0705835 (`main` with 043, 044 and 046), in 55 min 35 s:
`PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 045-lanes-and-tools'`. Its last lines, without the long `scope:` line:
```
slowest: tests-tools 2337 s, switch-ps3-emulator/starfall_frames 899 s, switch-ps3-emulator/sdlfiles_frames 820 s
host: 55 passed (55 + 0), 16 by exit code only
big-endian: 40 passed (40 + 0), 7 by exit code only
ps3-emulator: 13 passed (13 + 0)
switch-ps3-emulator: 11 passed (11 + 0)
switch-host: NOT RUN, the plan's lanes: line does not name it (13 tests)
ALL CHECKS PASSED
```
- `tests-tools` holds `package_test.sh`: 32 passed, 0 failed.
- `ticket_after` took 11 min 50 s, by the times of its logs. All 17 jobs passed. The slowest: `starfall` 663 s, `xlat_cthreads` 490 s, `sdlfiles` 448 s,
  the hand-over of `sdlfiles` 430 s, `sdlrender` 367 s.
- The Mac's load (1 minute) was 119 at most, in the first minutes, 38 in the middle of the list of measurements, and 9 at the end. Another project was running too.

**`switch-host` is not in `lanes:`** because the changed Makefiles cannot touch it. Its tests take sources from `apps/sdlrender/source`, run `generate.sh` and use
their own Makefiles. None reads a changed Makefile, and no other file they use changed.

**The run before it was stopped** after about an hour, by the coordinator's decision. Two tests had met their time limit, at a load of about 70, with other work on the Mac:
`big-endian/sdl_surface_test.c` and `switch-ps3-emulator/sdlview_frames`. Then each passed alone with the same limit, in 35 s and in 4 min 45 s with its build.
Both passed in the complete run too, in 46 s and 551 s with the build. No limit was changed.

### Round 1
One complete run was made on 2026-12-24, in the lanes container with 6 processors, under the lock, with `PS3_TIMEOUT=300`, in 50 minutes. It ended
`CHECKS FAILED`, only because `saves_disk` met its 300 s limit:
- host: `bash tools/host-lane.sh` - 53 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` - 38 passed, 0 failed
- ps3-emulator: `bash tools/ps3-emulator-lane.sh`, its 12 tests in two groups - 6 passed, 0 failed; 5 passed, **1 failed: `saves_disk (timeout)`**
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`, its 11 tests in three groups - 2, 4 and 5
  passed, 0 failed
- `bash tests/tools/package_test.sh` - 24 passed, 0 failed
- `make -j4 pkg` twice for the 11 apps, `sdlfiles` and `xlat_cthreads`; four hand-overs on copies: all passed

`saves_disk` by itself afterwards, on a busy Mac, with the same limit:
- on the container's disk: failed again on the limit
- with its temporary folder on a memory disk: 1 passed, 0 failed, in 1 min 46 s with the start of the container

It mostly waits for disk syncs, as 043 found, and this ticket changes neither the test nor what it is built from. 046's
checks give it a memory disk.

## Known gaps / doubts
- **The number is only known to other clones once the row is pushed.** The script does not see a branch that was not fetched, nor a row that was
  stashed or reverted. The rule in `AGENTS.md` covers this: `git fetch` first, one at a time, commit and push at once.
- **The test's time**: 3 min 9 s with 3 processors on a busy Mac, not about a minute. With `TEST_JOBS=1`, as in 046's queue, about 8 minutes of processor
  time run one after another; `tests-tools`, which holds it, took 39 minutes in the complete run and is its slowest job. The SDK's `sfo`, `pkg` and `package_finalize` are slow in the emulated container.
- **In a container started from the main checkout** `package.sh` cannot see the other worktrees either, and does not notice it: git finds the main checkout where
  its list has it, and calls the other folders prunable. `docs/toolchain.md` says not to start it there.
- `.gnpdrm.pkg`: only its content id is read. `package.txt` says so.
- That RPCS3 accepts the higher version, and refuses a lower one, was not seen here: the container's RPCS3 cannot install packages.
- After a `kill -9` the lock `build/package.lock` stays. The next run stops and names the folder to remove.

## Owner's checklist and results
The coordinator first makes the package (below) and names its version to the owner.
1. In RPCS3, with Starfall 01.00 installed: install `starfall.pkg` 01.01. RPCS3 names version 01.01, replaces the old one, shows the version in
   the game list, and the high score is still there.
   Result:
   Log or screenshot:

The command for the hand-over, on the Mac, in this ticket's worktree with everything committed:
```sh
git fetch && PACKAGE_OUT=<folder for the owner> bash tools/package.sh starfall
git commit -m "chore(apps): hand over Starfall 01.01" apps/versions.txt && git push
```
If 044 has handed over Starfall 01.01 first, on a branch with this table, the script gives 01.02.
