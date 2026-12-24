---
status: ready-for-review
round: 2
---
# Implementation report

**The whole run is green**, with 043 merged and `base_sha` c9bb193: see "Lanes run". Round 2 answers `03-review.md` as `04-triage.md` decided.

## Round 2: the findings
Every case below was also run on a copy of the script with that one check undone, and then failed ("Undone checks").

| Finding | What changed | Case in `checks_test.sh` |
|---|---|---|
| Blocker: `WORK` | The script's names are unset before the trap, which removes only `made` and `made_memory`, set from this run's own `mktemp`. The jobs get the folders as arguments; `WORK`, `L`, `JOBS`, `CHECKS_LOGS`, `CHECKS_MEMORY` and `PRIVATE_WORDS` do not reach them | every run is started with `WORK`, `L` and `made` set to a folder that must survive; `nested_run` |
| Major: a new test that never ran | A new or changed test (its files or its expected file) that is not in the queue is a failure, by lane or by `PS3_TESTS`. The end says `host: NOT RUN, ...` | `lanes_left_out`, `tests` |
| Major: a deleted test of the tools | `tests/tools/*_test.sh` is compared with the base, under `REMOVED_TESTS`. The log of `run.sh` must name each test on the disk and end with their number | `tests`, `tools_tests` |
| `base_sha` is the ticket's own commit | It must be an ancestor of `origin/main`; no such ref is exit 2 | `start_git` |
| A lane named twice | Exit 2 | `start_settings` |
| Private words | Names and link targets are searched too, for addresses as well; a list with a carriage return is exit 2. A word in a name is printed as `***` | `repo`, `start_words_and_logs` |
| Files that are neither test nor `.expected` | Each is a failure. No test needs one today, so the script names none. A folder `z.c/` is compared with `z.c.expected`, as the lanes do | `tests` |
| A killed docker client | The container is removed whenever its id is known and it still exists. HUP and QUIT are handled as TERM | `container_client_killed`, with a stand-in for `docker` |
| 12 faults not caught | A case for each: `expected` (all lanes, and `generated`), `green` (the caller's settings, 6 jobs), `exit_too_early`, `word_list_broken`, `queue_stops`, `repo` (`recomp.py` fails or prints nothing), `lanes_left_out` (no tests), `packages` (`.gnpdrm.pkg`), `start_settings` (package twice) | |
| Cost | See "The cost of `checks_test.sh`" | |
| Nit: old log folders | `AGENTS.md` and the script say where they are and that nothing removes them | |

**The cost of `checks_test.sh`.** It has 24 cases now, not 68, but no fault was left out. Faults that do not touch each other share one run, whose list of failures must be
**exactly** the expected one. Faults that end before the run are short runs in five cases. The script also starts far fewer processes, which cost 50 to 150 ms each under emulation. Measured with 3 processors and 3 cases at once
beside the runs of 043 and 044 (load of the Mac about 42 on 8 processors): **208 s**, against 642 s in round 1 with 4 at once. On a quiet machine it was not measured.

**In the queue it takes one slot** (`TEST_JOBS=1`), not three. With three, the trial below had 5 or 6 heavy processes on 3 processors, and `saves_disk` and even
`lane_selftest` met their limit of 300 s. It was no hang: the same program ended `rpcs3: ok` after 61 s in the same container. So the cases run side by side with the other
jobs, not with each other. In the passing trial the whole job, `lanes_test.sh`
included, took 710 s of one slot.

**Undone checks**: 35 checks undone one at a time, each with its case: all caught. The first pass missed one: that the folder on the memory disk is removed after its job was
killed. The case now kills the job.

### After the review of round 2
- **Names that git quotes** (minor): the three lists that `tools/checks.sh` still read without `-z` (the base's tests, and the tests changed or added) now use it. The case
  `lanes_left_out` plants new tests with a quote, a backslash and a tab in their names, and a test of the base with a quote and a backslash that is gone. With the script as it was
  before, the case fails on exactly these four. `git status` stays without `-z`: its output is only compared with itself, before and after the run.
- **Long comment line** in `tools/lanes-container.sh` (nit): wrapped.
- **`memory_disk` where `/tmp` is a memory disk** (nit): the case now takes `/proc` as its folder that is not on one. Run in a
  container whose `/tmp` is a memory disk where programs may run: it passes. Docker's `--tmpfs` forbids that by default (`noexec`), and the stand-ins for `docker` and Python
  cannot start there: `checks_test.sh` then stops with exit 2 and says to set `TMPDIR`. With `TMPDIR` elsewhere it runs.
- `checks_test.sh`, whole, 3 processors, beside 045's whole run: `checks test: 24 passed, 0 failed` in 117 s, on the final script.
- `lanes_test.sh` was not run again: neither it nor a lane script changed.

## Done (map to acceptance criteria)
- [x] **The fake repo**: `tests/tools/checks_test.sh`, 24 cases. Every fault of the plan is planted in one, which asks for the exit code, the last line
      and the reason. Result: see "Lanes run".
- [x] **A planted fault in each lane, and four faults of the old lanes**: `tests/tools/lanes_test.sh`, 9 cases. Results below.
- [x] **`tools/lanes-container.sh`**, by hand on the Mac with bash 3.2. Results below.
- [x] **`tools/checks.sh 046-shared-checks` with `--whole`**: `ALL CHECKS PASSED`, every test of the five lanes, all 12 of `ps3-emulator` included.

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
| Round 2: KILL to the docker client: exit 137, nothing left. HUP to the script: exit 129, nothing left | pass |

All of them were run again in round 2, on the final script, but for `last` and `before`. QUIT was not tried: a script started in the background ignores it.

"The main checkout" was a clone in the scratch folder, since the real one is not mine to touch.

## Deviations from plan (and why)
- **Logs**: each run gets a new folder, and the links `last` and `before` name the last two. One folder that is moved aside would be moved under a run that still
  writes in it, when a second one from the same worktree waits for the lock.
- **`JOBS`** can be lowered from outside (`JOBS=4 bash tools/lanes-container.sh ...`), as the edge cases ask.
- **`PS3_TESTS`** names tests to run, for `ps3-emulator` only. The plan names the setting but not its form.
- **`saves_disk` on a memory disk** (asked by the coordinator, from the review of 043): `tools/lanes-container.sh` mounts a memory disk of 64 MB at `/memory`, and
  `tools/checks.sh` gives this job, and no other, its `TMPDIR` there. Without the disk the run stops with exit 2 and says so. No time limit changed. Case `memory_disk`.
- **The queue's order**: the tools' own tests go first, because they are one long job. The rest is as planned. They take one slot.
- **More than the plan asks**: an unset variable or an early `exit` in a ticket's function is a failure; a base test that loses its expected file needs `NO_EXPECTED`;
  a package's translated C is searched for calls of `rt_unsupported`; "nothing written in the repo" also compares contents, not only names. So nobody may edit the worktree during a run, except in `.pipeline/`.

## Lanes run
The whole run is the last item. The others are single tests, in small containers of 3 processors:

- `bash tests/tools/lanes_test.sh`: `lanes test: 9 passed, 0 failed`. That is one test per lane, unchanged and with the fault: `host` and `big-endian` `xlat_calls`,
  `switch-host` `xlat_nxhello`, `ps3-emulator` `lane_selftest`, `switch-ps3-emulator` `nxhello_frames`. A first version failed in `switch-host`: my planted line was added after
  a last line without a line end.
- `bash tests/tools/checks_test.sh`: `checks test: 24 passed, 0 failed` on the final script, inside the trial below.
- Step 3 of the fix plan, in a clone of the real tree, through `tools/lanes-container.sh` with 3 processors and the real `tests/tools/run.sh`, `saves_disk`, `lane_selftest`
  and the package `hello`: `ALL CHECKS PASSED` in 735 s. `checks test: 24 passed, 0 failed`, `lanes test: 9 passed, 0 failed`, `tools tests: 2 passed, 0 failed`; `saves_disk` 127 s.
  A trial before it failed on two time limits (see "The cost of `checks_test.sh`"). This clone still had round 1's stand-in for `regenerate.sh`, so a second, short trial had the
  real one, the package `nxhello`, and a stand-in for `run.sh`: `ALL CHECKS PASSED` in 133 s, `regenerate` 91 s.
- Round 1's trial on a clone of the real tree: `regenerate.sh` had no difference, `hello` and `nxhello` built and passed.
- **The whole run**, on b486869, `bash tools/lanes-container.sh --whole 'bash tools/checks.sh 046-shared-checks'`: exit 0 in 2497 s (42 minutes), 131 jobs, the first try.
  Slowest: `tests-tools` 1385 s, `sdlfiles_frames` 845 s, `starfall_frames` 737 s. `saves_disk` took 123 s. Its last lines, after the scope and the slowest jobs:

  ```
  host: 53 passed (53 + 0), 16 by exit code only
  switch-host: 13 passed (13 + 0)
  big-endian: 38 passed (38 + 0), 7 by exit code only
  ps3-emulator: 12 passed (12 + 0)
  switch-ps3-emulator: 11 passed (11 + 0)
  ALL CHECKS PASSED
  ```

## Known gaps / doubts
- A file that git ignores but a build needs, and `git update-index --assume-unchanged`, are not seen (rejected in the triage, as in 042).
- A file in `tests/tools` that is neither `run.sh` nor `*_test.sh` is not reported.
- A command that fails in the middle of `ticket_after` is not noticed without `|| bad`. The template says so.
- "Older than 90 minutes" was run with a stand-in `docker` that names an old holder, not with a real one of that age.
- The Mac script's cases are not in the repo: the container has no docker. They were run from a scratch script.
- While 044 or 045 is open, `--whole` does not know the old lock folder: take it by hand.

## Owner's checklist and results
none
