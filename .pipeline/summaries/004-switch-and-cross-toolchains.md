---
status: done
base_sha: 833155f
rounds: 1 of 3
---
# 004: Cross toolchains and the big-endian lane

**Goal:** a cloud session gets the ARM64 and big-endian PowerPC Linux cross compilers and QEMU user mode from one
script, and the big-endian lane gets its command.

## What changed
- **Setup.** `bash tools/cross-setup.sh` installs `gcc-powerpc64-linux-gnu`, `libc6-dev-ppc64-cross`,
  `gcc-aarch64-linux-gnu`, `libc6-dev-arm64-cross` and `qemu-user` on Ubuntu 24.04 x86-64 (GCC 13.3.0, QEMU 8.2.2;
  a fresh install took 133 s). When all are installed it prints `cross: already installed` and runs nothing else; a
  failed `apt-get update` stops it.
- **Big-endian lane.** `bash tools/big-endian-lane.sh` builds every test in `tests/big-endian/` (a `*.c` file, or a
  folder of them) with `powerpc64-linux-gnu-gcc -mcpu=cell -static` and runs it under `qemu-ppc64`, with optional
  `.expected` output, `BE_CFLAGS`, `BE_LDLIBS` and `BE_TIMEOUT`. It ends with `big-endian lane: 1 passed, 0 failed`.
  `AGENTS.md` now names it as the lane's command.
- **Self-test.** `tests/big-endian/lane_selftest.c` passes only on big-endian LP64 with unsigned `char`; built for
  x86-64 or ARM64 it fails with its `byte order:` line.
- **`docs/cross-toolchains.md`.** Package versions, hosts (including devkitPro's and Docker Hub's refusals), install
  time and size, a type table for `ppu-gcc`, `powerpc64-linux-gnu-gcc` and `aarch64-linux-gnu-gcc` (all LP64 with
  unsigned `char`; `long double` is 8 bytes on the PS3 and 16 on the cross compilers), the lane, ARM64 programs,
  and why the Switch toolchain is not here.

## Decisions
- devkitA64 and libnx moved to a new ticket at the owner's call: devkitPro's servers refuse cloud machines and its
  Docker Hub image hits the anonymous rate limit. Only 024 needs them.
- Package versions are recorded, not pinned, because Ubuntu replaces them with security updates.
- Lane tests build for the Cell CPU, so a pass is evidence for byte order and C behaviour, not for timing or SPU code.
- The implementation was committed on the branch before close so it would survive the end of the cloud session.

## Deferred
- Lane polish: no PID in a crashed test's output, a diff on `FAIL (output)`, and no glob expansion of `BE_CFLAGS`
  and `BE_LDLIBS` (`backlog.md`).
- Enforcing "no `long double` in lane tests" (`backlog.md`).

## Lanes and results
- big-endian: `bash tools/big-endian-lane.sh` printed `big-endian lane: 1 passed, 0 failed` for the implementer and
  for the adversary.
- The ticket's checks script printed `ALL CHECKS PASSED` for both.

## Owner's checks and results
none

## Plan doc update
none
