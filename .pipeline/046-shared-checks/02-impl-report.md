---
status: ready-for-review
round: 1
---
# Implementation report

**The whole run waits for 043.** Criterion 4 is open. Everything else is done and was run on 2026-12-24, on a busy Mac.

## Done (map to acceptance criteria)
- [x] **The fake repo**: `tests/tools/checks_test.sh`, 68 cases (5 that must pass, 63 planted faults). Every fault of the plan has a case that asks for
      the exit code, the last line and the reason. Result: see "Lanes run".
- [x] **A planted fault in each lane, and four faults of the old lanes**: `tests/tools/lanes_test.sh`, 9 cases. Results below.
- [x] **`tools/lanes-container.sh`**, by hand on the Mac with bash 3.2. Results below.
- [ ] **`tools/checks.sh 046-shared-checks` with `--whole`**: not run. It needs 043 merged and `base_sha` set to that `main`.

### The old lanes (a copy of `HEAD`, `LANES_REPO`)
`lanes test: 0 passed, 5 failed`, each for its own reason:

| Case | What the old lane did |
|---|---|
| `big_endian` | `FAIL ... (output)`, no difference shown |
| `big_endian_signal`, `host_signal` | two runs differ by a process number: `line 47: 207 Aborted`, then `449 Aborted` |
| `big_endian_flags` | the compiler got `-DGLOB=1 -DB -lxy -lm` for `-DGLO* -DB` and `-lx* -lm` |
| `ps3_environment` | build failed: `Please set PSL1GHT in your environment` |

### The Mac script
| Case | Result |
|---|---|
| From the worktree, and from a clone with its own `.git` folder: `git status` exits 0, nothing can be written in `.git`, the word check has no hit, the command's exit code comes back, a failed run's logs can be read | pass |
| `last` and `before` name the last two runs | pass |
| A second `--whole` run says who holds the name, waits, then runs with 6 processors and `JOBS=6` | pass |
| Three `--whole` runs at the same moment: all run, one after the other | pass |
| TERM while it runs: exit 143, nothing left. TERM 0.3, 0.6, 0.9, 1.2 and 1.6 s after the start: nothing left | pass |
| KILL: the container goes on, the next run waits, then runs, nothing left | pass |
| TERM to a waiting run: the holder goes on and ends by itself | pass |
| A holder in the state `Created` is reported, not removed | pass |

"The main checkout" was a clone in the scratch folder, since the real one is not mine to touch.

## Deviations from plan (and why)
- **Logs**: each run gets a new folder, and the links `last` and `before` name the last two. One folder that is moved aside would be moved under a run that still
  writes in it, when a second one from the same worktree waits for the lock.
- **`JOBS`** can be lowered from outside (`JOBS=4 bash tools/lanes-container.sh ...`), as the edge cases ask.
- **`PS3_TESTS`** names tests to run, for `ps3-emulator` only. The plan names the setting but not its form.
- **The queue's order**: the tools' own tests go first, because they are one long job. The rest is as planned. They run with `TEST_JOBS=1`, but the planted fault runs two copies of
  a test at the same time, so this job can use two processors.
- **More than the plan asks**: an unset variable or an early `exit` in a ticket's function is a failure; a base test that loses its expected file needs `NO_EXPECTED`;
  a package's translated C is searched for calls of `rt_unsupported`; "nothing written in the repo" also compares contents, not only names. So nobody may edit the worktree during a run, except in `.pipeline/`.

## Lanes run
No whole lane was run. Only single tests, in small containers of 3 processors:

- `bash tests/tools/lanes_test.sh`: `lanes test: 9 passed, 0 failed`. That is one test per lane, unchanged and with the fault: `host` and `big-endian` `xlat_calls`,
  `switch-host` `xlat_nxhello`, `ps3-emulator` `lane_selftest`, `switch-ps3-emulator` `nxhello_frames`. A first version failed in `switch-host`: my planted line was added after
  a last line without a line end.
- `bash tests/tools/checks_test.sh`: `checks test: 68 passed, 0 failed` on the final script, in 642 s with 4 cases at once and 3 processors, while 044 used the rest of the machine.
- `tools/checks.sh` on a clone of the real tree, with `lanes: none`, a stand-in for `tests/tools/run.sh`, the packages `hello` and `nxhello` and the real word list:
  first `CHECKS FAILED`, rightly for my script: `nxhello`'s build writes no `stats.txt`, which I had assumed. It now looks for calls of `rt_unsupported` in the
  generated C, and at `stats.txt` when there is one. Then `ALL CHECKS PASSED` (the second trial built only `nxhello`, and had a stand-in for `regenerate.sh`; in the first, the
  real `regenerate.sh` had no difference and `hello` passed).
- host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator, whole: **not run, they wait for 043**.

## Known gaps / doubts
- `tests/tools/run.sh` is a long job: in the whole run it does one case at a time. It starts first, but it may still be the last to end. Its time is not known yet.
- Private words and addresses are searched in files' contents, not in their names, as in 042.
- A command that fails in the middle of `ticket_after` is not noticed without `|| bad`. The template says so.
- "Older than 90 minutes" was run with a stand-in `docker` that names an old holder, not with a real one of that age.
- The Mac script's cases are not in the repo: the container has no docker. They were run from a scratch script.
- While 044 or 045 is open, `--whole` does not know the old lock folder: take it by hand.

## Owner's checklist and results
none
