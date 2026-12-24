---
status: approved
ticket: 046
base_sha: 66555165bf43cfbecb5312ff765228111e960d6a
lanes: host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator
round: 1
---
# 046: One shared check script

## Goal
One committed script runs a ticket's lanes and common checks, from any worktree. A tool's mistake never ends in `ALL CHECKS PASSED`.

## Why (runs in 045's `00-plan-review-b.md`)
- In a worktree, `git` fails in the lanes container, and four checks of 042's `checks.sh` pass on its empty output.
- An `.expected` file whose name fits no test is ignored, and a deleted test can go unseen. Each ticket copies about 130 lines of checks.
- Big-endian lane: no diff, `BE_CFLAGS` expanded as file names, and, like the host lane, a PID when a signal ends a test. PS3 emulator lane: no environment
  when `ppu-gcc` is on `PATH`.

## Non-goals
- A faster whole run: a queue saves 9 to 11% at most, so none is timed. Changes to tests, expected files, the engine or the translator.
- To the backlog:
  - `tools/rpcs3-setup.sh`: two at once nest one install in the other;
  - `tools/devkitpro-volume.sh`: a failed move loses the old copy;
  - `tools/rpcs3-run.sh`: after TERM the emulator goes on (run `timeout` in the background, pass TERM to it, wait);
  - `tools/build-sample.sh`: always source `ps3dev-env.sh`;
  - `--again`, a run of only the failed jobs: it can hide a chance failure;
  - a compile cache between runs: the largest saving left, but a wrong hit lets a lane pass.

## Design
**1. `tools/checks.sh <NNN-slug>`**, in the lanes container.
- **Before anything**, exit 2 unless: `git` works and `base_sha` is an ancestor of `HEAD`; the word list has a line; the log folder can be written; the ticket's
  file loads, sets `SCOPE`, has both functions and no unknown setting. Every `git` command's exit code is checked, here and later.
- **The list of tests** comes from the disk and from `git ls-tree` of `base_sha`, for each lane in the plan's `lanes:`. A test of the base that is gone fails, unless it
  is in `REMOVED_TESTS`. An `.expected` file without a test fails, in all five folders. A new test without an `.expected` file must be in `NO_EXPECTED`.
- **One queue** (`xargs -P`): a job per test, `regenerate.sh`, `tests/tools/run.sh` and each of `PACKAGES`. Order: PS3 emulator, switch-host, packages, big-endian,
  host. `JOBS` at once: given by the container script, else from `cpu.max`, else `nproc`, never above 6. `HOST_TIMEOUT=60` and `PS3_TIMEOUT=300`, as since 039;
  the lanes' own defaults do not change. A job has its own `TMPDIR` and log, always returns 0 to `xargs` (which stops at a 255), and writes its exit code to a file.
- **A test passed** when that file holds exactly `0` and its log has its own `PASS` line and `1 passed, 0 failed`. No file, or an empty one, is a failure.
- **Common checks**: unchanged expected and generated files, but for `CHANGED_EXPECTED`; `regenerate.sh`'s output; the four lists in `docs/translator.md`; equal expected files in
  `host` and `big-endian`, and in `switch-host` and `switch-ps3-emulator` (exception: `nxhello`); nothing written in the repo; build outputs; private words and
  email addresses in the files that `git` names, tracked and new (addresses: `third_party/` only in `starfall`, as in 042); scope, which always allows
  `docs/plan.md`, `.pipeline/backlog.md`, `.pipeline/summaries/`, `apps/versions.txt` and the ticket's folder.
- **`PACKAGES`** are built with plain `make pkg`, in a temporary folder: `.self`, `.pkg` and `.gnpdrm.pkg` exist, with the content id and title, and `unsupported: 0` for a
  translated program. `tools/package.sh` (045) is never called.
- **The end**: per lane `host: 54 passed (53 + 1), 16 by exit code only`; what `PS3_TESTS` left out; the scope; the three slowest jobs; each failed job's log and the
  command that runs it alone; `ALL CHECKS PASSED` or `CHECKS FAILED`.
- **The ticket cannot turn red into green.** Failures go to a file that only grows. The ticket's `checks.sh` holds settings and two functions, `ticket_before` and
  `ticket_after`; each runs in a subshell and must return 0. An `EXIT` trap prints `CHECKS FAILED` and exits non-zero unless the last line was reached.

**2. `tools/lanes-container.sh [--whole] [--logs <folder>] <command>`**, on the Mac (bash 3.2).
- Mounts: the worktree at `/src`; the shared `.git` read-only at its own path, or at `/src/.git` in the main checkout (both tried); the toolchain volumes read-only; the
  file named by `PRIVATE_WORDS`; the log folder, outside the repo, by default one per worktree, with the run before kept beside it.
- Small runs get 3 processors. `--whole` gets 6 and `JOBS=6`, and its container is named `ps3-homebrew-whole`: **the name is the lock**. A second run says who holds it and
  waits. Nothing is left behind when the container is gone, also after a KILL.
- `docker run` goes in the background with `--cidfile`; on INT, TERM or exit the script removes the container with that id. A run that did not get the name has no id, so it
  can never remove another's (tried). A holder in the state `Created`, or older than 90 minutes, is reported, never removed.

**3. The three lanes.** `big-endian-lane.sh`: the diff, no PID, `BE_CFLAGS` and `BE_LDLIBS` split but not expanded. `host-lane.sh`: no PID. `ps3-emulator-lane.sh`: always source
`ps3dev-env.sh`. Their arguments and last lines stay as they are.

**4. `tests/tools/run.sh`** runs every `tests/tools/*_test.sh`, 045's included. Two kinds of cases:
- fakes for the logic of `tools/checks.sh`: a small repo with fake lanes, a planted fault each;
- the real tools: per lane, a copy of a small test with a wrong `.expected` must fail. The Mac script's cases are run by hand, since the container has no docker.

## Acceptance criteria (testable)
- [ ] In the fake repo `tools/checks.sh` ends `ALL CHECKS PASSED`; with each of these faults it ends `CHECKS FAILED` or exit 2 and names the reason:
  - before the run: no `git`, a wrong `base_sha`, no word list, no log folder, no scope, an unknown setting, a missing function;
  - jobs: a failed test, a killed job, a return of 255 (later jobs still run), `PASS` with exit 1, exit 0 without `PASS`, an empty code file;
  - tests: a deleted one, a lone `.expected`, a new one without `.expected`, a changed expected file, an unequal pair;
  - repo: a file out of scope, one written by a test, a planted word, an address, a build output;
  - the ticket's file: `ticket_after` sets `fail=0`, calls `exit 0`, or returns 1.
- [ ] The real planted fault fails in each of the five lanes. Four cases fail with `base_sha`'s lanes and pass now: the big-endian diff, the same text twice for a signal,
      `BE_CFLAGS='-DGLO*'` kept as it is, a PS3 build with only `ppu-gcc` on `PATH`.
- [ ] `tools/lanes-container.sh`, from a worktree and from the main checkout: `git status` works, `.git` cannot be written, the word check does not hit it, and a failed run's logs can be
      read afterwards. A second `--whole` run waits, then runs. After TERM, or KILL and the container's end, nothing is left and the next run starts.
- [ ] `tools/checks.sh 046-shared-checks`, with `--whole`, ends `ALL CHECKS PASSED` with every test of the five lanes, all of `ps3-emulator` included.

## Files in scope
- new: `tools/checks.sh`, `tools/lanes-container.sh`, `tests/tools/run.sh`, `tests/tools/checks_test.sh`, `tests/tools/lanes_test.sh`, `.pipeline/templates/checks.sh`
- `tools/{host-lane,big-endian-lane,ps3-emulator-lane}.sh`
- `AGENTS.md`, `.pipeline/README.md`, `docs/{switch-toolchain,cross-toolchains}.md`

## Steps
1. The lane cases, run on the old lanes: they fail. The lane fixes. 2. `tools/checks.sh` with its cases. 3. `tools/lanes-container.sh`. 4. Template, docs, this ticket's
`checks.sh`. 5. One whole run.

## Order with the other tickets
It starts from `main` before 043 and waits for none of the others. 043 is merged into it before the last whole run, and `base_sha` is then that `main`. Whichever merges second merges `main`, sets its `base_sha` to that commit and runs its checks again.
- **044 first:** its new tests and changed expected files are then the base's; nothing is counted by hand.
- **046 first:** 044 keeps its old-style `checks.sh`, which still works, since the lanes' arguments and last lines are the same. In both cases it needs a mounted `.git`.
- **045:** `tests/tools/run.sh` finds its test by name, whichever comes first.
- While 044 or 045 is open, whoever starts `--whole` also takes the old lock folder by hand. The script does not know that path of one Mac.

## Edge cases
- `nproc` prints 8 whatever `--cpus` says. Six jobs took 2.6 of Docker's 3.9 GB. `JOBS` can be lowered if RPCS3 meets its limit.
- Files deleted but not committed; paths with spaces; `safe.directory`; `GIT_OPTIONAL_LOCKS=0`; empty lists under `set -u` in bash 3.2.
- A time limit met on a busy machine is a failure. Running the job alone explains it; only a whole green run counts.

## Lanes and checks
`PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 046-shared-checks'` ends `ALL CHECKS PASSED`, 0 failed in every lane.

## Checks for the owner
none
