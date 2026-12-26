---
status: ready-for-review
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] One job `tests-tools/<file>` for each `tests/tools/*_test.sh`: cases `green`, `tools_tests`. With the real files: trial 1 below.
- [x] A file that is left out, fails, is killed or has no such last line fails the run by its name; no file at all is a failure: `tools_tests`, `jobs`, `no_tools_tests`.
- [x] The disk is the truth at the end (M1): `not_in_the_queue` takes a tools' test, `regenerate` and a package out of the queue; each is named. `green` asks for
  `tools tests: 2 passed (2 on the disk)`.
- [x] An empty test file, or one with `0 passed`, fails: `tools_tests`. All four real files already print the line.
- [x] `run.sh` with and without names, and with unknown names: `run_sh`.
- [x] A build that fails only under `-j` fails the run (`packages`, program `jonly`), and `package_test.sh` fails without `-j3` (`only_under_j`).
- [x] 053's old `generate.sh` planted: the new `checks.sh` fails with `package/capture: exit 1`, and the log names "-j3 forced in submake" (trial 1).
- [x] No build command for packages in `checks.sh`. The kept folder holds the same files: `keep`; the ticket's `ticket_after` looks for `build/gen` of Capture.
- [x] The printed command works alone: `packages` runs the one of a package after the run's folders are gone. The one of a tools' test is only compared as text.
- [x] All cases are there: `checks_test.sh` 28 (24 + 4), `package_test.sh` 34 (32 + 2). `lanes_test.sh` and `small_tools_test.sh` did not change.
- [ ] The ticket's own run: after the code review, by the coordinator.

## Deviations from plan (and why)
- Every job's command is written to a file, not only a package's: one way for all, and a missing command is a failure (`no_command`).
- The disk check also covers `regenerate`, which had the same gap.
- A package without a job that passed gives one message. Its files are not looked at, since each would be reported as missing.
- `case_tools_tests` was rewritten: its old fault, a `run.sh` that leaves a file out, is now one of six in it.
- The fake repo uses the real `run.sh`, so its arguments are tested too.

## Against the base's scripts
- `checks.sh` and `run.sh` of a4e30fa: `jobs`, `green`, `packages`, `tools_tests`, `no_tools_tests` and `run_sh` fail. In `packages` the base does not report `jonly`: the hole of 053.
  `not_in_the_queue` and `no_command` change lines that only the new script has, so they were not run there.
- `package.sh` of a4e30fa: `keep` fails; `only_under_j` passes, as it should, since the owner's packages already had `-j3`.

## Planted faults: 17, all caught
| Fault | Caught by |
|---|---|
| The first file is not in the queue | all six cases that were run, `green` too |
| The exit code is ignored | `jobs`, `tools_tests`, `no_command` |
| A killed job is ignored | `jobs`, `tools_tests` |
| The last line is not looked at | `tools_tests` |
| The line `=== <file>` is not looked at | `tools_tests` |
| The line before the last is not looked at | `tools_tests` |
| The disk is not asked at the end | `not_in_the_queue` |
| No tools' test on the disk is accepted | `no_tools_tests` |
| A job without a command passes | `no_command` |
| One package's command for all | `packages` |
| The title is not quoted | `packages` |
| `run.sh` ignores its names | `green`, `tools_tests`, `not_in_the_queue`, `no_command`, `run_sh` |
| `run.sh` accepts an unknown name | `run_sh` |
| `package.sh` without `-j3` | `only_under_j` |
| `--keep` after a failed build | `keep` |
| `--keep` prints only the end of `make.log` | `keep` |
| `--keep` into a folder that is there | `keep` |

13 are in `checks.sh` and `run.sh`, 4 in `package.sh`.

## Lanes run
In a small container with 2 processors, beside 056's complete run:
- `TEST_JOBS=1 bash tests/tools/run.sh checks_test.sh`: 28 passed, 0 failed, 290 s.
- `TEST_JOBS=1 bash tests/tools/run.sh package_test.sh`: 34 passed, 0 failed, 639 s, at the same time.
- Trial 1, the real `tools/checks.sh` with the real files, in a scratch clone with 053's fault planted and a throwaway ticket that runs no lanes
  (2 processors, `JOBS=2`, beside 056's complete run): `CHECKS FAILED`, as it must. The failures were `package/capture: exit 1` after 45 s, and
  `a new or changed test does not run ...: tests/switch-host/xlat_capture`, which is right too: the fault is in that test's folder and the ticket runs no lanes.
  All else passed: `checks_test.sh` 434 s, `lanes_test.sh` 569 s, `small_tools_test.sh` 95 s, `package_test.sh` 675 s, `regenerate` 116 s, `hello` 40 s;
  `tools tests: 4 passed (4 on the disk)`. Peak memory 1,245 MB with the page cache. Two jobs ran at once, so not all four files side by side.
- Trial 2, the three emulator tests one at a time in a small container (3 processors), beside two package builds with `-j3` that ran in a loop (`kart`, `capture`).
  All three passed:

  | Test | Emulator alone, limit 300 s | Whole job, with its build |
  |---|---|---|
  | `kart_frames` | 52 s | 264 s |
  | `kart_packs_frames` | 38 s | 227 s |
  | `kart_rivals_frames` | 41 s | 205 s |

  None comes near its limit, so `-j3` stays and no limit changed. In that time Kart was built 8 times (71 to 107 s) and Capture once (621 s, against 307 s alone); the
  two builds that were running at the end were stopped by the trial. Peak memory 1,353 MB with the page cache. Another session's package container ran for a part of
  the time, which can only make these times longer.
- The whole lanes host and ps3-emulator, and the ticket's own `checks.sh`: not run. They belong to the complete run after the code review. `.pipeline/057-faster-checks/checks.sh`
  has only passed `bash -n`.

## Known gaps / doubts
- All four tools' files at once, with 6 jobs, are first seen in the complete run. Trial 1 had 2 jobs.
- The emulator times are from 3 processors with one emulator and two package builds. The complete run has 6 processors and up to 6 jobs; its emulator times are not measured yet.
- `starfall_frames` beside two `-j3` packages stays open, for the next ticket that runs the lane switch-ps3-emulator.
- Closed in round 1 (see below): a lane's test that is lost between the list and the queue was seen only in the count at the end.
- The gain in time is an estimate until the complete run.

## Owner's checklist and results
none

## Round 1 fixes
The fix plan of `04-triage.md`, and nothing else:
1. `tools/checks.sh`: a lane's job that passed goes to `passed_jobs`. The check at the end also asks the disk for the tests of each lane of the plan, without those that `PS3_TESTS` leaves out.
   What is left out is found by one function, `skipped`, for the queue and for the end, and is still named at the end.
2. `checks_test.sh`: `not_in_the_queue` now loses a test of each of the five lanes, `ps3-emulator` among them, and has a test that `PS3_TESTS` leaves out, which must not be reported.
   `green` compares whole lines of the counts.
3. `package_test.sh`: `only_under_j` looks for make's `--jobserver`, which `-j1` does not give.
4. Nits: a file with `1 passed, 1 failed` and exit 0 in `tools_tests`; `PS3_TIMEOUT=300` in the printed command in `jobs`; the comment of `tools_tests`; the template names programs of `tests/ps3-emulator`.

| Planted fault | Caught by |
|---|---|
| `ps3-emulator/p` is lost from the queue | `green` |
| The same, and the end does not ask for the lanes | `green`, by the whole line of its count |
| `switch-ps3-emulator/x_frames` is lost from the queue | `green` |
| The end does not ask for the lanes | `not_in_the_queue` |
| The end forgets what `PS3_TESTS` leaves out | `not_in_the_queue`, `named_changes` |
| `PS3_TIMEOUT=300` is lost from the command | `jobs` |
| `1 passed, 1 failed` is accepted | `tools_tests` |
| `package.sh` with `-j1` | `only_under_j`, which passes with `-j3` |

Each fault failed for its own reason; I read the logs. All in one small container with 3 processors, side by side, 279 s in all, peak memory 231 MB:
- `TEST_JOBS=1 bash tests/tools/run.sh checks_test.sh`: 28 passed, 0 failed.
- `TEST_JOBS=1 bash tests/tools/run.sh package_test.sh`: 34 passed, 0 failed.
- `ticket_before` of the ticket's `checks.sh`, by hand: returns 0 and reports nothing.

Not run after these fixes: `lanes_test.sh`, `small_tools_test.sh`, the real lanes and the complete run. The check of the lanes at the end has so far only seen the fake repo.
