---
verdict: APPROVE
round: 1
---
# Code review

## Lanes run again
- big-endian: `bash tools/big-endian-lane.sh` - `PASS tests/big-endian/lane_selftest.c`, `big-endian lane: 1 passed, 0 failed`, exit 0.
- checks: `PRIVATE_WORDS=<private list> bash .pipeline/004-switch-and-cross-toolchains/checks.sh` - `ALL CHECKS PASSED`.
- setup: `bash tools/cross-setup.sh` - `cross: already installed`, exit 0.
- Probes (scratchpad `t004/review2`): a test path with a space passes; `BE_CFLAGS='-DX="a b"'` is split on the space and fails the build (documented split, not a defect); `abort()` gives `FAIL ... (exit 134)`; a program writing to stderr and stdout compares both against `.expected`.
- Doc claims re-checked: all five package versions match `dpkg-query`; GCC 13.3.0 and QEMU 8.2.2; `_CALL_ELF 1`, `long double` 16 bytes and 106-bit mantissa for `powerpc64-linux-gnu-gcc`; `qemu-user` 63,951 KiB; `du` 58,864 and 35,728 KiB; 64 packages from `apt-cache depends --recurse`. Licences in `docs/third-party.md` match the `copyright` files (GPL-2 for QEMU with LGPL, BSD and MIT parts; LGPL 2.1 with GPL-2 and BSD parts for glibc; GPL for the gcc packages).

## Plan conformance
- Acceptance criteria met / missed: all met as far as can be checked here. The real install path (apt doing work, non-root `sudo -n env ...`) is covered only by the fakes in checks.sh, as the report says; reading the code, the guard order (host, os-release, dpkg skip, root/sudo, update, install) is right and the skip path makes no network call.
- Out-of-scope changes: none. Only the six planned files changed; no binaries or build output.
- Owner's checks: none; nothing pending.

## Findings
### [minor] A signal-killed test prints a bash job message into the lane output
- Where: `tools/big-endian-lane.sh:63`
- Failing scenario: a test calls `abort()` (or segfaults under QEMU). Bash prints `big-endian-lane.sh: line 42:  <pid> Aborted  timeout -k 5 ...` to stderr before `FAIL ab.c (exit 134)`. The PID changes on every run, so the lane's output is not repeatable for that case, against the doc's "its output is the same on every run".
- Suggested fix: run the QEMU line in a subshell with its stderr redirected (`( timeout ... ) 2>/dev/null`), or wrap it in `{ ...; } 2>/dev/null`. The program's own output is already in `$W/out`.

### [minor] `FAIL (output)` shows no difference
- Where: `tools/big-endian-lane.sh:70`
- Failing scenario: an `.expected` mismatch (for example the program also wrote to stderr, which is merged into the compared output, or a missing trailing newline) prints only `FAIL x (output)`. The author cannot see why without rebuilding by hand.
- Suggested fix: on mismatch print `diff "$exp" "$W/out" | sed 's/^/    /'`, and say in the doc that stderr is part of the compared output (it is merged at line 63 but the doc only says "the program's output").

### [nit] `BE_CFLAGS` and `BE_LDLIBS` are glob-expanded as well as split
- Where: `tools/big-endian-lane.sh:56`
- Scenario: a value with `*` expands against the current directory. No real use case; the doc says "split on spaces", so the behavior is just undocumented.
- Fix: none needed, or `set -f` around the expansion.

### [nit] Install time is not remeasured
- Where: `docs/cross-toolchains.md:40`
- The 133 s comes from the planner's session, and the report says so. The doc says "the 004 session's container", which is true of the ticket but not of this implementation session. No action needed.
