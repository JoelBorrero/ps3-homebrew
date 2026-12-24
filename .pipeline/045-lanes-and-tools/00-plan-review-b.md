---
verdict: PLAN_CHANGES
round: 1
---
# 045, part B: plan review

The dangers under "Why" are real, and one shared script is the right answer. But the plan's own script would still miss a misspelt or deleted
test, would start too many jobs, and has no place for the logs that `--again` needs. Part B is also about twice as large as its gain.
0 blockers, 8 majors, 9 minors, 3 nits. Runs were made on 2026-12-24 on a busy machine, in small containers or on scratch copies.

## Checked and found right
- **Git, read-only.** With the shared `.git` mounted `:ro` at its own path, `git status`, `diff`, `ls-files` and `merge-base` work from a worktree
  (exit 0, or 1 for a real difference), with and without `GIT_OPTIONAL_LOCKS=0`. `safe.directory` was not needed on this machine.
- **No lane needs to write to `.git`.** The lanes' only `git` is `git apply`, in `generate.sh` of `xlat_starfall` and `xlat_breakout`, on a copy in
  the temporary folder. It worked in a folder that is no repo. `tools/build-sample.sh` makes its own clone.
- **The five chains.** 042's five logs give 1432, 1523, 1594, 1811 and 2369 s for the longest chain, against 1304 to 2173 s for perfect sharing:
  9 to 11% at most, as the plan says.
- **Compilers** already run under Rosetta. Only small SDK tools (`cgcomp`, `sfo`, `pkg`) go through QEMU. There is no switch to turn on.

## Majors

### M1. The queue switches off the check for a lone `.expected` file
"The faults above" (a lane run **without arguments** fails on it) against design step 3 (one lane call **per test**).
Run, on a scratch repo with `a.c` and `a_test.expected`, the lane called as the queue would: `PASS tests/host/a.c`, `1 passed, 0 failed`, exit 0. The program
prints something else than the file. Step 4 counts tests, not `.expected` files, so `tools/checks.sh` prints `ALL CHECKS PASSED`.
**Change:** `tools/checks.sh` makes this check itself, for all five folders, and it gets a planted fault. Also print how many tests compare
nothing: today 16 of 53 in `tests/host` and 7 of 38 in `tests/big-endian` have no `.expected` file (their exit code decides). A new one must be named by the ticket.

### M2. A deleted test passes
Design step 4, "counts from the disk". 042's script has the numbers written in it (`test "$n" = 53`, 38, 13, 11). In the new one a deleted or
renamed test disappears from the disk and from the queue together, and the counts agree. The scope check does not help when the ticket's scope covers the folder.
**Change:** list the tests of `base_sha` with `git ls-tree`. Each must still exist, unless the ticket names it in `REMOVED_TESTS`. The summary says
`host: 54 passed (53 + 1)`. Add the planted fault.

### M3. "As many at once as the container has processors" is 8, not 6 or 3
Design step 3. Run: in a container with `--cpus 2`, `nproc` prints 8 (`cpu.max` says `200000 100000`). `--cpus` limits time, not the number seen.
Scenario: eight heavy jobs in 6 processors. Six took 2.6 GB, so eight need about 3.5 of 3.9 GB, with other agents' containers beside them (0.5 to 0.7 GB each,
seen today). Jobs are killed or hit their limits.
**Change:** `tools/lanes-container.sh` passes the number (`JOBS=6`). Without it, `tools/checks.sh` reads `cpu.max`, then `nproc`, and never goes above 6.

### M4. The PS3 time limit is missing, and 60 s fails
Design step 3 names `HOST_TIMEOUT=60` only, and "Time limits stay as they are". `tools/ps3-emulator-lane.sh` has 60 s as its default, but 039 to 043 all
set `PS3_TIMEOUT=300`, and so did the planner's run (`pool.sh`). `sdlview_frames` needed 73 s in RPCS3 in the planner's own measurement (`out/sdlview_frames.brk`).
`hello_frames` and `basics3d_frames` also failed at that default, in the planner's run on a busy machine.
**Change:** set `PS3_TIMEOUT=300` in the queue, and say so. This also removes most of the reason for `--again`. Note that 043 went down to three groups
because "more at once and RPCS3 meets its time limit": its `saves_disk` timed out in a first run. Allow a smaller number of RPCS3 jobs at once.

### M5. `--again` cannot work as designed, and it hides chance failures
Three separate faults:
- **No logs.** The container runs with `--rm` and the listed mounts have no place for logs. `/var/tmp` ends with the container, so there is no `<log folder>`
  to give. The same loss hits every failed run: nobody can read why it failed.
- **The marks cannot be read.** `.devkitpro-source` lies beside `devkitpro/` in the volume, and the lanes mount only that subfolder. Checked: it is not visible at
  `/opt/devkitpro`. The image (GCC, QEMU, Python) and the variables of the run are not in the list either.
- **It turns red into green.** 043's fault appeared in 1 of 300 runs. With `--again` that run ends `ALL CHECKS PASSED`. `AGENTS.md` says to fix a failing check at the root.

Its value is one logged run of five (042's `full2.log`, one host test). M4 and 043 remove the known causes.
**Change:** cut it. Mount a log folder outside the repo (`--logs`, a fixed default per worktree) and print the command that runs one failed job alone. A
whole green run stays the only thing that prints `ALL CHECKS PASSED`.

### M6. In a worktree the private-word check always fails, on `.git` itself
Design step 5, taken from 042: `grep -rliEf "$WORDS" --exclude-dir=.git .`. In a worktree `.git` is a file that holds a path with a login name, and
`--exclude-dir` skips only folders. Run in this worktree with the real list: one hit, `.git`. The same with GNU grep and a planted word.
Scenario: every run from a worktree ends `CHECKS FAILED`, and someone "fixes" it by loosening the list. 043's `checks.sh` has this line too.
**Change:** search the files that git names (`git ls-files`, and `--others --exclude-standard`), or add `--exclude=.git`. Keep 042's rule for addresses: all
of `third_party/` is left out except `third_party/starfall` (two files of `third_party/switch-breakout` match).

### M7. A ticket's `checks.sh` can turn a failure into a pass
"A ticket's `checks.sh` becomes a short file that `tools/checks.sh` reads". It is sourced, so it shares every variable. Runs with a small model of the design:

| Ticket file | Result after a real failure, or as noted |
|---|---|
| `ticket_after` sets `fail=0` | `ALL CHECKS PASSED` |
| `ticket_after` calls `exit 0` | exit 0, no last line |
| `ticket_after` is misspelt or missing | with no other failure: `command not found`, then `ALL CHECKS PASSED` |
| its last command returns 1, without `bad` | with no other failure: `ALL CHECKS PASSED` |

**Change:** failures go to a file that only grows. Both functions must exist and return 0; a file that does not load is exit 2; an unknown setting is
exit 2. The two functions run in a subshell. An `EXIT` trap prints `CHECKS FAILED` and exits non-zero unless the last line was reached. Four planted faults.

### M8. The lock: signals, stale locks and where it lives
"`tools/lanes-container.sh`". Runs with bash 3.2 and real containers:
- **TERM to a script with `docker run` in the foreground does nothing** until the container ends: the trap waits. Lock and container stay.
- **TERM to the docker client** leaves the container running when its first process is `bash -c`: process 1 ignores it.
- **KILL to the client** leaves the container running. An agent's tool that hits its time limit may do this.
- An interrupt while the container starts left one in the state `Created`, which holds its name and never ends.
- **After any KILL or crash the lock stays for good**: the plan reports it and never removes it, so every agent then waits for a person.
- The plan does not say where the lock is. The agents of 043, 044 and 045 use `/private/tmp/claude-501/ps3-lanes.lock`; another path means no lock between them.

**Change:** let the container's name be the lock. `docker run --rm --name ps3-homebrew-whole` is atomic: a second run got a conflict (exit 125), and after the end of a
container whose client was killed, the next run started (exit 0). It cannot go stale while the container is gone. Run docker in the background and `wait`; on INT or TERM
do `docker rm -f` on the script's own name. Report a container in the state `Created`, or older than 90 minutes. Until 043 and 044 close, also take the old folder lock.

## Minors

- **m1. Checks of 042 that are lost.** Besides M2:
  - `recomp.py --vector-list`, `--lib-list`, `--nx-list` and `--sdl-list` equal the lists in `docs/translator.md`. 041 and 042 check all four, 040 three: make it a common check;
  - the 31 expected files that `tests/host` and `tests/big-endian` share are equal, and so are 10 of the 11 pairs of `switch-host` and
    `switch-ps3-emulator` (`nxhello` differs). 042 checked its own two pairs. Make it common, with `nxhello` as the named exception;
  - for a package that is "only built": `.self`, `.pkg` and `.gnpdrm.pkg` exist, with the content id, the title and `unsupported: 0`. Keep these for `PACKAGES`;
  - `tools/`, `engine/` and others unchanged: covered by the scope, if the summary prints the scope.
- **m2. The timing run cannot decide.** The same work took 1432 to 2369 s, and the possible gain is about 130 s. One run of each order says nothing, and costs
  about an hour of the whole machine. Change: cut the run. Keep the queue for its other merit: no chains to balance by hand in each ticket, and one result per
  test. `xargs -P` and one function are enough. Note that `xargs` stops when a job returns 255 (run: exit 124, later jobs never start), so the job function must always return 0 and write its code to a file.
- **m3. `rpcs3-run.sh` and process groups.** No group handling is needed. Run `timeout` in the background, pass TERM to it and `wait`: `timeout` passes it on (run: no child left after 1 s). In
  a container that ends, the fault does not matter at all.
- **m4. Fakes prove the script, not the tools.** They cannot show M3, M6, a read-only `.git`, RPCS3's last line, or a signal to docker. Change: keep fakes for the logic of
  `tools/checks.sh`, and add one real planted fault per lane (a copy of `lane_selftest` with a wrong `.expected`) and one real start of `lanes-container.sh`, stopped by TERM.
- **m5. The base run.** "With `base_sha`'s tools every case fails" cannot hold for the git fault: `base_sha` has no `tools/checks.sh`. Use 042's script for it, or leave it out.
- **m6. The main checkout.** There `.git` is a folder inside the worktree mount, so it is writable at `/src/.git` whatever the second mount says. Mount it
  read-only there too.
- **m7. 043 and 044.** The plan speaks only of older tickets. 043's `checks.sh` runs as it is, with M6's fault. 044 changes expected files and adds tests, and its plan names no
  script. Change: say that 043 and 044 merge first and keep the old style, and that part B then starts from the new `main`. The lane fixes do not break old scripts: the last lines stay the same, and today no
  `.expected` file is alone.
- **m8. Files that every close changes.** `docs/plan.md`, `.pipeline/backlog.md` and the summary were in 042's and 043's scope by hand. Make them part of the common scope.
- **m9. Exit code or `PASS`.** Ask for exactly `0` in the code file: a full disk leaves it empty. Create the log folder before the first job, and stop with exit 2 when that fails.

## Nits
- `mv -T` is GNU only. That is fine in `rpcs3-setup.sh` (Linux only) and in `devkitpro-volume.sh`, where `mv` runs inside the image. Say so.
- "Ten slowest jobs": three are enough.
- Slowest first needs no table of times: the order of `pool.sh` (PS3, switch-host, packages, big-endian, host) does it.

## Is there a larger, safe saving?
Not a large one. Within one run the same translated C is made two or three times. Starfall's took 60 s (96 s of processor time) and `sdlview`'s 14 s here, so sharing it saves
an estimated 4% of 10,300 s. It is not worth a new way to be wrong. Packages are 10%: build only those the ticket changes (`PACKAGES` does this). The rest is `guest.c`, which
differs between the test and the normal build. So the real saving is fewer whole runs: one test at a time while working, and a whole run at the end.

## What to cut or put off
- Cut: `--again` with its hashes (M5), the timed runs (m2), the run of 042's order "as a second opinion".
- Put off to the backlog: `rpcs3-setup.sh`, `devkitpro-volume.sh`, `rpcs3-run.sh`, `build-sample.sh`. They run once per machine or by hand, and none can let a lane pass.

**The smallest version that removes the dangers and saves time:**
1. `tools/checks.sh`: git must work, tests against `base_sha`, lone `.expected` files, the queue, the common checks, M7's guards.
2. `tools/lanes-container.sh`: mounts, log folder, job number, the container's name as the lock.
3. `big-endian-lane.sh` (the diff, no PID, `BE_CFLAGS`), `host-lane.sh` (no PID) and `ps3-emulator-lane.sh` (always source the environment).
4. `tests/tools/run.sh` for `tools/checks.sh`, with one real planted fault per lane. The template, `AGENTS.md` and `docs/switch-toolchain.md`.

The old package that `make -j pkg` keeps is fixed in part A, so it does not wait for this.

## Verdict
Go ahead in the smaller version, once M1 to M8 are folded in, after 043 and 044 are merged.
