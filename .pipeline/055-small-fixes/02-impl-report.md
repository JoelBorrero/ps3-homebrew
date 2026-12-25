---
status: done
round: 1
---
# Implementation report

The eight fixes are in, with `tests/tools/small_tools_test.sh` (8 cases). Every case fails with the tools of e4fade6 and passes with the new ones.
The complete run passed: see "Lanes run". All earlier runs were in the lanes container with 3 processors, beside containers of other tickets.

## Done (map to acceptance criteria)
- [x] **Each case fails before and passes after.** Both outputs are below. Sixteen partial fixes were also planted, one at a time, and each made its case fail.
- [x] **1, split-reference.** The 16 pairs of N = 1 to 4: only the right one passes. `check --viewports 3` on 4 views now fails 857 samples, all grey.
      `make` gives the same bytes as the base for 1 to 4 views, and refuses 3 views at 320x240. The three real screenshots of 016: 4390, 4390 and 4532 passed, 0 failed,
      and every wrong number of views fails.
- [x] **2, rpcs3-run.** TERM, INT, HUP, an emulator that ignores them, a TERM right after the start and a TERM that gets lost: exit 143, 130 and 129, and no process or folder
      is left. ok, exit 9 and timeout are as before. With the real RPCS3 and Hello PS3, TERM and INT end in 0.4 s.
- [x] **3, build-sample.** `make` gets the three variables.
- [x] **4, assetc.** The bad inputs exit 2 with one line and no file. The 31 committed inputs give the same result as with the base.
- [x] **5, make-pack.** Links out of the folder are refused for a texture, `pack.txt` and a mesh's buffer. The buffer is checked in `assetc.py`, 2 lines and a small shared
      function. A link inside the folder, and a pack folder that is itself a link, give the same bytes as the plain pack. The three packs are the same as with the base.
- [x] **6, triangle-reference.** Exit 2, one line, no file. The reference picture and two real screenshots: 9 passed, 0 failed.
- [x] **7, rpcs3-setup.** Beside another setup: `already installed`, exit 0, nothing nested. Over a strange folder: exit 1, unchanged.
- [x] **8, devkitpro-volume.** A failed move, a stop between the moves, a failed copy after that, and a missing record: a whole copy is always there or comes back, and no
      old copy stays behind.
- [x] No `.expected`, generated file or package changes. The default pack inside Kart Racer has the same bytes.

## The test with the old and the new tools
```
old (e4fade6), 69 s                              what the case says
FAIL assetc              version '20.7': exit 0
FAIL build_sample        PSL1GHT= PS3DEV= LD_LIBRARY_PATH=
FAIL devkitpro_volume    the new copy cannot be moved in: only devkitpro.new is left
FAIL make_pack           a texture outside: exit 0
FAIL rpcs3_run           term: exit -15, and the emulator lives on
FAIL rpcs3_setup         beside holds: ./rpcs3/squashfs-root/AppRun ...
FAIL split_reference     check --viewports 3 on 4 viewports: exit 0, 185 passed, 0 failed
FAIL triangle_reference  check at 2x2: exit 1, AssertionError
small tools test: 0 passed, 8 failed

new, 71 s
small tools test: 8 passed, 0 failed
```

**Ten times beside a busy lane** (two loops of host tests, three copies of the test at once, load 5 to 9 on 3 processors):
- First series: 9 of 10 passed. **Run 7 failed** (`planted: the script goes on`), and the fault was in the new `rpcs3-run.sh`, not in the test. A TERM that comes before the new
  process has become `timeout` can be lost, and the emulator then runs to its time limit. Measured apart, with the signal placed right after the start: 14 of 250 runs.
- The script now repeats TERM until the process is gone: 0 of 250. The new case `a TERM that is lost` shows this fault every time, not by chance.
- Second series, after that: 10 of 10 passed, 60 to 128 s each.

## Deviations from plan (and why)
- `rpcs3-run.sh` repeats TERM every 0.2 s, where the plan and the review say once. The reason is above. The 5 seconds until KILL do not start again.
- The message about bytes after `IEND` gives the remedy itself, besides the docs.
- `docs/switch-toolchain.md` also says that a copy needs twice the room for a while. That was so before.

## Lanes run
**The complete run**, `bash tools/lanes-container.sh --whole 'bash tools/checks.sh 055-small-fixes'`, on fad9a1d with base 55822f1 (053 and 054 merged in): passed the first
time, in 21 minutes. A small container of 056 ran beside it at the start.
```
ticket_after: the same results as the base's tools: 50 images and meshes, 3 packs, 4 pictures; nxhello_frames passed
tools tests: 4 passed, 0 failed
slowest: tests-tools 1089 s, ps3-emulator/kart_packs_frames 254 s, ps3-emulator/kart_rivals_frames 252 s
host: 68 passed (68 + 0), 18 by exit code only
ps3-emulator: 15 passed (15 + 0)
switch-ps3-emulator: NOT RUN, the plan's lanes: line does not name it (15 tests)
switch-host: NOT RUN, the plan's lanes: line does not name it (18 tests)
big-endian: NOT RUN, the plan's lanes: line does not name it (46 tests)
ALL CHECKS PASSED
```
Before that, in the implementation round:
- host: `bash tools/host-lane.sh tests/host/kart_default_pack tests/host/kart_pack_test.c tests/host/asset_test.c` - 3 passed, 0 failed, 13 s. Only the first runs a changed file
- ps3-emulator, one at a time with `PS3_TIMEOUT=300`: `lane_selftest` 25 s, `input_frames` 71 s, `kart_packs_frames` 184 s - 3 passed, 0 failed. The other tests of the
  lane were not run
- `ticket_after` of `checks.sh`, called by hand: no failure, 233 s, with `nxhello_frames` passed
- `bash tests/tools/lanes_test.sh ps3_environment` - 1 passed, 0 failed
- Not run then: `tools/checks.sh` itself, `checks_test.sh`, `package_test.sh` and the rest of `lanes_test.sh`. They come with the complete run

## Round 1 fixes
From the fix plan in `04-triage.md`, on top of the merge with `main`.
- **m1:** after the `wait`, `stop` in `rpcs3-run.sh` sends KILL to `timeout`'s process group. The comment and `docs/rpcs3.md` say so. New case `a TERM that ends timeout alone`,
  with the review's stand-in for `timeout`.
- **Neighbour folder:** `case_make_pack` has a link from `pack` to `pack-old`.
- **Second signal:** the emulator that does not end on TERM now notes it, and the case then sends INT. The exit code stays 143. It waits for that note, so no time decides.
- **A signal after the emulator's end has no case.** With the signal planted after `ended=1`, the exit code and what is left are the same with and without that line (reasoned, not run).

Each fix taken out again makes its case fail: `early: exit 143, and the emulator lives on`; `(130, ''), not (143, '')`; `a texture in a folder whose name begins with the pack's: exit 0`.

`small_tools_test.sh` on 2 processors, beside 053's complete run: two side by side, 96 s each, then one alone, 83 s: 8 passed, 0 failed, three times. No process or folder was left.

**Not run in this round:** `lane_selftest` with the real RPCS3; it passed in the complete run. 053's complete run held the machine, so it is left to this ticket's complete run. The path without a signal did not change
in this round.

## Known gaps / doubts
- The new test takes about 70 s alone and up to 2 minutes under load; `rpcs3_run` is 14 s of it, and `split_reference` ended last. It lengthens `tests-tools`, already the longest job.
- The limits in the test (100 s for the script to end, 30 s for a process to go) only end a case that has failed. A machine that stops for longer would fail it.
- No real screenshot with 3 viewports exists.
- The real toolchain volume and the real RPCS3 install were not touched. The copy script ran only with a stand-in for docker, in the container's shell.
- 7 Makefiles in `tests/switch`, `sdlsurface`'s among them, still say in a comment that `ADD` and `SHL` `2S` are not supported. Not in scope: it belongs to
  the backlog line of 036 that stays. The sentence in `docs/sdlrender.md` is corrected.

## Owner's checklist and results
none
