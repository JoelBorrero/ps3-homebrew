---
status: draft
ticket: 004
base_sha: 833155f
lanes: big-endian
round: 1
---
# 004: Cross toolchains and the big-endian lane

## Goal
A cloud session gets the ARM64 and big-endian 64-bit PowerPC Linux cross compilers and QEMU user mode from one
script, and the big-endian lane gets its command: it builds C test programs for big-endian PowerPC and runs them
under QEMU. The compilers' type sizes are recorded next to the PS3 compiler's, and the recipe is saved like 002's.

## Found while planning (verified in this session)
- **devkitA64 and libnx cannot be installed here.** devkitPro's servers (`apt.devkitpro.org`, `pkg.devkitpro.org`,
  `downloads.devkitpro.org`) answer 403 from their own Cloudflare to this cloud machine, even with the hosts allowed
  in the environment (the owner approved adding them). Their official Docker image, `devkitpro/devkita64`, exists only
  on Docker Hub, which answers 429 (anonymous rate limit on the shared cloud IP). It is not on ghcr.io.
- **The owner chose to split the ticket:** 004 covers the cross compilers, QEMU and the big-endian lane. devkitA64
  and libnx move to a new ticket, needed only by 024 (020 to 023 use plain ARM64 Linux programs). Its route is
  decided then. The main session records this in the plan doc at close.
- **Ubuntu 24.04 has the rest**, through its package mirrors (allowed by default): `gcc-powerpc64-linux-gnu`,
  `libc6-dev-ppc64-cross`, `gcc-aarch64-linux-gnu`, `libc6-dev-arm64-cross` and `qemu-user`. Installing them took
  133 s. GCC 13.3.0 for both targets, QEMU 8.2.2.
- **A probe works:** a static C program stores `0x12345678` as `12 34 56 78` under `qemu-ppc64` (big-endian) and as
  `78 56 34 12` under `qemu-aarch64`.
- **One difference from the PS3 compiler:** `long double` is 16 bytes for `powerpc64-linux-gnu-gcc` and 8 bytes for
  `ppu-gcc`. Both use the ELFv1 ABI (`_CALL_ELF 1`), have unsigned `char` and 8-byte pointers and `long`.

## Decisions (planner)
1. **Package versions are recorded, not pinned.** Ubuntu replaces package versions with security updates, so
   pinning exact versions would break setup. The script installs by name on Ubuntu 24.04 only; the doc records the
   versions measured.
2. **The lane is a script over test files.** `bash tools/big-endian-lane.sh` builds and runs every
   `tests/big-endian/*.c`. Later tickets add tests there, or pass their own files. Its first test, a self-test,
   fails on a little-endian machine, so the lane proves it really runs big-endian.
3. **The devkitPro hosts come back out.** At close the main session proposes removing the three devkitPro hosts
   from the environment, since they refuse this machine anyway. The new Switch-toolchain ticket asks again if its
   route needs them.

## Non-goals
- No devkitA64, libnx or Switch builds (the new ticket). No Docker Hub accounts.
- No host lane yet (010 or 020 sets it). No translator code.
- Nothing installed goes into the repo.

## Acceptance criteria (testable)
Numbers in brackets are the checks in `checks.sh`.
- [ ] **`tools/cross-setup.sh`** installs `gcc-powerpc64-linux-gnu`, `libc6-dev-ppc64-cross`,
      `gcc-aarch64-linux-gnu`, `libc6-dev-arm64-cross` and `qemu-user` with
      `apt-get install -y --no-install-recommends`. [1, 2]
  - Before anything else it checks `uname -s` and `uname -m` (Linux x86-64) and `${OS_RELEASE:-/etc/os-release}`
    (`ID=ubuntu`, `VERSION_ID="24.04"`). On anything else it exits non-zero with a message naming Linux x86-64 or
    Ubuntu 24.04, before any network use.
  - When every package is already installed (`dpkg-query`), it prints `cross: already installed` and makes no
    network request. Otherwise it runs `apt-get update` and the install, then prints the installed versions.
  - It needs root: as root it runs `apt-get` directly, otherwise through `sudo -n`, and with neither it exits
    non-zero with a clear message.
- [ ] **`tools/big-endian-lane.sh [file.c ...]`** (default: every `tests/big-endian/*.c`, sorted) builds each file
      with `powerpc64-linux-gnu-gcc -std=c11 -O2 -Wall -Wextra -Werror -static` plus `$BE_CFLAGS`, runs it under
      `qemu-ppc64` with a 60-second timeout, prints `PASS <file>` or `FAIL <file> (<reason>)` per file, and ends with
      `big-endian lane: <n> passed, <m> failed`. [3]
  - It exits non-zero when any file fails to build or exits non-zero, when no file is found, or when a tool is
    missing (the message says to run `bash tools/cross-setup.sh`).
  - It builds in a `mktemp -d` folder and removes it on exit. Its output is the same on every run.
- [ ] **`tests/big-endian/lane_selftest.c`** exits 0 only on big-endian with LP64 types: it checks that
      `0x12345678` stored in memory reads back as bytes `12 34 56 78`, that pointer, `long` and `size_t` are 8
      bytes and `int` is 4, and that `char` is unsigned. It prints what failed. Built for x86-64 or ARM64 it must
      exit non-zero. [3, 4]
- [ ] **`docs/cross-toolchains.md`** has these `## ` headings: [5]
  - `Packages`: a table of the five packages with the versions installed (from `dpkg-query`).
  - `Hosts`: Ubuntu's package mirrors (allowed by the default network), and devkitPro's servers and Docker Hub,
    which refuse this machine, with what each answered.
  - `Install time`: a fresh install, measured, and the installed size.
  - `Type sizes`: a table with the header `| Type | ppu-gcc | powerpc64-linux-gnu-gcc | aarch64-linux-gnu-gcc |` and
    the rows `pointer`, `long`, `int`, `long long`, `size_t` and `long double` as `<n> bytes`, `char` as `signed`
    or `unsigned`, and `byte order` as `big-endian` or `little-endian`, all from each compiler's `-dM -E` output.
    One sentence on what the `long double` difference means for lane tests.
  - `Big-endian lane`: how to run it, add a test, and read its output.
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
1. Write `tools/cross-setup.sh`. Remove the five packages (`apt-get purge -y` them, then `apt-get autoremove -y`),
   run setup once to measure a fresh install, then run it again to see the skip line.
2. Write the self-test and `tools/big-endian-lane.sh`; run the lane.
3. Read type sizes from each compiler's `-dM -E` (`ppu-gcc` through `source tools/ps3dev-env.sh`; run
   `bash tools/ps3dev-setup.sh` first if `/opt/ps3dev` is missing), versions from `dpkg-query`, and licences from
   `/usr/share/doc/<package>/copyright`.
4. Write `docs/cross-toolchains.md`, the `AGENTS.md` changes and the third-party rows.
5. Run `bash .pipeline/004-switch-and-cross-toolchains/checks.sh` until it prints `ALL CHECKS PASSED`, then write
   the report.

## Edge cases
- Byte order: the self-test reads bytes through `memcpy` into an `unsigned char` array, never through a pointer cast.
- `long double` differs between the lane's compiler and the PS3's, so lane tests must not depend on it. Say so in
  the doc.
- Determinism: no clock, no randomness; the lane's output order is the sorted file order.
- Write `https://` URLs only, never `git@` addresses.
- No commands that need the GitHub API.

## Lanes and checks
- big-endian: `bash tools/big-endian-lane.sh` must end with `big-endian lane: 1 passed, 0 failed` and exit 0.
- The implementer runs `bash .pipeline/004-switch-and-cross-toolchains/checks.sh` and the adversary runs it again;
  it must end with `ALL CHECKS PASSED`. Its checks:
1. The new files exist, are not empty, and the scripts pass `bash -n`.
2. Setup: a run with the packages installed and the network cut off exits 0 and prints `cross: already installed`;
   a fake `uname` (aarch64) and a fake os-release (Ubuntu 22.04), each with the network cut off, exit non-zero
   with a message naming Linux x86-64 or Ubuntu 24.04.
3. The lane passes as above, gives the same output twice, and leaves nothing in `TMPDIR`. Given a test that exits
   1, a file that does not compile, or a missing file, it exits non-zero and prints `FAIL`.
4. The self-test built with the host's `gcc` and with `aarch64-linux-gnu-gcc` (run by `qemu-aarch64`) exits
   non-zero.
5. `docs/cross-toolchains.md` has the seven headings; the package versions equal `dpkg-query`'s; the type table's
   rows equal each compiler's `-dM -E` output.
6. `AGENTS.md` has the lane command in the Big-endian row and the Toolchain section as described.
7. `docs/third-party.md` has the two rows, each saying "not in the repo".
8. No personal data (file names only) or email address in the repo; no binaries or build output.
9. Only files in scope changed since `base_sha` (this folder excluded).

## Checks for the owner
none. At close the main session proposes removing the devkitPro hosts (Decision 3) and may add
`tools/cross-setup.sh` to the environment's setup script; each shows the owner an approval card.
