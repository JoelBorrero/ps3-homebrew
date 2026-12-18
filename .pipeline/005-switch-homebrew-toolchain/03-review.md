---
verdict: APPROVE
round: 1
---
# Code review

Reviewed `git diff a66f475 -- . ':(exclude).pipeline/005-switch-homebrew-toolchain'` (`.gitignore`,
`docs/cross-toolchains.md`, `docs/third-party.md`) and the untracked `docs/switch-toolchain.md`,
`tests/switch/hello/{Makefile,source/main.c}`, `tools/switch-build.sh`. Everything was run on the owner's Mac with the
pinned image (`docker image inspect`: amd64/linux, created 2026-02-19T17:58:02Z, RepoDigests = the pinned digest),
always with `--pull=never` or with the image already present. Nothing was pulled; devkitPro's servers were not
contacted. Scratch builds are in the scratchpad (`r005`), not in the repo.

## Lanes run again
- lanes: none (plan says `lanes: none`).
- checks: `PRIVATE_WORDS=<private list> bash .pipeline/005-switch-homebrew-toolchain/checks.sh` - `ALL CHECKS PASSED`,
  exit 0; `git status` afterwards shows only the ticket's files.

## Plan conformance
- Acceptance criteria met / missed: all four met, verified independently:
  - Built a copy by absolute path and another, in a folder with a space, by relative path: `hello.elf` 2,940,240
    bytes, SHA-256 `6fca06b5…40f7` in both, equal to the docs. `hello.nro` (`4853ef4c…`) and `hello.nacp`
    (`987ea229…`) are also byte-identical across the two folders, as the docs claim.
  - readelf in the image: ELF64, little endian, AArch64, `DYN (Position-Independent Executable file)`, entry 0x0
    (`_start`), 3 LOAD segments with exactly the addresses, sizes and flags in the docs' table, `.relr.dyn` at 0x22010
    "17 entries which relocate 387 locations", `RELRSZ` 136, `RELASZ 0`, `.tbss` 0x410, `.main.tls` 0x410 at 0x32750,
    `main` at 0x180, and `consoleInit`, `padUpdate`, `appletMainLoop`, `__nx_dynamic`, `__libnx_init`,
    `__aarch64_read_tp` present. objdump of 0..0x180 shows `_start` calling `__nx_dynamic`, then `__libnx_init`, then
    branching to `main`, as the Output section says. `build/hello.lst` comes from `switch_rules` (`$(NM) -CSn`), as
    stated.
  - The script names the image only by digest, runs with `--pull=never`, `--platform linux/amd64`,
    `--user "$(id -u):$(id -g)"` and the fixed `/project` mount; with the digest altered it exits 2 with the pull
    hint (checks.sh section 2). By hand: no `docker` on `PATH` exits 2 with a message; two non-`clean` arguments
    print usage and exit 2.
- Licence rows checked against `dkp-pacman -Qi` in the image: devkita64-gcc `spdx:GPL-3.0-or-later` 15.2.0-7,
  devkita64-binutils with the four-part SPDX string quoted in the row 2.45.1-2, devkita64-newlib `None`
  4.6.0.20260123-4 (it also owns `libsysbase.a`, as the docs say), libnx `custom` 4.12.0-1, switch-tools `ISC`
  1.13.1-1, and `$DEVKITPRO/licenses` holds only `devkitA64-gdb`, `general-tools`, `switch-tools`. The switch-tools
  COPYING text is ISC with "Copyright 2017 libnx Authors"; the switch-examples README carries the Public Domain Mark.
  libnx's own headers carry `libnx Authors` copyright tags. The rows are accurate, see one minor below.
- Personal data: the private word list finds nothing anywhere in the working tree (checks.sh section 4); the docs and
  plan review refer to newlib's build path only with a placeholder. No `/Users/` or `/home/` paths in the new files.
- Out-of-scope changes: none. No build output in the repo; `.gitignore` covers `*.nacp`, `*.map`, `*.lst`.
- Owner's checks: none in the plan.

## Findings
### [minor] A relative `<dir>` fails when `CDPATH` is exported
- Where: `tools/switch-build.sh:26`
- Failing scenario: with `CDPATH=.` (or any non-empty `CDPATH` matching) in the environment, `cd "$1"` prints the
  folder on stdout, so `dir` holds the path twice on two lines. Measured: `CDPATH=. bash tools/switch-build.sh h`
  in a folder holding `h/Makefile` prints `switch-build: no Makefile in …/h` followed by the path again and exits 2,
  although the folder is a valid project. A relative path is one of the plan's acceptance cases.
- Suggested fix: `dir=$(CDPATH= cd -- "$1" > /dev/null 2>&1 && pwd -P)` (the `--` also stops `-` from meaning
  `$OLDPWD`).

### [minor] The libnx row says ISC only; libnx 4.12.0 also ships BSD-licensed FreeBSD headers
- Where: `docs/third-party.md:16`
- Failing scenario: in the image, files owned by `libnx 4.12.0-1` such as `include/netdb.h`, `net/*.h`,
  `netinet/*.h`, `sys/socket.h`, `poll.h` carry "Copyright (c) … The Regents of the University of California" with
  the BSD redistribution clause, not ISC. Someone reading the row for 024's licensing would miss those notices. The
  hello world links none of that code, so nothing is wrong in the repo today.
- Suggested fix: "ISC (…), with BSD-licensed socket and network headers taken from FreeBSD".

### [nit] libnx's copyright line is not read from anything in the image
- Where: `docs/third-party.md:16` ("Copyright 2017-2018 libnx Authors", upstream `LICENSE.md`)
- Failing scenario: none measured; the image has no libnx licence file, and the impl report says the line was
  written from memory. Either say "as published upstream (not shipped in the image)" or drop the year range.

### [nit] Two checks cannot fail on this setup
- Where: `.pipeline/005-switch-homebrew-toolchain/checks.sh` (ownership `stat` check, and the
  `docker image ls --digests … sha256:0000000000` "pulled" check)
- Failing scenario: OrbStack maps ownership to the caller anyway, and a digest of all zeros can never be pulled, so
  both pass whatever the script does. Already accepted in the plan triage (`--pull=never`/`--user` are grepped
  instead); noted only so 024 does not rely on them. checks.sh's own readelf `docker run` also lacks `--pull=never`
  (harmless while the image is present).
