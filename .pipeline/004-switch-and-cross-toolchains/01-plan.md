---
status: approved
ticket: 004
base_sha: 833155f
lanes: big-endian
round: 1
---
# 004: Cross toolchains and the big-endian lane

## Goal
A cloud session gets the ARM64 and big-endian 64-bit PowerPC Linux cross compilers and QEMU user mode from one
script, and the big-endian lane gets its command: it builds C test programs for the PS3's CPU (Cell, big-endian
PowerPC) and runs them under QEMU. The compilers' type sizes are recorded next to the PS3 compiler's, and the recipe
is saved like 002's.

## Found while planning (verified in this session)
- **devkitA64 and libnx cannot be installed here.** devkitPro's servers (`apt.devkitpro.org`, `pkg.devkitpro.org`,
  `downloads.devkitpro.org`) answer 403 from their own Cloudflare to this cloud machine, even with the hosts allowed
  in the environment (the owner approved adding them). Their official Docker image, `devkitpro/devkita64`, exists only
  on Docker Hub, which answers 429 (anonymous rate limit on the shared cloud IP). It is not on ghcr.io.
- **The owner chose to split the ticket:** 004 covers the cross compilers, QEMU and the big-endian lane. devkitA64
  and libnx move to a new ticket, needed only by 024 (020 to 023 use plain ARM64 Linux programs). Its route is
  decided then. The main session records this in the plan doc at close.
- **Ubuntu 24.04 has the rest**, through its package mirrors (allowed by default): `gcc-powerpc64-linux-gnu`,
  `libc6-dev-ppc64-cross`, `gcc-aarch64-linux-gnu`, `libc6-dev-arm64-cross` and `qemu-user`. A fresh install in this
  container took 133 s. GCC 13.3.0 for both targets, QEMU 8.2.2. This container sets only `https_proxy`; `apt` has
  no proxy line in `/etc/apt/apt.conf.d/`.
- **Probes work:** a static C program stores `0x12345678` as `12 34 56 78` under `qemu-ppc64` (big-endian) and as
  `78 56 34 12` under `qemu-aarch64`. Built with `-mcpu=cell`, it runs the same, and an AltiVec `vec_add` on an
  aligned buffer gives the right result. Dynamic binaries fail without `-L`, so tests link statically.
- **One difference from the PS3 compiler:** `long double` is 16 bytes (IBM double-double) for
  `powerpc64-linux-gnu-gcc` and 8 bytes for `ppu-gcc`. Both use the ELFv1 ABI (`_CALL_ELF 1`), have unsigned `char`
  and 8-byte pointers and `long`.

## Decisions (planner)
1. **Package versions are recorded, not pinned.** Ubuntu replaces package versions with security updates, so
   pinning exact versions would break setup. The script installs by name on Ubuntu 24.04 only; the doc records the
   versions measured.
2. **The lane is a script over tests.** `bash tools/big-endian-lane.sh` builds and runs every test under
   `tests/big-endian/`: each `*.c` file, and each folder (all its `*.c` files linked together). An optional
   `<test>.expected` file must equal the test's output. Its first test, a self-test, fails on a little-endian
   machine, so the lane proves it really runs big-endian.
3. **Tests build for the Cell CPU** (`-mcpu=cell`), so the compiler emits no instructions the PS3 lacks. QEMU's
   PowerPC CPU is not a Cell, so the lane is evidence for byte order and C semantics, not for timing or SPU code.
4. **The devkitPro hosts come back out.** At close the main session proposes removing the three devkitPro hosts
   from the environment, since they refuse this machine anyway. The new Switch-toolchain ticket asks again if its
   route needs them.

## Plan review triage
The adversary's review (`00-plan-review.md`, PLAN_CHANGES) is folded in; every finding is accepted except where
noted.

| Finding | Severity | Change |
|---|---|---|
| F1 the no-network check can pass for a script that runs `apt-get` | major | Check 2 puts recording fakes of `apt-get`, `sudo` and `curl` first on `PATH` and fails if any was called on the skip path. |
| F2 no way to add libraries, sources or expected output | major | `BE_CFLAGS` goes before the sources and `BE_LDLIBS` after them; a test can be a folder of `*.c`; an optional `.expected` file is compared with the output. |
| F3 timeout, no-test and missing-tool paths untested | major | `BE_TIMEOUT` (default 60 s), `timeout -k 5`, stdin from `/dev/null`; `BE_TESTS_DIR`, `BE_CC` and `BE_QEMU` overrides; check 3 tests each path. |
| F4 `sudo -n` drops proxy variables; a failed `apt-get update` goes unnoticed | major | Under `sudo` the proxy variables are passed through `env`; `apt-get update` output with `Failed to fetch` or an `E:` line is a failure; the Hosts section records how apt reaches the mirrors. |
| F5 installed-state test and the install path | minor | `dpkg-query` status `install ok installed`; check 2 tests the install path with a fake `dpkg-query` and a recording `apt-get`. |
| F6 `-Werror` and `-std=c11` for generated code | minor | The doc says `BE_CFLAGS` comes after the defaults, so a later flag overrides them. |
| F7 default CPU is POWER7, not Cell | minor | Decision 3: `-mcpu=cell`. |
| F8 `long double` only documented | minor | Accepted as documentation now (the doc says IBM double-double and to avoid it in lane tests); enforcing it goes to the backlog. |
| F9 `autoremove` can remove unrelated packages | minor | No purge or autoremove: the doc's install time is this session's fresh install (133 s). |
| F10 check 4 does not show the byte-order assertion fires | minor | The self-test prints one line per failed assertion; check 4 needs the `byte order` line on x86-64 and ARM64. |
| F11 session scratchpad path in a public file | minor | `checks.sh` reads the word list from `$PRIVATE_WORDS`; unset or missing is a failure. |
| F12 `base_sha` duplicated | minor | `checks.sh` reads it from this plan. |
| F13 Hosts, Install time and `long double` text unchecked | nit | Check 5 looks for the hosts, a time in seconds and `long double` in the right sections. |
| F14 `OS_RELEASE` name | nit | Renamed `CROSS_SETUP_OS_RELEASE`, documented as a test hook. |

## Non-goals
- No devkitA64, libnx or Switch builds (the new ticket). No Docker Hub accounts.
- No host lane yet (010 or 020 sets it). No translator code.
- Nothing installed goes into the repo.

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`.
- [ ] **`tools/cross-setup.sh`** installs `gcc-powerpc64-linux-gnu`, `libc6-dev-ppc64-cross`,
      `gcc-aarch64-linux-gnu`, `libc6-dev-arm64-cross` and `qemu-user`. [1, 2]
  - Before anything else it checks `uname -s` and `uname -m` (Linux x86-64) and the os-release file
    (`${CROSS_SETUP_OS_RELEASE:-/etc/os-release}`, a test hook: `ID=ubuntu`, `VERSION_ID="24.04"`). On anything else
    it exits non-zero with a message naming Linux x86-64 or Ubuntu 24.04, before any network use.
  - When `dpkg-query` reports every package as `install ok installed`, it prints `cross: already installed` and runs
    no `apt-get`, `sudo` or `curl`.
  - Otherwise it runs `apt-get update`, then `apt-get install -y --no-install-recommends` with the five packages,
    then prints the installed versions. An `apt-get update` that fails, or prints `Failed to fetch` or a line
    starting `E:`, stops setup with a non-zero exit.
  - It calls `apt-get`, `dpkg-query` and `sudo` by name. As root it runs `apt-get` directly; otherwise through
    `sudo -n env` with the proxy variables passed on; with neither it exits non-zero with a clear message.
- [ ] **`tools/big-endian-lane.sh [test ...]`** runs the given tests, or by default every test in
      `${BE_TESTS_DIR:-tests/big-endian}` (each `*.c` file, and each folder of `*.c` files), in sorted order. [3]
  - It builds with `${BE_CC:-powerpc64-linux-gnu-gcc} -std=c11 -O2 -mcpu=cell -Wall -Wextra -Werror -static`, then
    `$BE_CFLAGS`, then the sources, then `$BE_LDLIBS`.
  - It runs each program with `${BE_QEMU:-qemu-ppc64}` under `timeout -k 5 ${BE_TIMEOUT:-60}`, stdin from
    `/dev/null`. When `<test>.expected` exists, the output must equal it.
  - It prints `PASS <test>` or `FAIL <test> (<reason>)` per test (reason: `build`, `exit <n>`, `timeout`, `output`
    or `missing`) and ends with `big-endian lane: <n> passed, <m> failed`.
  - It exits non-zero when any test fails, when no test is found, or when the compiler or QEMU is missing (the
    message says to run `bash tools/cross-setup.sh`).
  - It builds in a `mktemp -d` folder and removes it on exit. Its output is the same on every run.
- [ ] **`tests/big-endian/lane_selftest.c`** exits 0 only on big-endian with LP64 types. It checks that
      `0x12345678` stored in memory reads back as bytes `12 34 56 78` (through `memcpy` into `unsigned char`), that
      pointer, `long` and `size_t` are 8 bytes and `int` is 4, and that `char` is unsigned. Each failed assertion
      prints its own line, starting `byte order:`, `sizes:` or `char:`. Built for x86-64 or ARM64 it exits non-zero
      and prints the `byte order:` line. [3, 4]
- [ ] **`docs/cross-toolchains.md`** has these `## ` headings: [5]
  - `Packages`: a table of the five packages with the versions installed (from `dpkg-query`).
  - `Hosts`: Ubuntu's package mirrors (allowed by the default network, and how apt reaches them here), and
    `pkg.devkitpro.org` and Docker Hub, which refuse this machine, with what each answered.
  - `Install time`: the fresh install (133 s) and the installed size.
  - `Type sizes`: a table with the header `| Type | ppu-gcc | powerpc64-linux-gnu-gcc | aarch64-linux-gnu-gcc |` and
    the rows `pointer`, `long`, `int`, `long long`, `size_t` and `long double` as `<n> bytes`, `char` as `signed`
    or `unsigned`, and `byte order` as `big-endian` or `little-endian`, all from each compiler's `-dM -E` output.
    A sentence says `long double` differs (IBM double-double, 16 bytes, against 8 on the PS3), so lane tests avoid it.
  - `Big-endian lane`: how to run it, add a file or folder test with an optional `.expected`, use `BE_CFLAGS`
    (after the defaults, so it can override them), `BE_LDLIBS` and `BE_TIMEOUT`, and read its output; and what a
    pass does and does not prove (Decision 3).
  - `ARM64 programs`: building a static ARM64 program and running it with `qemu-aarch64`, for 020.
  - `Switch homebrew toolchain`: why devkitA64 and libnx are not here, and that a later ticket covers them.
- [ ] **`AGENTS.md`**: the Big-endian lane row's command is `bash tools/big-endian-lane.sh` (no longer "set by
      004"), and the `## Toolchain` section, at most 5 lines, also says to run `bash tools/cross-setup.sh` before
      the big-endian lane and points to `docs/cross-toolchains.md`. [6]
- [ ] **`docs/third-party.md`** gets rows for the Ubuntu cross toolchains (GCC and glibc) and QEMU, with licences
      read from the installed packages' copyright files and "not in the repo". [7]
- [ ] No personal data, no email address, no binaries or build output in the repo, and only files in scope
      changed. [8, 9]

## Files in scope
- `tools/cross-setup.sh`, `tools/big-endian-lane.sh`, `tests/big-endian/lane_selftest.c`,
  `docs/cross-toolchains.md` (new)
- `AGENTS.md`, `docs/third-party.md` (edit)
- `.pipeline/004-switch-and-cross-toolchains/02-impl-report.md` (the report)

## Steps
1. Write `tools/cross-setup.sh`. The packages are already installed in this container: run it to see the skip line.
   Do not purge or autoremove packages.
2. Write the self-test and `tools/big-endian-lane.sh`; run the lane.
3. Read type sizes from each compiler's `-dM -E` (`ppu-gcc` through `source tools/ps3dev-env.sh`; run
   `bash tools/ps3dev-setup.sh` first if `/opt/ps3dev` is missing), versions from `dpkg-query`, and licences from
   `/usr/share/doc/<package>/copyright`.
4. Write `docs/cross-toolchains.md`, the `AGENTS.md` changes and the third-party rows.
5. Run `PRIVATE_WORDS=<path the main session gives> bash .pipeline/004-switch-and-cross-toolchains/checks.sh` until
   it prints `ALL CHECKS PASSED`, then write the report.

## Edge cases
- Byte order: the self-test reads bytes through `memcpy` into an `unsigned char` array, never through a pointer cast.
- `long double` differs between the lane's compiler and the PS3's, so lane tests must not depend on it.
- Determinism: no clock, no randomness; the lane's output order is the sorted test order.
- Write `https://` URLs only, never `git@` addresses.
- No commands that need the GitHub API.

## Lanes and checks
- big-endian: `bash tools/big-endian-lane.sh` must end with `big-endian lane: 1 passed, 0 failed` and exit 0.
- The implementer runs `checks.sh` (with `PRIVATE_WORDS` set) and the adversary runs it again; it must end with
  `ALL CHECKS PASSED`. Its checks:
1. The new files exist, are not empty, and the scripts pass `bash -n`.
2. Setup: with the packages installed and recording fakes of `apt-get`, `sudo` and `curl` first on `PATH`, it exits
   0, prints `cross: already installed` and calls none of them. With a fake `dpkg-query` reporting nothing installed
   and a recording `apt-get`, it runs `apt-get update` and then the install of all five packages with
   `--no-install-recommends`. With a fake `apt-get` whose `update` prints `E:` and exits 0, it exits non-zero. A fake
   `uname` (aarch64) and a fake os-release (Ubuntu 22.04) each exit non-zero, name Linux x86-64 or Ubuntu 24.04, and
   call no `apt-get`.
3. The lane passes as above, gives the same output twice, and leaves nothing in `TMPDIR`. It exits non-zero and
   prints `FAIL` with the right reason for a test that exits 1 (`exit 1`), one that does not build (`build`), one
   that loops (`timeout`, with `BE_TIMEOUT=2`), one whose output differs from its `.expected` (`output`) and a
   missing test (`missing`). A folder test with two files passes, and so does a test that needs `BE_LDLIBS=-lm`. An
   empty `BE_TESTS_DIR` and a missing `BE_CC` each exit non-zero (the second naming `tools/cross-setup.sh`).
4. The self-test built with the host's `gcc` and with `aarch64-linux-gnu-gcc` (run by `qemu-aarch64`) exits
   non-zero and prints its `byte order:` line.
5. `docs/cross-toolchains.md` has the seven headings; the package versions equal `dpkg-query`'s; the type table's
   rows equal each compiler's `-dM -E` output; Hosts names `pkg.devkitpro.org` and Docker Hub; Install time gives
   seconds; Type sizes mentions `long double`.
6. `AGENTS.md` has the lane command in the Big-endian row and the Toolchain section as described.
7. `docs/third-party.md` has the two rows, each saying "not in the repo".
8. No personal data (file names only, from `$PRIVATE_WORDS`) or email address in the repo; no binaries or build
   output.
9. Only files in scope changed since this plan's `base_sha` (this folder excluded).

## Checks for the owner
none. At close the main session proposes removing the devkitPro hosts (Decision 4) and may add
`tools/cross-setup.sh` to the environment's setup script; each shows the owner an approval card.
