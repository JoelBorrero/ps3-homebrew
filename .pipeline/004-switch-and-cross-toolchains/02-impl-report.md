---
status: ready-for-review
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `tools/cross-setup.sh`: host guard (`uname -s`, `uname -m`, `${CROSS_SETUP_OS_RELEASE:-/etc/os-release}`) before any
      network use; skip line `cross: already installed` when `dpkg-query` says `install ok installed` for all five;
      otherwise `apt-get update` (non-zero exit, `Failed to fetch` or an `E:` line stops it), then
      `apt-get install -y --no-install-recommends`, then the installed versions. Root runs `apt-get` directly, others
      `sudo -n env <proxy variables> apt-get`; with neither it exits non-zero with a message. Run here (packages already
      installed): prints `cross: already installed`, exit 0. The install path was exercised only through checks.sh's
      fakes (nothing was purged or reinstalled).
- [x] `tools/big-endian-lane.sh` with `BE_TESTS_DIR`, `BE_CC`, `BE_QEMU`, `BE_CFLAGS` (before the sources),
      `BE_LDLIBS` (after them), `BE_TIMEOUT`, file and folder tests, `.expected` comparison, `PASS`/`FAIL (<reason>)`
      lines and the summary line; builds in a `mktemp -d` folder removed on exit.
- [x] `tests/big-endian/lane_selftest.c`: byte order via `memcpy` into `unsigned char[4]`, LP64 sizes, unsigned `char`;
      prints `byte order:`, `sizes:` or `char:` lines per failed assertion.
- [x] `docs/cross-toolchains.md` with the seven headings, versions from `dpkg-query`, type table from each compiler's
      `-dM -E` (`ppu-gcc` 13.2.0 via `tools/ps3dev-env.sh`).
- [x] `AGENTS.md`: Big-endian row command, Toolchain section (5 lines) mentions `tools/cross-setup.sh` and
      `docs/cross-toolchains.md`.
- [x] `docs/third-party.md`: two rows (Ubuntu cross toolchains GCC and glibc; QEMU), "Not in the repo". Licences read
      from `/usr/share/doc/<package>/copyright` (the gcc packages' doc folders are symlinks to `cpp-*-linux-gnu`).

## Measurements (as recorded in the doc)
- Fresh install: 133 s (planner's figure, not remeasured: the packages were already installed, nothing purged).
- Installed size, measured with `dpkg-query -W -f='${Installed-Size}'` over the 64 packages from
  `apt-cache depends --recurse` of the five: 38 cross-named packages (`*-cross`, `*-linux-gnu`, `qemu-user`) = about
  377 MiB; all 64 = about 405 MiB. `du -sk`: `/usr/powerpc64-linux-gnu` 58,864 KiB, `/usr/aarch64-linux-gnu`
  35,728 KiB. `qemu-user` 63,951 KiB.
- How apt reaches the mirrors: the container has `https_proxy`/`HTTPS_PROXY` and no `http_proxy`; no proxy line in
  `/etc/apt/apt.conf.d/`; the sources are `http://archive.ubuntu.com` and `http://security.ubuntu.com`, fetched
  directly (curl without proxy variables got 200). `apt-get update` ran fine here.
- devkitPro hosts (403 Cloudflare), Docker Hub (429) and ghcr.io (403) were recorded from the task's facts, not retried.

## Deviations from plan (and why)
- none

## Lanes run
- big-endian: `bash tools/big-endian-lane.sh` -
  ```
  PASS tests/big-endian/lane_selftest.c
  big-endian lane: 1 passed, 0 failed
  ```
  exit 0.
- checks: `PRIVATE_WORDS=<private list> bash .pipeline/004-switch-and-cross-toolchains/checks.sh` - `ALL CHECKS PASSED`.

## Known gaps / doubts
- The real install path (`apt-get` doing work, non-root `sudo -n env ...`) is covered only by checks.sh's fakes; it
  was not run for real because the packages are already installed here and removing them is forbidden.
- Package version numbers in the doc (e.g. `gcc-powerpc64-linux-gnu` 4:13.2.1-2ubuntu1 while the compiler is 13.3.0) are
  the dpkg package versions, as the plan asks; they will drift with Ubuntu security updates (check 5 compares with the
  installed state).
- `AGENTS.md` Toolchain section is exactly 5 lines (the limit).
- Self-test's `char` check goes through an `int` widening because `-Werror=type-limits` rejects `(int)c < 0` on an
  unsigned-char target.

## Owner's checklist and results
none
