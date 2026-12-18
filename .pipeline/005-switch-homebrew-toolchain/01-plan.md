---
status: draft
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
   2026-02-19). Versions in it: devkitA64 r29.2, libnx 4.12.0, switch-tools 1.13.1. The script never pulls by tag.
   devkitPro's package servers are not used (they refuse cloud machines, 004).
2. **Build script** `tools/switch-build.sh <dir>`: runs `make` for the libnx project in `<dir>` inside the pinned
   image (`docker run --rm --platform linux/amd64 -v <dir>:/project -w /project <image@digest> make`), as the
   calling user's uid and gid so outputs are not owned by root, and prints `switch-build: <name>.elf <bytes>` and
   `switch-build: <name>.nro <bytes>`. Errors: missing Docker, missing image (`switch-build: image not present; pull
   it with: docker pull --platform linux/amd64 <image@digest>`, exit 2, never pulls by itself), or a failed make
   (exit 1). `tools/switch-build.sh clean <dir>` runs `make clean` the same way.
3. **Hello world** `tests/switch/hello/` (`Makefile` from libnx's standard template, rewritten for this project;
   `source/main.c` written for this project): `consoleInit(NULL)`, a pad set up with `padConfigureInput` and
   `padInitializeDefault`, prints `hello from libnx` and a frame counter, loops with `appletMainLoop()`, exits on +.
   APP_TITLE "Hello Switch", APP_AUTHOR "ps3-homebrew". These are the libnx calls 024 replaces by symbol.
4. **Reproducible:** two builds from clean give byte-identical `.elf` files (checked), so 024's tests can rely on
   fixed addresses.
5. **What the ELF is:** a static AArch64 ELF (`e_machine` 183), little-endian, with symbols (`main`, `consoleInit`,
   `padUpdate`, `appletMainLoop`), and the NRO packs it. Recorded in the docs with `readelf` output for 024.
6. **Docs** `docs/switch-toolchain.md`: Route, Versions, Build, What a cloud agent can do (only with a mirror of the
   image or an authenticated Docker Hub pull; devkitPro's servers refuse it), Output. `docs/cross-toolchains.md`'s
   "Switch homebrew toolchain" section points there. `docs/third-party.md` gains rows for devkitA64 (GCC, GPL),
   libnx (ISC) and switch-tools (ISC/GPL as their licence files say, read from `$DEVKITPRO/licenses` in the image),
   all "not in the repo; in the Docker image".

## Acceptance criteria (testable)
- [ ] `tools/switch-build.sh tests/switch/hello` (in a copy) builds `hello.elf` and `hello.nro`; the ELF is
      AArch64, static, little-endian and has the symbols `main`, `consoleInit`, `padUpdate` and `appletMainLoop`.
- [ ] Two clean builds give byte-identical `hello.elf`.
- [ ] The image is used only by digest; with the digest altered, the script exits 2 without pulling.
- [ ] `.pipeline/005-switch-homebrew-toolchain/checks.sh` ends `ALL CHECKS PASSED` (run on the Mac, which has
      Docker and the image).

## Files in scope
- `tools/switch-build.sh` - build wrapper
- `tests/switch/hello/Makefile`, `tests/switch/hello/source/main.c` - the hello world
- `docs/switch-toolchain.md`, `docs/cross-toolchains.md`, `docs/third-party.md`
- `.gitignore` only if build outputs under `tests/switch/` need an entry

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
