---
status: approved
ticket: 024
base_sha: 703e7ed
lanes: switch-host
round: 1
---
# 024: Switch homebrew loader

## Goal
005's libnx hello world (`tests/switch/hello`) is translated to C and runs in the host lane: its position-independent
ELF is loaded at a fixed base with its RELR relocations applied, it starts at `main` without libnx's start-up code,
and the libnx functions it calls (console, pad, applet) go by symbol to small runtime wrappers, as 023 does for the C
library. Its output matches the output the program defines for a scripted pad, in a new lane, `switch-host`, so
that the shared host lane never needs devkitPro (cloud sessions cannot get it, 005). The ELF, its map and the generated C
are made during the lane and never committed (005: devkitPro's newlib carries a developer's login name).

## Non-goals
- The big-endian lane and the PS3 (025): the generated C is only compiled with `ppu-gcc`, as in 020 to 023.
- Graphics, sound, files, threads, services, NRO loading: only what the hello world calls.
- Any libnx or newlib code translated: only the program's own objects are, as in 023.
- Changing other translator tests or their committed files.

## Decisions
1. **The toolchain in the lanes.** `tools/devkitpro-volume.sh` (run once on the owner's Mac) copies the pinned image's
   `/opt/devkitpro` into a Docker volume `devkitpro-opt`, with `--pull=never`, and refuses if the image is missing.
   The lanes container then also gets `--mount type=volume,src=devkitpro-opt,dst=/opt/devkitpro,volume-subpath=devkitpro`
   (Docker 26 or later; the Mac has 29.8.2), so `DEVKITPRO=/opt/devkitpro` is the same path as in the image. (A
   build in `/project` there matches 005's SHA-256; the lane builds in a temporary folder, whose path and build id
   differ, which does not matter since nothing it makes is kept.) The implementation report records one real run of
   the script on the Mac.
   `AGENTS.md`'s toolchain section and `docs/switch-toolchain.md` give the full lanes command.
   **A new lane `switch-host`** (row in `AGENTS.md`'s lane table: agents with devkitPro's volume, the host's `gcc`,
   command `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`): it holds the libnx tests, so the `host` lane
   stays as it is and passes anywhere. Without the volume the `switch-host` lane fails (never skipped).
2. **A generate step in `tools/host-lane.sh`.** One rule: a test folder that holds `generate.sh` has it run first as
   `timeout 120 bash "<test>/generate.sh" "<out dir>"` from the repo root (a fresh empty folder in the lane's
   temporary space; the script also finds the repo from its own path, quoted for spaces); a non-zero exit or the
   timeout is `FAIL <test> (generate)` with its output; then the folder's `.c` files are compiled as today with
   `-I <out dir>` added. Tests without `generate.sh` are compiled exactly as before. Nothing generated is written
   inside the repo.
3. **The test** `tests/switch-host/xlat_nxhello/`: `generate.sh` copies `tests/switch/hello` to the out dir, builds it with
   `make` (DEVKITPRO from the environment, default `/opt/devkitpro`), and runs `translator/recomp.py hello.elf
   nxhello.c --nx-map build/hello.map`; `main.c` is two `#include` lines (the runtime and `nxhello.c`), as 023's
   tests; `tests/switch-host/xlat_nxhello.expected` is the output below, written by hand from the program's source.
4. **Translator `--nx-map`.** Like `--map` (023), with these differences:
   - It accepts AArch64 `ET_DYN` ELFs and refuses others (exit 2 with a message, as `recomp.py` refuses input); the
     program's own objects come from 023's rule unchanged (measured: devkitA64's map parses and only `main.o` is
     selected; crt0 is a `libnx.a` member).
   - **Load base:** the image is placed at a fixed non-zero base `B = 0x10000000` (64 KiB aligned): every segment,
     symbol and branch target is the link address plus B, and every RELR location in the data image gets B added at
     translation time (RELR is decoded per the ELF gABI: an even entry is an address, an odd entry a bitmap of the
     next 63 words), on the whole image before library bytes are dropped or kept. Any other dynamic relocation
     (`DT_RELA` with a size, `DT_REL`, `DT_JMPREL`) is refused (exit 2). `recomp.py --relocs <elf>` lists each
     relocated address and its new value, one per line, so the decoder is checked against `readelf -rW` (387
     locations, none in `main.o`'s bytes, as measured).
   - **Entry:** the generated C sets the start address to `main`'s (plus B) and x0 = x1 = 0 through the same entry
     hook 023's generated programs use, so `rt_start` is unchanged; `__nx_dynamic` and `__libnx_init` are never run
     (measured: `main.o` reads nothing they set up).
   - **No TLS:** the ELF has no `PT_TLS` segment and `main.o` never calls `__aarch64_read_tp` (measured), so there is
     no TLS hook; a call to it would stop translation like any unknown symbol.
   - Data: all of the image's data bytes are emitted into the generated C, as 023 does; the C is never committed.
5. **libnx by symbol.** A list `NX_LIB` in `recomp.py` (printed by `--nx-list`) and wrappers in a new
   `translator/runtime/nx.c` (included by `runtime.c` like `libc.c`). The exact symbols are those `main.o` calls,
   measured at plan review: `NX_LIB` is `consoleInit` (returns a non-zero guest pointer; `main` ignores it),
   `consoleUpdate` and `consoleExit` (no output of their own), `padConfigureInput` (no-op), `padInitializeWithMask`
   (`padInitializeDefault` is inline; zeroes the guest `PadState`), `padUpdate` (scripted: `buttons_cur`, at offset
   0x10, is 0 for the first 3 calls and `HidNpadButton_Plus` (bit 10) from the 4th; `buttons_old`, at 0x18, is the
   previous `buttons_cur`; the inline `padGetButtonsDown` reads both) and `appletMainLoop` (returns 1). GCC turns the
   two plain `printf` calls into `puts`, so newlib's `puts` and `printf` go to 023's wrappers by the same names;
   a call to any other library symbol stops translation with an error naming it, as in 023.
6. **Expected output** (`tests/switch-host/xlat_nxhello.expected`), from the source with the scripted pad: `hello from
   libnx\n`, `press + to exit\n`, then `\x1b[4;1Hframe 0`, `\x1b[4;1Hframe 1`, `\x1b[4;1Hframe 2` with no newlines,
   then exit status 0. The escape bytes are written as they are.
7. **PS3 compile check.** The generated `nxhello.c` with the runtime compiles with `ppu-gcc -std=c11 -O2 -Wall
   -Wextra -Werror -c` (as 020 to 023), in checks.sh.
8. **Docs.** `docs/translator.md` gains "libnx programs (024)": `--nx-map`, the base, RELR, TLS, the wrapper list, and
   why nothing is committed; `docs/switch-toolchain.md` gains the volume and lanes command; `AGENTS.md`'s Toolchain
   section names `tools/devkitpro-volume.sh`. No new third-party file (005's rows cover the image).

## Acceptance criteria (testable)
- [ ] In the lanes container with the volume mounted, `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`
      ends `host lane: 1 passed, 0 failed` with `PASS .../xlat_nxhello`; without the volume it fails
      `(generate)`.
- [ ] `bash tools/host-lane.sh` (the `host` lane) still passes every test in `tests/host`, with or without the
      volume.
- [ ] `--relocs` lists the same 387 addresses as `readelf -rW`, each value the original word plus 0x10000000.
- [ ] `recomp.py --lib-calls hello.elf --nx-map ...` lists only symbols in `NX_LIB` or 023's list; `--functions`
      lists `main` and nothing from libnx or newlib.
- [ ] A refused input: a static non-PIE ELF given `--nx-map`, and an ELF with a RELA size, each exit 2 with a message.
- [ ] The generated C compiles with `ppu-gcc` (decision 7).
- [ ] Nothing built or generated from a libnx program is in the repo.
- [ ] `.pipeline/024-switch-homebrew-loader/checks.sh` ends `ALL CHECKS PASSED`.

## Files in scope
- `translator/recomp.py` - `--nx-map`, `--nx-list`, `--relocs`, base, RELR
- `translator/runtime/nx.c`, `translator/runtime/runtime.c`, `translator/runtime/guest.h` - wrappers and entry
- `tools/host-lane.sh` - the `generate.sh` rule
- `tools/devkitpro-volume.sh` - the volume
- `tests/switch-host/xlat_nxhello/main.c`, `tests/switch-host/xlat_nxhello/generate.sh`,
  `tests/switch-host/xlat_nxhello.expected`
- `docs/translator.md`, `docs/switch-toolchain.md`, `AGENTS.md` (Toolchain section and the lane table)

## Steps
1. The volume script and the host-lane rule.
2. `--nx-map`: ELF and map reading, base, RELR and `--relocs`.
3. The wrappers and the entry; the test and its expected output.
4. Docs; checks.sh passes.

## Edge cases
- RELR: an entry list that starts with a bitmap, or a bitmap whose address word was not set, is refused.
- A relocated location outside every LOAD segment's file bytes (or in `.bss`) is refused.
- Byte order: guest memory stays little-endian (`guest.h`); relocated words are written little-endian.
- Determinism: the scripted pad depends only on the call count; no clock.
- Paths with spaces: the repo's path has spaces; `generate.sh` and the lane quote every path.

## Lanes and checks
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`, in the lanes container with
  `devkitpro-opt` mounted, ends `host lane: 1 passed, 0 failed`.
- host (regression, as checks.sh runs it): `bash tools/host-lane.sh` passes every test in `tests/host`.

## Checks for the owner
none (the program's output is checked by the lane; running on a Switch is out of scope).

## Plan review triage
The adversary's review (`00-plan-review.md`, verdict PLAN_CHANGES) was accepted in full:
- **Major, the host lane would need devkitPro:** a new lane `switch-host` for libnx tests (decision 1).
- **Major, exit status:** refusals exit 2, as `recomp.py` does.
- **Major, TLS:** no TLS segment and no thread-pointer read in `main.o` (measured); the hook is dropped and
  `NX_LIB` is the measured set.
- **Major, relocations unchecked:** `--relocs`, compared with `readelf -rW` and the base.
- **Minor:** the RELA link exports `DEVKITPRO`; `generate.sh` runs from the repo root under `timeout 120`; the
  entry uses 023's hook; the lane's ELF is not 005's bytes (nothing kept). **Nits:** the prefix rule dropped (023's
  rule suffices); `consoleInit`'s block size left free.
