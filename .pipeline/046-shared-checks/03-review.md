---
verdict: CHANGES_REQUESTED
round: 1
---
# Code review

1 blocker, 2 majors, 6 minors, 4 nits. The whole run is still open, and with the blocker it cannot pass.

## Lanes run again
- host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator, whole: **not run**. `tools/checks.sh 046-shared-checks` waits for 043 (open).
- `TEST_JOBS=3 bash tests/tools/lanes_test.sh`, the real tools, in a container of 3 processors: `lanes test: 9 passed, 0 failed`, in about 10 minutes on a busy machine.
- Faults of my own in the fake repo of `checks_test.sh`: see "Planted faults".
- `checks_test.sh`, all 68 cases, on a copy of `tools/checks.sh` with 12 faults planted at once: `checks test: 68 passed, 0 failed`. None was caught.
- `tools/lanes-container.sh`, small runs with real containers, from this worktree and from a clone whose path has a space: `git status` works, `.git`, the shared
  `.git` and `/opt` cannot be written, the command's exit code comes back. TERM: exit 143, nothing left.

## Plan conformance
- Acceptance criteria: 1 is met for the plan's faults, but not its goal ("a tool's mistake never ends in `ALL CHECKS PASSED`"): see the majors. 2: the lanes pass their 9 cases; the four faults
  were not run again on `base_sha`'s lanes. 3: see "Lanes run again"; the cases with `--whole` were not repeated, because 044 held the machine. 4 is open.
- Out-of-scope changes: none.
- The lane fixes, by reading: same arguments and last lines, no check weaker, and 042's old-style `checks.sh` finds what it asks for. No old-style script was run.
- Deviations: reasonable. A new log folder for each run is better than the plan's.
- 042's checks: none of the common ones is lost, but for private words in files that git ignores (042 searched them too). They are never committed.
- Owner's checks: none.

## Findings
### [blocker] An early exit deletes the folder that `WORK` names, and so every whole run fails
- Where: `tools/checks.sh:16`, with `:54` and `:251`
- Failing scenario: the EXIT trap does `rm -rf "$WORK"`, but `WORK` is first set at line 54. Before that it is the caller's variable. Two results, both run:
  - `WORK=<any folder> bash tools/checks.sh` (no ticket named) prints the usage and deletes that folder with all it holds.
  - Line 251 exports `WORK` to the jobs. The job `tests-tools` runs `checks_test.sh`, whose cases `logs_missing`, `logs_used`, `logs_in_repo` and others end before line 54.
    They delete the **outer** run's work folder. In a fake repo with the real `checks_test.sh logs_missing` as its tools test, every job that started later ended
    `no exit code: it was killed or never ran`, then `git diff failed`, `CHECKS FAILED`, exit 2.

  The report did not see it because its trial on the real tree had a stand-in for `tests/tools/run.sh`.
- Suggested fix: set `WORK=` and `L=` before the trap. Add a case with `WORK` set to a folder that must survive, and one with a nested run.

### [major] A new test that never ran ends in `ALL CHECKS PASSED`
- Where: `tools/checks.sh:182` and `:186`
- Failing scenario, both run:
  - The plan says `lanes: big-endian`, and the ticket adds `tests/host/new.c`, which fails. Exit 0, `ALL CHECKS PASSED`, and no line names the host lane or the test.
  - `PS3_TESTS=(p)`, and the ticket adds the failing `tests/ps3-emulator/n`. Exit 0; only `left out by PS3_TESTS: n q` in a line above.
- Suggested fix: a test that is new or changed since `base_sha` must be in the queue, else `bad`. At the end also name the lanes that were not run.

### [major] A deleted test of the tools passes
- Where: `tools/checks.sh:159` (only the five lanes are compared with the base), `tests/tools/run.sh:10`
- Failing scenario, run: the base has `tests/tools/foo_test.sh`, the scope is `tests/*`, and the file is deleted. Exit 0, `ALL CHECKS PASSED`, nothing said. The same would
  happen to `checks_test.sh`, which guards this script. It is M2 of the plan review, for the sixth test folder.
- Suggested fix: compare `tests/tools/*_test.sh` with the base too, under `REMOVED_TESTS`.

### [minor] A `base_sha` that is the ticket's own commit hides every change
- Where: `tools/checks.sh:66`
- Failing scenario, run: a commit deletes `tests/host/b.c` and adds a file outside the scope; `base_sha` is then set to `HEAD`. Exit 0, `ALL CHECKS PASSED`. This ticket's own plan
  changes `base_sha` after a merge, so the mistake is near.
- Suggested fix: ask that `base_sha` is also an ancestor of `origin/main`, or print a warning when it equals `HEAD`.

### [minor] A lane named twice runs twice, and the last result wins
- Where: `tools/checks.sh:105`
- Failing scenario: `lanes: host, host` is accepted (run: two `host: 3 passed` lines). Both jobs of a test write the same `.rc` file (read, not run), so a chance failure of the first is lost.
- Suggested fix: exit 2, as for a package named twice.

### [minor] Private words that the search does not see
- Where: `tools/checks.sh:334`
- Failing scenario, run: a new symbolic link whose target holds a private word (git commits the target's text) passes. So does every word when the list has Windows line
  ends. The list in use has none. Names of files are a known gap in the report.
- Suggested fix: search the names and link targets as text too; refuse a list with a carriage return.

### [minor] Tests on the disk that are not listed, or not compared
- Where: `tools/checks.sh:170` and `on_disk`
- Failing scenario, run: `tests/ps3-emulator/stray.c` is not run and not named. A folder `tests/host/z.c/` with `z.expected` counts as compared, but `host-lane.sh` looks
  for `z.c.expected`, so nothing is compared.
- Suggested fix: anything in a lane's folder that is neither a test nor its `.expected` is `bad`; strip `.c` only from files.

### [minor] A killed docker client leaves the container running
- Where: `tools/lanes-container.sh:69` (`client` is emptied after `wait`)
- Failing scenario: run with a real container: after KILL to `docker run`, the script ended with 137 and its container still ran. With `--whole` it keeps the name
  until its work ends (up to an hour), though its script is gone. With a stand-in `docker`, QUIT to the script does the same.
- Suggested fix: in `clean`, remove the container whenever its id is known and it still exists.

### [minor] Faults in the tools that `tests/tools` does not catch, and its cost
- Where: `tests/tools/checks_test.sh`
- Failing scenario: these 12 faults in `tools/checks.sh`, all at once, still give `68 passed`: changed expected files are looked for only in `host`; changes in
  `tests/translator/generated` are not looked at; `HOST_CC` and `HOST_TESTS_DIR` stay set; the guard that turns an early exit 0 into 1 is gone; errors of `grep` in the word search,
  a queue that stops early, `recomp.py` failing or printing nothing, a lane without tests, the content id of `.gnpdrm.pkg`, a package named twice and the limit of 6 jobs are not checked.
- Cost: with `TEST_JOBS=1` and 3 processors on a busy machine, `green` took 42 s, `job_fails` 31 s, `logs_missing` 5 s. By that, 68 cases one at a time take
  roughly 25 minutes in every ticket's whole run (an estimate, not a run), about as long as 042's whole run (1432 to 2369 s for its longest chain).
- Suggested fix: a case for each, first the changed expected file in a lane other than `host`. Merge cases that only die early.

### Nits
- `tools/checks.sh:334`: a file that git ignores but a build needs (`engine/gen.h`) and `git update-index --assume-unchanged` both pass (run). 042 had the same gaps.
- `tools/lanes-container.sh`: log folders of old runs are never removed.
- `tools/lanes-container.sh`: a folder with a comma in its path breaks `--mount` (read, not run). It stops with docker's error, so it is safe.
- `host` now has 60 s for each test; 042 left it at 10 s. The plan says so.

## Planted faults
| Fault | Result |
|---|---|
| `WORK` set by the caller; a nested run | **not caught** (blocker) |
| New failing test in a lane the plan does not name; new PS3 test left out | **not caught** (major) |
| Deleted tools test | **not caught** (major) |
| `base_sha` = `HEAD`; lane twice; link target; Windows line ends; stray `.c`; folder named `z.c` | **not caught** (minor) |
| Word in a file name; ignored header; `--assume-unchanged` | **not caught** (known gap, nits) |
| `ticket_after` kills its shell; new `.expected` that git ignores; `SCOPE` that is no list | caught |
| `false` in the middle of `ticket_after` | not caught; the template says so |

## Open
- The whole run, after 043 and the blocker's fix.
- A full disk was not tried to its end. My case for it wrote without a limit to Docker's disk and I stopped it; the coordinator was told. By reading, a disk that stays full
  ends in exit 2, because `git diff` cannot write.
- Not run again: two real `--whole` runs at once, KILL to the script itself, and a real holder in the state `Created`. The report says they pass.
