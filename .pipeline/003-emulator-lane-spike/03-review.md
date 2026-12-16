---
verdict: CHANGES_REQUESTED
round: 1
---
# Code review

## Lanes run again
- ticket checks: `PRIVATE_WORDS=<list> bash .pipeline/003-emulator-lane-spike/checks.sh` - exit 0, tail of output:
  ```
  ALL CHECKS PASSED
  ```
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` (twice in parallel from the repo root) - both ended
  `PASS tests/ps3-emulator/lane_selftest` / `ps3-emulator lane: 1 passed, 0 failed`, exit 0.
- `bash tools/rpcs3-run.sh <rsxtest.self> 8` with the real RPCS3 ended `rpcs3: timeout`; no RPCS3 process was left
  running afterwards.
- After all runs no `rpcs3-run.*` folder was left in `/var/tmp`.
- Adversarial probes used fake RPCS3 programs in fresh `/var/tmp` folders (details in the findings).

## Plan conformance
- Acceptance criteria met / missed: all met as written, and the checks pass. The findings below are bugs the checks do
  not cover.
- Out-of-scope changes: none seen. The diff touches only the files in scope.
- Owner's checks: none in the plan.

## Findings
### [major] TTY end marker glued to the last line when the guest's output has no trailing newline
- Where: `tools/rpcs3-run.sh:126-128` (`cat TTY.log` then the end marker), read by the awk at `tools/ps3-emulator-lane.sh:68`.
- Failing scenario: fake RPCS3 whose `TTY.log` is `line1\nlast-no-newline` (no final newline; a guest that ends with
  `printf("done")` does this). Output was `last-no-newline--- end TTY ---`. The lane's awk only stops at a line that is
  exactly the end marker, so the glued line and the `rpcs3: ok` line land in "actual" and a correct test fails with a
  confusing `(output)` diff. A guest line that is itself `--- end TTY ---` also cuts the output short (probe: `a`, marker,
  `b` printed two end markers).
- Suggested fix: after `cat`, print a newline when the file does not end with one (for example
  `[ -s f ] && [ -n "$(tail -c1 f)" ] && echo`). Decide and document whether a missing final newline is compared
  as given or normalised. Optionally emit the TTY with a prefix per line, or write it to a file the lane reads directly
  instead of parsing stdout.

### [minor] A failed `mktemp` makes the run script write into `/config` and `/cache`
- Where: `tools/rpcs3-run.sh:22-24` (`dir=$(mktemp -d ...)`, no check; only `set -u`, no `set -e`).
- Failing scenario: `mktemp` fails (full or read-only `/var/tmp`; probed with a failing `mktemp` stub). `dir` is empty,
  the script runs `mkdir -p /config/rpcs3`, writes `/config/rpcs3/config.yml`, runs RPCS3 with `XDG_CONFIG_HOME=/config`
  and ends `rpcs3: ok`. The probe left `/config/rpcs3/config.yml` on this machine (I was not allowed to remove it; the
  main session should `rm -r /config`).
- Suggested fix: `dir=$(mktemp -d /var/tmp/rpcs3-run.XXXXXX) || die "cannot make a run folder under /var/tmp"` and `[ -n "$dir" ]`.

### [minor] `seconds` of `0` disables the timeout
- Where: `tools/rpcs3-run.sh:14-15` (accepts any digits), `:124` (`timeout -k 5 0`).
- Failing scenario: `PS3_TIMEOUT=0 bash tools/ps3-emulator-lane.sh` or `rpcs3-run.sh x.self 0` with a program that never
  exits: GNU `timeout` treats 0 as "no limit", so it hangs forever (probe: still running when an outer 8 s timeout killed it).
- Suggested fix: reject `0` (`[ "$secs" -ge 1 ]`) with exit 2.

### [minor] The script's own exit codes collide with RPCS3's
- Where: `tools/rpcs3-run.sh:131-141`, `tools/ps3-emulator-lane.sh:59-64`.
- Failing scenario: RPCS3 itself exiting 3 (probe) prints `rpcs3: failed (exit 3)` and exits 3, which the lane reports as
  `FAIL (firmware)`. RPCS3 exiting 2 or 124 is likewise confused with "usage/not found" and "timeout" (124 is mapped
  to timeout even when RPCS3 returned it, though that is the documented rule).
- Suggested fix: have the lane decide from the last line of the run output (`rpcs3: firmware missing`) instead of the
  exit code, or map RPCS3's own exit codes to a reserved range.

### [minor] The lane's default test folder is relative to the current directory
- Where: `tools/ps3-emulator-lane.sh:14`.
- Failing scenario: `bash /path/to/repo/tools/ps3-emulator-lane.sh` from any other folder ends
  `no tests found in tests/ps3-emulator`, exit 2 (probed). AGENTS.md shows the command as run from the repo root, so this
  is only a robustness gap.
- Suggested fix: `TESTS_DIR=${PS3_TESTS_DIR:-$here/../tests/ps3-emulator}`.

### [minor] SIGTERM to the script leaves RPCS3 running; concurrent setups can nest the install
- Where: `tools/rpcs3-run.sh:123-124`; `tools/rpcs3-setup.sh:104` (`mv "$root" "$dest"`).
- Failing scenario 1: `kill -TERM <pid of rpcs3-run.sh>` (not the process group, as a CI cancel can do): the run folder
  was removed, but the child `sleep 30` of the fake RPCS3 kept running (two orphans in the probe). Ctrl-C, which signals
  the whole group, is fine.
- Failing scenario 2 (from reading, not run): two `rpcs3-setup.sh` starts at once both pass the `[ -e "$dest" ]` test; the
  second `mv` then moves its folder inside the first one's `rpcs3/` (as `rpcs3/squashfs-root`).
- Suggested fix: 1) `trap 'kill 0' TERM` or run `timeout` with `--foreground` off and forward TERM; 2) `mv -T` (fails when
  `dest` exists) and treat that failure as "already installed" if the stamp matches.

### [nit] Test folder names with a space fail in `make`
- Where: `tests/ps3-emulator/lane_selftest/Makefile` (PSL1GHT's rules, `make[1]: .../my: No such file`).
- Failing scenario: a test folder `my test` fails `(build)` (probed). Fine to leave; say "no spaces in test folder names"
  in `docs/rpcs3.md`, "How the lane works".

### [nit] Two claims in `docs/rpcs3.md` have no evidence in the ticket
- Where: `docs/rpcs3.md:103,107` (Limits): "RPCS3 compiles the program's code with LLVM before running it" and "(the `.fake.self` is
  not used either)". Neither was observed in a report or check; the plan only says `.elf` crashes and `.self` works.
- Suggested fix: drop them, or say "probably" / test `.fake.self` once.

### [nit] The lane compares leniently on the final newline
- Where: `tools/ps3-emulator-lane.sh:68-69`.
- Scenario: once the first finding is fixed, a guest that ends without `\n` and an `.expected` with a final newline pass.
  State the rule in the docs.

## Checked and fine
- Self-test: reads `0x01020304` through its bytes (`01 02 03 04`, big-endian), prints the sizes of all seven types and
  char signedness (unsigned on PPU), is single-threaded, flushes and calls `sysProcessExit(0)`. Output is identical
  across runs; `.expected` matches the real run.
- Firmware-missing is read only from RPCS3's own output file and only on a non-zero exit (fake that wrote it to the TTY
  gave `rpcs3: ok` in the checks). 124 and 137 both give timeout. No leftovers in `/var/tmp` after normal, timeout and
  SIGTERM runs. Two parallel lanes both passed (separate `mktemp` folders). A real `timeout` run left no RPCS3 process.
- Paths with spaces work in `rpcs3-run.sh` (checks cover it). `AGENTS.md` and `docs/third-party.md` match the plan; the
  Toolchain section has 5 non-empty lines.
