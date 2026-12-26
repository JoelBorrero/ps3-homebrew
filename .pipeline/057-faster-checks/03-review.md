---
verdict: APPROVE
round: 1
---
# Code review

0 blockers, 0 majors, 2 minors, 4 nits. I found no case that the old run fails and the new run wrongly passes. The complete run is still to be made.

## Lanes run again
The lanes and the ticket's own `checks.sh` were not run, as asked: they belong to the complete run after this review. All runs below were in scratch clones, in a container with 3 processors.
- The real `tools/checks.sh` with a throwaway ticket (`lanes: none`), `JOBS=6`, packages `hello` and `capture`, 053's old `generate.sh` planted, and more tests of mine beside it for a part of
  the time: `CHECKS FAILED`, exit 1, as it must.
  - `package/capture: exit 1` after 62 s. The log says `-j3 forced in submake`.
  - The second failure is right too: the planted file belongs to a test whose lane this ticket does not run.
  - `tools tests: 4 passed (4 on the disk)`, all four beside each other: `small_tools` 153 s, `checks` 334 s, `lanes` 337 s, `package` 450 s. `regenerate` 177 s, `hello` 44 s.
- No emulator test was run by itself. `lanes_test.sh` runs its own short ones, and they passed.

## Plan conformance
- Acceptance criteria met: all but the ticket's own run, which is open.
- Out-of-scope changes: none.
- Owner's checks: none.

## Old run fails, new run passes?
**The queue**, with the real script in the fake repo of `checks_test.sh`:

| Tried | Result |
|---|---|
| Names with a space (also first), `'`, `"`, `$`, `` ` ``, `{}`, `*`, `\`, `&`, `#`, `~`, a second dot | each ran and passed, each with its own log |
| A name with a leading dash, or with a line end | fails the run, by its name |
| A folder or a dead link named `*_test.sh` | fails |
| A file added, removed, renamed or emptied, before or after its own job | fails, always. When its job had already passed, only the comparison of the repo's files sees a removed or emptied file |
| Disk full while a command file is written | exit 2. For a package that is not the last one the write error is missed there, but the file is empty and the job fails (exit 1) |

Two jobs cannot get the same name after `/` becomes a dot: no lane has a dot in its name, and a double would stop at `mkdir`.

**The results**
- These fail: a false `tools tests:` line, `1 passed, 1 failed` with exit 0, a line on stderr after the last line, a last line without a line end, and `run.sh` killed by its test.
- A line that a background process writes after the end is not seen. That is harmless.
- Every failing job goes to `failed_jobs` once and never to `passed_jobs`.

**The packages**, old way against new way, for `hello`, `kart` and `sdlview`:
- The list of files is the same for all three. The ELF of `hello` and of `kart` is byte for byte the same.
- `sdlview`'s ELF and generated C differ. The build folder has another path, and `apps/sdlrender/Makefile` says that build paths are in them. I did not trace each byte.
- The rest that differs is the Makefile, the `.d` and `.map` files, and the signed files and packages.
- A `make` that is killed gives exit 1 and no kept folder. A `mv` that fails gives exit 1.
- `--keep` refuses an empty name, a folder that is there, and a dead link.
- The owner's way: only `build()` changed, and only for `--keep`. `package_test.sh` passed whole. On the Mac's bash 3.2 the file parses and the refusals work. I made no package for the owner.

**`run.sh`:** the same name twice runs twice. `--` and `./one_test.sh` are unknown names and fail. No test at all fails.

**The printed commands:** one of each kind of lane, a tools' test with a quote and a space, and a package, each run alone after the run. All worked, with the fake lanes. Capture's worked with the real
`package.sh`: it showed the planted fault. `regenerate`'s was not run; it did not change.

## My planted faults
| Fault | Caught by |
|---|---|
| `TEST_JOBS=1` lost from the command | `tools_tests` |
| The last job of the queue is lost | `jobs`, `green` |
| A job counts as passed before its result is read | `tools_tests`, `packages` |
| The package's files are not looked at | `packages` |
| Another version than 01.00 | `packages` |
| `run.sh` always exits 0 | `run_sh`, `tools_tests` |
| **One `ps3-emulator` test is lost from the queue** | **nothing** (minor 1) |
| **`-j3` becomes `-j1`** | **nothing** (minor 2) |
| `PS3_TIMEOUT=300` lost from the command | nothing (nit) |
| The line before the last may say `1 failed` | nothing (nit) |
| The last line may go on after `tools tests: 1 passed` | nothing (nit) |
| `package.sh` ignores a failed `mv` | nothing in `package_test.sh`. `checks.sh` would then miss the files and fail |

## Findings
### [minor] A lane's test that is lost from the queue still passes the run, and the test for it is blind for `ps3-emulator`
- Where: `tools/checks.sh:381` (the check at the end) and `tests/tools/checks_test.sh:180`
- Failing scenario: a later change of the queue drops `ps3-emulator/p`. The run ends `ALL CHECKS PASSED`; only the count `1 passed (2 + 0)` tells. `checks_test.sh`'s case `green` passes too: it looks for
  `ps3-emulator: 2 passed (2 + 0)`, and the line `switch-ps3-emulator: 2 passed (2 + 0)` holds that text. I planted it: 1 passed, 0 failed.
- How likely: low. Nothing loses a test today, and the old run has the same gap. But this is the last guard, and M1 closed the same gap for everything else.
- Suggested fix: here, it is small. Add lane jobs that passed to `passed_jobs`. In the check at the end, also go through `on_disk` for each lane of the plan, without what `PS3_TESTS` leaves out. About 8 lines.
  I tried it: nine cases of `checks_test.sh` pass, and the planted fault gives `ps3-emulator/p: no job of this run passed it`. Add a lane's test to `case_not_in_the_queue`. The backlog is acceptable too.

### [minor] The case for `-j` also accepts `-j1`
- Where: `tests/tools/package_test.sh:263`
- Failing scenario: the plan says that packages get fewer compilers if an emulator comes near its limit. Somebody writes `-j1` in `package.sh`. Nothing runs side by side any more, so faults that need
  that are not seen, and `only_under_j` still passes, because `MAKEFLAGS` then holds `-j1`. I planted it: 2 passed, 0 failed.
- Suggested fix: match `*--jobserver*` in place of `*-j*`; check it with `-j1` and `-j3`.

### [nit] Checks of lines that no case proves
- Where: `tools/checks.sh:373`
- No case has a tools' test that says `1 passed, 1 failed` and exits 0. The script catches it today. One more file in `case_tools_tests` would keep it so.
- No case looks for `PS3_TIMEOUT=300` in the printed command. That is older than this ticket.

### [nit] The comment of `case_tools_tests` is old
- Where: `tests/tools/checks_test.sh:294`. It says `run.sh leaves one out`; the case now has six faults.

### [nit] The template does not name all programs that can be a package
- Where: `.pipeline/templates/checks.sh:14`. Through `package.sh` a program of `tests/ps3-emulator` works as well, such as `xlat_cthreads`, which has a row in `apps/versions.txt`. The old script could not build it.

### [nit] A build that fails only without `-j` is no longer seen
- Where: `tools/package.sh`, `make_here -j3 pkg`. The owner's packages are built with `-j3` too, so this is the right side to test. No such program is known.

## Docs and size
`AGENTS.md`, `docs/toolchain.md` and the template say what is true, but for the nit above. Nothing in the change is unneeded. The private word list has no match in the changed files.

## Still open
- The complete run, the gain in time, and the emulator's times with 6 jobs.
- `starfall_frames` beside two packages built with `-j3`.
