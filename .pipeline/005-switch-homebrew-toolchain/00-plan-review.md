---
verdict: PLAN_CHANGES
round: 1
---
# 005 plan review (adversary, plan mode)

## What I verified
All measurements were made on the owner's Mac (OrbStack, Docker 29.8.2) with the pinned image
`devkitpro/devkita64@sha256:1fc388c3…0282` (amd64, created 2026-02-19), run with `--pull=never`. Nothing was
pulled. I built a scratch hello world in the scratchpad from the image's own template
(`$DEVKITPRO/examples/switch/templates/application`, with `TARGET := hello` and a `main.c` that follows Decision 3).
Nothing from these experiments is in the repo.

- **Versions** (`dkp-pacman -Qi`): devkitA64 r29.2-1, libnx 4.12.0-1, switch-tools 1.13.1-1, as the plan says.
  The plan does not record the parts 024 depends on most: devkita64-gcc 15.2.0-7, devkita64-binutils 2.45.1-2 and
  devkita64-newlib 4.6.0.20260123-4.
- **Non-root build works.** `docker run -u 501:20 … -v <dir>:/project -w /project <image> make` built `hello.elf`
  (2,940,216 bytes), `hello.nacp` and `hello.nro` (215,237 bytes) in about 2 s. With `HOME` unset and `/opt/devkitpro`
  owned by uid 1000, nothing needed write access outside `/project`.
- **Reproducible, with one condition.** Three builds (uid 501 and root, different host folders, one with a space in
  its path, about a minute apart) gave byte-identical `.elf`, `.nro` and `.nacp`, as long as the folder is mounted at
  `/project`. Mounted at `/work/x` instead, the ELF differs (the debug info holds 119 `/project` strings) and so does
  the NRO from byte 65 (its build id). `--build-id=sha1` is computed from the content, and nothing holds a timestamp.
- **What the ELF is** (`aarch64-none-elf-readelf`): ELF64, little-endian, AArch64, but **`Type: DYN`
  (position-independent executable), entry point 0x0** (`_start`, libnx's crt0), from the template's `-fPIE` and
  `switch.specs` (`-pie --no-dynamic-linker -z pack-relative-relocs --build-id=sha1 --nx-module-name`).
  It has 3 `LOAD` segments (RX at 0, R at 0x22000, RW at 0x2a000 with `.bss`, MemSiz 0x8b60 > FileSiz 0x4390).
  **Relocations are RELR only**: `.relr.dyn` has 17 entries covering 387 locations, and `DT_RELASZ` is 0.
  There is TLS (`.tbss` 0x410, `.main.tls`, `__nx_dev_path_buf`), read through `__aarch64_read_tp`
  (`-mtp=soft`). The full symbol table is there: `main` 0x180, `consoleInit`, `padUpdate`, `appletMainLoop`,
  `consoleUpdate`, `printf`, `__nx_dynamic` (crt0's self-relocation) and `__libnx_init`.
- **Licences in `$DEVKITPRO/licenses`**: there are only three files. `devkitA64-gdb/COPYING` (GPL-2),
  `general-tools/COPYING` (GPL-3 text, although the package says ISC) and `switch-tools/COPYING` (ISC,
  "Copyright 2017 libnx Authors"). There is nothing for libnx (its package says `custom`), GCC/libgcc
  (`GPL-3.0-or-later`), binutils or newlib (its package says `None`). The template Makefile comes from switch-examples,
  whose README carries the Public Domain Mark.
- **Lanes container**: `ps3-homebrew-lanes:latest` has no `docker` and no devkitPro.
- **checks.sh**: the syntax and the BSD/bash 3.2 constructs are fine (`stat -f`, `mktemp -d` with a template, `sed`
  without `-i`, `grep -x`). On this repo the email grep finds nothing today. Its problems are listed in the findings.

## Findings

### [major] Decision 5 and AC 1 say "static ELF"; libnx makes a PIE with RELR relocations, which is what 024 must load
- Where: 01-plan.md Decision 5, Acceptance criteria item 1. checks.sh section 2 never checks the type.
- Why: 024 is planned as "loads segments and relocations, starts at main without libnx's startup code". The real
  ELF is `ET_DYN` at base 0 with `DT_RELR` relocations (387 locations, no RELA), soft-TP TLS and an entry point in
  crt0. That crt0 runs `__nx_dynamic` to apply the RELR relocations, then `__libnx_init`. If 024 starts at `main`,
  it has to apply RELR itself and stub `__aarch64_read_tp`, or every pointer in `.data.rel.ro`, `.got` and the
  devoptabs stays unrelocated. Recording "static" in the docs would send 024's plan the wrong way, and the AC as
  written cannot be met.
- Suggested change: rewrite Decision 5 and AC 1 from the measurements above. Make `docs/switch-toolchain.md`'s
  Output section record the type, entry, segments, the RELR count, `DT_RELASZ 0`, TLS and `__aarch64_read_tp`, and
  what crt0 does before `main` (`__nx_dynamic`, `__libnx_init`). In checks.sh, assert `Type:[[:space:]]+DYN`, the
  presence of `RELR` in `readelf -d`, `(RELASZ) 0`, and `_start` at 0. That pins the facts 024 relies on, and a
  libnx or specs change would then fail loudly.

### [major] The licence rows are incomplete, and the plan's source for them does not exist
- Where: 01-plan.md Decision 6. checks.sh section 3 (`for n in devkitA64 libnx switch-tools`).
- Why: `hello.elf` statically links libnx, newlib (libc, plus `libsysbase`), libgcc and the crt files. The plan
  gives rows only for devkitA64 "(GCC, GPL)", libnx and switch-tools, and says to read the licences "from
  `$DEVKITPRO/licenses` in the image". That folder has no libnx, GCC or newlib licence (see above), so the step
  cannot be done as written. newlib, whose bytes are in every libnx program 024 will translate (023 already needed a
  glibc row for that), gets no row at all. "(GCC, GPL)" also leaves out libgcc's runtime exception. AGENTS.md
  requires a row for every library added, and the check would pass with newlib missing.
- Suggested change: add rows (or one row with named parts) for newlib 4.6.0.20260123 (BSD-style licences per file,
  per newlib's `COPYING.NEWLIB`), GCC 15.2.0 with libgcc (GPL-3.0-or-later with the GCC Runtime Library Exception),
  binutils 2.45.1 and libnx 4.12.0 (ISC). Take each licence from the upstream source at that version or from the
  package metadata, and say which. Record that `$DEVKITPRO/licenses` holds only gdb, general-tools and
  switch-tools. Add a row, or a note on the libnx row, for the switch-examples template the Makefile is based on
  (Public Domain Mark). Extend the check's name list with `newlib`.

### [major] How 024 gets the ELF into its lanes is not settled, and the plan's answer does not work there
- Where: 01-plan.md Non-goals ("024 builds what it needs with the script below"), Decision 6 Output section.
- Why: 024's acceptance runs in the host lane, which agents run in `ps3-homebrew-lanes` (measured: no `docker`, no
  devkitPro) or in a cloud session that cannot pull the image (D15). So `tools/switch-build.sh` cannot run where
  024's tests run, and 024 must commit something built here: the ELF, generated C, or both. Three facts that 005
  is the place to record are missing from the plan:
  - (a) `.gitignore` ignores `*.elf` and `*.nro` (backlog 001 item).
  - (b) 023's by-symbol mode needs the linker map (`recomp.py --map`). The template writes it to `build/hello.map`,
    and `make clean`, which the plan checks removes `build/`, deletes it.
  - (c) The ELF's `.rodata` holds newlib's `__FILE__` strings. These are absolute paths from devkitPro's build
    machine, `/home/<a developer's login>/projects/devkitpro/…/newlib/libc/stdlib/dtoa.c` (and `mprec.c`), so
    committing the ELF or its data bytes puts a person's login name in the repo, against AGENTS.md's "no names of
    people".
- Suggested change: in the Output section, state that the lanes cannot build Switch programs and that 024 must
  commit a fixture built by this script on the Mac. Name the files it will need (`hello.elf` and `build/hello.map`),
  the `.gitignore` exception, and the path-string problem (for example, 024 masks those strings or builds with
  `-ffile-prefix-map` where they come from its own objects; the newlib ones come prebuilt and cannot be remapped).
  Have the script print `switch-build: <name>.map <bytes>` too, or document where the map is. This stays inside
  005's scope: it is documentation, and it decides whether 024's route works at all.

### [minor] The template's `TARGET := $(notdir $(CURDIR))` names the output `project`, not `hello`
- Where: Decision 2 (mount at `/project`), Decision 3.
- Failing scenario: the template Makefile is kept as is, the folder is mounted at `/project`, and make produces
  `project.elf` and `project.nro`; AC 1 fails. Mounting at the folder's own name instead would break reproducibility
  (see above) and break make on "hello world".
- Suggested change: Decision 3 says `TARGET := hello` (and `APP_TITLE`, `APP_AUTHOR`) set in the Makefile, and
  checks.sh section 1 greps for it.

### [minor] A relative `<dir>` is passed straight to `docker -v`
- Where: Decision 2; AC 1 uses `tools/switch-build.sh tests/switch/hello`. checks.sh passes only absolute paths.
- Failing scenario: `docker run -v tests/switch/hello:/project` treats the path as a volume name and fails, or mounts
  an empty named volume.
- Suggested change: the script makes `<dir>` absolute (`cd "$1" && pwd -P`). checks.sh runs one build through a
  relative path (for example `cd "$L/b1" && bash "$REPO/$X" "hello world"`).

### [minor] An in-tree build leaves `hello.nacp`, which `.gitignore` does not cover
- Where: Files in scope (".gitignore only if…"); checks.sh sections 4 and 5.
- Failing scenario: someone runs AC 1 literally in the repo. `hello.nacp` is untracked and not ignored, so section 4
  ("build output left in tests/switch") and section 5 ("files outside scope") fail, and a careless commit adds it.
- Suggested change: add `*.nacp` (and `*.map`, `*.lst`) to `.gitignore` now.

### [minor] Two checks can never fail on this Mac
- Where: checks.sh lines 52-53 (owner uid) and line 71 (`docker image ls … sha256:0000`).
- Failing scenario: (1) On OrbStack, files written by a container running as root show as owned by the Mac user
  (measured: a root build gave uid 501). The script could leave out `-u` and the check still passes, but on a Linux
  host the files would belong to root. (2) A pull of the zero digest fails and leaves nothing behind. A script that
  lets `docker run` try to pull (contacting Docker Hub) and then prints the message and exits 2 still passes.
- Suggested change: the script uses `docker run --pull=never` and `--user "$(id -u):$(id -g)"`, and section 1 greps
  for both. Keep the runtime checks, but do not count them as evidence.

### [minor] Reproducibility depends on the fixed `/project` mount; say so
- Where: Decision 4, docs Build section.
- Why: measured above. The same sources mounted elsewhere give a different ELF and NRO. A future edit to the mount
  point, or a cloud agent with a mirror that builds by hand, would silently break 024's fixed addresses.
- Suggested change: record in the docs that `/project`, the pinned digest and `TARGET` together define the bytes,
  and record the expected `hello.elf` size or SHA-256 there so 024 can recognise the fixture.

### [nit] Record the compiler, binutils and newlib versions
- Where: Decision 1, docs Versions section, checks.sh section 3.
- Why: devkitA64 r29.2 is a bundle. 024 and 025 reason about GCC 15.2.0 code generation and newlib 4.6.0.20260123
  behaviour (023's backlog: "revisit the list with newlib's own rewrites in 024").
