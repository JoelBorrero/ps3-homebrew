---
verdict: APPROVE
round: 2
---
# Code review

Every accepted finding of round 1 is closed. 1 new minor finding, 2 nits. The whole run is still open.

## Lanes run again
- host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator, whole: **not run**. `tools/checks.sh 046-shared-checks` waits for 043.
- `bash tests/tools/checks_test.sh`, unchanged, 3 processors, 3 cases at once: 23 of 24 passed in 184 s, in a container whose `/tmp` I had made a memory disk to limit its size.
  `memory_disk` failed there, because it needs a `/tmp` that is not one. With a normal `/tmp`, as in `tools/lanes-container.sh`, it was run alone and passed.
- My faults of round 1, and new ones, in the fake repo of `checks_test.sh`: see "Old findings" and "New faults".
- 16 faults in `tools/checks.sh`, planted one at a time: see "Faults in the script".
- `tools/lanes-container.sh` with a stand-in `docker`, on the Mac with bash 3.2: TERM, HUP, INT and QUIT to the script, KILL and TERM to the client: the container is removed each time.
  No real container was used for this in round 2; the report says it was tried with real ones.
- `lanes_test.sh` was not run again. Between the rounds only its default of `TEST_JOBS` changed, and the three lane scripts are the same.

## Plan conformance
- Acceptance criteria: 1 to 3 are met. 4 is open.
- Out-of-scope changes: none. The memory disk for `saves_disk` was asked for by the coordinator.
- Owner's checks: none.

## Old findings
| Finding of round 1 | Now | How it was tried |
|---|---|---|
| Blocker: the caller's `WORK` | closed | A folder named by `WORK`, `L`, `made`, `made_memory`, `logs`, `repo` or `T` survives a start without a ticket |
| Blocker: the nested run | closed | The real `checks_test.sh start_words_and_logs` as the fake repo's tools test: it passes, and every job after it runs with exit 0 |
| Major: new test in a lane the plan does not name | closed | caught, and the end says `host: NOT RUN` |
| Major: new test left out by `PS3_TESTS` | closed | caught; also when only a helper file of a left-out test changed |
| Major: deleted tools test | closed | caught |
| `base_sha` = `HEAD` | closed | caught, exit 2 |
| Lane named twice | closed | caught, exit 2 |
| Private word in a link target, in a file name; list with Windows line ends | closed | caught, all three |
| Stray `.c` in a PS3 lane; folder `z.c` with `z.expected` | closed | caught, both |
| Killed docker client | closed | container removed, exit 137 |
| 12 faults not caught, and the cost | closed | see below; the suite has 24 cases for 68, and by comparing the two files no old fault is missing |
| Old log folders | closed | `AGENTS.md` says where they are |

## New faults
- Caught: a test that is a link; a test of the base replaced by a link; an empty test folder; a link made, or pointed elsewhere, by a test during the run.
- Not caught: a new test with a quote in its name (the finding below).

## Faults in the script
- Caught, each by its own case: expected files compared only in `host`; errors of `grep` ignored; the guard against an early exit 0; the content id of `.gnpdrm.pkg`; a queue that
  stops; `HOST_CC` left set; a new test that does not run; `base_sha` not on `origin/main`; the memory folder left behind; the memory disk given to every PS3 test; exit codes ignored;
  a deleted tools test; `WORK` and `L` exported to the jobs; the names not emptied before the trap.
- The exact fault of round 1 (the caller's `WORK` kept, and removed by the trap) is caught too: `the caller's folder is gone`.
- Not caught: the trap removes `$WORK` instead of `$made`. Alone it is harmless, because `WORK` is emptied first and then holds the same folder.

## What is new in round 2 (read)
- **Code that deletes.** `checks.sh` removes only folders that this run's `mktemp` made, and a job's own `TMPDIR` below them. `lanes-container.sh` removes only the container
  whose id is in this run's `cid` file, and its own new log folder when there was no container.
- **The memory disk.** 64 MB, only for `ps3-emulator/saves_disk`. Without a `tmpfs` at `CHECKS_MEMORY` the run stops with exit 2 and says so. It is removed after a killed job.
- **Merged cases.** The list of failures must be exactly the expected one, which is stricter than before.

## Findings
### [minor] A new test with a quote in its name is not seen as new
- Where: `tools/checks.sh`, the lists `base`, `touched.diff` and `touched.new` (`git` without `-z`)
- Failing scenario, run: `lanes: big-endian`, and the ticket adds the failing `tests/host/a"b.c`. Git prints the name in quotes, so it matches nothing. Exit 0, `ALL CHECKS PASSED`; only
  `host: NOT RUN` is printed. The same holds for a backslash. No file in the repo has such a name, so it needs no third round.
- Suggested fix: `-z` and `mapfile -d ''`, as the other lists do.

### Nits
- `tools/lanes-container.sh`, line 5: one comment line is about 190 characters long.
- `tests/tools/checks_test.sh:259`: `memory_disk` takes a folder in `/tmp` for one that is not on a memory disk. Where `/tmp` is a `tmpfs` the case fails (run). It fails
  loudly, and the lanes container is not such a place.

## Open
- The whole run, after 043 is merged and `base_sha` is that `main`.
- Not run by me: two real `--whole` runs at once, KILL to the script, a holder in the state `Created`, and `saves_disk` itself on the memory disk. The report says they pass.
- A full disk was not tried. By reading, it ends in exit 2, because `git diff` cannot write.
