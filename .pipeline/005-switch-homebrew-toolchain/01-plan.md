---
status: approved
ticket: 005
base_sha: a66f475
lanes: none
round: 1
---
# 005: Switch homebrew toolchain

## Goal
A session on the owner's Mac builds a libnx hello world, written for this project, with devkitA64, through
devkitPro's own Docker image pinned by digest. The route, the versions and what a cloud agent can and cannot do
alone are recorded, so ticket 024 can build its test programs the same way.

## Non-goals
- Running the program: no Switch, no Switch emulator, no Nintendo firmware or keys (they stay out of the project).
- The loader and the symbol replacement (024).
- Changing the PS3 apps, the engine, the translator or the lanes.
- Committing any build output (`.elf`, `.nro`, `.nacp`): 024 builds what it needs with the script below.

## Decisions
1. **Route.** devkitPro's Docker image `devkitpro/devkita64`, pulled on the owner's Mac with the owner's consent
   (2026-12-17), x86-64 variant (the lanes container is x86-64 too), pinned by digest:
   `devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282` (created
   2026-02-19). Versions in it: devkitA64 r29.2 (GCC 15.2.0, binutils 2.45.1, newlib 4.6.0.20260123), libnx 4.12.0,
   switch-tools 1.13.1. The script never pulls by tag.
   devkitPro's package servers are not used (they refuse cloud machines, 004).
2. **Build script** `tools/switch-build.sh <dir>`: runs `make` for the libnx project in `<dir>` inside the pinned
   image (`docker run --rm --pull=never --platform linux/amd64 --user <uid>:<gid> -v <absolute dir>:/project
   -w /project <image@digest> make`; a relative `<dir>` is made absolute first, since `docker -v` would take it as a
   volume name). The mount point is always `/project`: the ELF holds `/project` debug paths, so the build is only
   reproducible with that fixed mount. It prints `switch-build: <name>.elf <bytes>` and
   `switch-build: <name>.nro <bytes>` and `switch-build: <name>.map` (the linker map in `build/`, which 023's
   `--map` mode reads; `clean` deletes it). Errors: missing Docker, missing image (`switch-build: image not present; pull
   it with: docker pull --platform linux/amd64 <image@digest>`, exit 2, never pulls by itself), or a failed make
   (exit 1). `tools/switch-build.sh clean <dir>` runs `make clean` the same way.
3. **Hello world** `tests/switch/hello/` (`Makefile` from libnx's standard template, rewritten for this project;
   `source/main.c` written for this project; `TARGET := hello`, not the template's folder name, which would be
   `project` under the mount): `consoleInit(NULL)`, a pad set up with `padConfigureInput` and
   `padInitializeDefault`, prints `hello from libnx` and a frame counter, loops with `appletMainLoop()`, exits on +.
   APP_TITLE "Hello Switch", APP_AUTHOR "ps3-homebrew". These are the libnx calls 024 replaces by symbol.
4. **Reproducible:** two builds from clean give byte-identical `.elf` files (checked), so 024's tests can rely on
   fixed addresses.
5. **What the ELF is** (measured at plan review, for 024): an AArch64 (`e_machine` 183), little-endian,
   **position-independent** ELF (`ET_DYN`), entry 0 at crt0's `_start`, 3 LOAD segments, relocations as RELR only
   (17 entries, 387 locations; `DT_RELASZ` 0), TLS read through `__aarch64_read_tp` (`-mtp=soft`), and crt0 runs
   `__nx_dynamic` (applies the relocations) and `__libnx_init` before `main`. Symbols include `main`, `consoleInit`,
   `padUpdate`, `appletMainLoop`. The NRO packs it. The docs record this with `readelf` output and the ELF's SHA-256,
   so 024 knows it must apply RELR, stand in for `__aarch64_read_tp` and replace crt0's start-up.
6. **No libnx ELF is ever committed.** The image's prebuilt newlib carries `__FILE__` paths from devkitPro's build
   machine that contain a developer's login name, which the no-personal-data rule keeps out of the repo, and
   `.gitignore` already ignores `*.elf`. **Route for 024 (recorded, not built here):** the lanes container has no
   Docker; 024 copies the image's `/opt/devkitpro` once into a Docker volume (as `ps3dev-opt` holds the PS3 SDK) and
   mounts it in the lanes container, so the host lane builds its libnx test programs itself.
7. **Docs** `docs/switch-toolchain.md`: Route, Versions, Build, What a cloud agent can do (only with a mirror of the
   image or an authenticated Docker Hub pull; devkitPro's servers refuse it), Output (decisions 5 and 6).
   `docs/cross-toolchains.md`'s "Switch homebrew toolchain" section points there. `docs/third-party.md` gains rows,
   all "not in the repo; in the Docker image", with each licence taken from the project's own upstream licence (the
   image's `$DEVKITPRO/licenses` holds only gdb, general-tools and switch-tools): devkitA64's GCC (GPL, libgcc under
   the GCC Runtime Library Exception), binutils (GPL), newlib (its BSD-style licences), libnx (ISC), switch-tools
   (ISC), and the libnx template the Makefile comes from (switch-examples, public domain).

## Acceptance criteria (testable)
- [ ] `tools/switch-build.sh tests/switch/hello` (in a copy, by an absolute and by a relative path) builds
      `hello.elf` and `hello.nro`; the ELF is AArch64, `DYN`, little-endian, with RELR relocations, `DT_RELASZ` 0,
      `_start` at 0 and the symbols `main`, `consoleInit`, `padUpdate` and `appletMainLoop`.
- [ ] Two clean builds give byte-identical `hello.elf`.
- [ ] The image is used only by digest, with `--pull=never` and `--user`; with the digest altered, the script exits
      2.
- [ ] `.pipeline/005-switch-homebrew-toolchain/checks.sh` ends `ALL CHECKS PASSED` (run on the Mac, which has
      Docker and the image).

## Files in scope
- `tools/switch-build.sh` - build wrapper
- `tests/switch/hello/Makefile`, `tests/switch/hello/source/main.c` - the hello world
- `docs/switch-toolchain.md`, `docs/cross-toolchains.md`, `docs/third-party.md`
- `.gitignore` - `*.nro`, `*.nacp`, `*.map`, `*.lst` if not already covered

## Steps
1. The hello world and the script; build it twice and compare.
2. Read the licences in the image; write the docs and rows.
3. `checks.sh` passes.

## Edge cases
- Paths with spaces (the repo's own path has spaces): the script quotes every path.
- Docker missing or not running: a clear message and exit 2.
- Outputs owned by the calling user, not root; `clean` leaves no build folder.
- Byte order: the Switch is little-endian; nothing here crosses to the PS3 yet (024 does).

## Lanes and checks
- none (no lane runs Switch code). `checks.sh` builds the hello world on the Mac with Docker.

## Checks for the owner
none (nothing to see or hear; running on a Switch is out of scope).

## Plan review triage
The adversary's review (`00-plan-review.md`, verdict PLAN_CHANGES) was accepted in full:
- **Major, "static ELF":** the measured PIE layout is decision 5; checks assert it.
- **Major, licences:** rows for GCC/libgcc, binutils, newlib, libnx, switch-tools and the template, from upstream
  licences; checks look for newlib too.
- **Major, 024's route:** no ELF is committed (a login name in newlib's paths); 024 mounts the toolchain in the
  lanes from a volume (decision 6); the map file is printed.
- **Minor:** `TARGET := hello`; absolute paths; `.gitignore` entries; `--pull=never` and `--user` required and
  grepped, since OrbStack hides the ownership and pull outcomes; the fixed `/project` mount and the SHA-256 recorded.
- **Nit:** GCC, binutils and newlib versions recorded.
