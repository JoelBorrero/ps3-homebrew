---
status: draft
ticket: 024
base_sha: 703e7ed
lanes: host
round: 1
---
# 024: Switch homebrew loader

## Goal
005's libnx hello world (`tests/switch/hello`) is translated to C and runs in the host lane: its position-independent
ELF is loaded at a fixed base with its RELR relocations applied, it starts at `main` without libnx's start-up code,
and the libnx functions it calls (console, pad, applet) go by symbol to small runtime wrappers, as 023 does for the C
library. Its output matches the output the program defines for a scripted pad. The ELF, its map and the generated C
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
   (Docker 26 or later; the Mac has 29.8.2), so `DEVKITPRO=/opt/devkitpro` is the same path as in the image and the
   build is byte-identical to 005's (measured while planning: SHA-256 `6fca06b5…` in the lanes container).
   `AGENTS.md`'s toolchain section and `docs/switch-toolchain.md` give the full lanes command. A cloud session without
   the volume cannot run this test (it fails, it is never skipped), as `docs/switch-toolchain.md` already says.
2. **A generate step in the host lane.** `tools/host-lane.sh` gains one rule: a test folder that holds `generate.sh`
   has it run first as `bash generate.sh <out dir>` (a fresh empty folder in the lane's temporary space); a non-zero
   exit is `FAIL <test> (generate)` with its output; then the folder's `.c` files are compiled as today with
   `-I <out dir>` added. Tests without `generate.sh` are compiled exactly as before. Nothing generated is written
   inside the repo.
3. **The test** `tests/host/xlat_nxhello/`: `generate.sh` copies `tests/switch/hello` to the out dir, builds it with
   `make` (DEVKITPRO from the environment, default `/opt/devkitpro`), and runs `translator/recomp.py hello.elf
   nxhello.c --nx-map build/hello.map`; `main.c` is two `#include` lines (the runtime and `nxhello.c`), as 023's
   tests; `xlat_nxhello.expected` is the output below, written by hand from the program's source.
4. **Translator `--nx-map`.** Like `--map` (023), with these differences:
   - It accepts AArch64 `ET_DYN` ELFs and refuses others; the program's own objects are the map's input files not
     under `$DEVKITPRO` (by path prefix `/opt/devkitpro/`), so `main.o` and nothing of libnx, newlib or crt0.
   - **Load base:** the image is placed at a fixed non-zero base `B = 0x10000000` (64 KiB aligned): every segment,
     symbol and branch target is the link address plus B, and every RELR location in the data image gets B added at
     translation time (RELR is decoded per the ELF gABI: an even entry is an address, an odd entry a bitmap of the
     next 63 words). Any other dynamic relocation (`DT_RELA` with a size, `DT_REL`, `DT_JMPREL`) is refused.
   - **Entry:** the runtime calls `main(0, 0)` (x0 = 0, x1 = 0) on its stack, not `_start`; `__nx_dynamic` and
     `__libnx_init` are never run (their work is done at translation time or by the wrappers).
   - **TLS:** `__aarch64_read_tp` is replaced by symbol: it returns the guest address of a zeroed block in the runtime
     of at least the ELF's TLS segment size plus libnx's 16-byte thread pointer offset (the size taken from the ELF).
   - Data: all of the image's data bytes are emitted into the generated C, as 023 does; the C is never committed.
5. **libnx by symbol.** A list `NX_LIB` in `recomp.py` (printed by `--nx-list`) and wrappers in a new
   `translator/runtime/nx.c` (included by `runtime.c` like `libc.c`). The exact symbols are those `main.o` calls,
   measured with `--lib-calls`: inline libnx helpers (such as `padGetButtonsDown`, if inline) are part of `main.o`
   and translated, so the pad wrapper fills the libnx 4.12.0 `PadState` fields they read. Expected set (to confirm by
   measurement): `consoleInit` (returns a guest pointer to a zeroed block the size of `PrintConsole`), `consoleUpdate`
   and `consoleExit` (no output of their own), `padConfigureInput` (no-op), the function `padInitializeDefault`
   reaches (`padInitializeWithMask`, records the pad), `padUpdate` (scripted: `buttons_cur` is 0 for the first 3 calls
   and `HidNpadButton_Plus` from the 4th; `buttons_old` is the previous `buttons_cur`), `appletMainLoop` (returns 1),
   and `__aarch64_read_tp`. Calls into newlib (`printf`, `puts`, ...) go to 023's wrappers by the same symbol names;
   a call to any other library symbol stops translation with an error naming it, as in 023.
6. **Expected output** (`tests/host/xlat_nxhello.expected`), from the source with the scripted pad: `hello from
   libnx\n`, `press + to exit\n`, then `\x1b[4;1Hframe 0`, `\x1b[4;1Hframe 1`, `\x1b[4;1Hframe 2` with no newlines,
   then exit status 0. The escape bytes are written as they are.
7. **PS3 compile check.** The generated `nxhello.c` with the runtime compiles with `ppu-gcc -std=c11 -O2 -Wall
   -Wextra -Werror -c` (as 020 to 023), in checks.sh.
8. **Docs.** `docs/translator.md` gains "libnx programs (024)": `--nx-map`, the base, RELR, TLS, the wrapper list, and
   why nothing is committed; `docs/switch-toolchain.md` gains the volume and lanes command; `AGENTS.md`'s Toolchain
   section names `tools/devkitpro-volume.sh`. No new third-party file (005's rows cover the image).

## Acceptance criteria (testable)
- [ ] In the lanes container with the volume mounted, `bash tools/host-lane.sh` ends `host lane: <n> passed, 0
      failed` with n = the number of tests in `tests/host` (one more than before), `PASS .../xlat_nxhello` included.
- [ ] Every other host-lane test passes unchanged; without the volume, `xlat_nxhello` fails with
      `FAIL ... (generate)` and the others still pass.
- [ ] `recomp.py --lib-calls hello.elf --nx-map ...` lists only symbols in `NX_LIB` or 023's list; `--functions`
      lists `main` and nothing from libnx or newlib.
- [ ] A refused input: a static non-PIE ELF given `--nx-map`, and an ELF with a RELA size, each exit 1 with a message.
- [ ] The generated C compiles with `ppu-gcc` (decision 7).
- [ ] Nothing built or generated from a libnx program is in the repo.
- [ ] `.pipeline/024-switch-homebrew-loader/checks.sh` ends `ALL CHECKS PASSED`.

## Files in scope
- `translator/recomp.py` - `--nx-map`, `--nx-list`, base, RELR, the TLS hook
- `translator/runtime/nx.c`, `translator/runtime/runtime.c`, `translator/runtime/guest.h` - wrappers and entry
- `tools/host-lane.sh` - the `generate.sh` rule
- `tools/devkitpro-volume.sh` - the volume
- `tests/host/xlat_nxhello/main.c`, `tests/host/xlat_nxhello/generate.sh`, `tests/host/xlat_nxhello.expected`
- `docs/translator.md`, `docs/switch-toolchain.md`, `AGENTS.md`

## Steps
1. The volume script and the host-lane rule.
2. `--nx-map`: ELF and map reading, base, RELR, own objects; measure the calls `main.o` makes.
3. The wrappers, the entry and TLS; the test and its expected output.
4. Docs; checks.sh passes.

## Edge cases
- RELR: an entry list that starts with a bitmap, or a bitmap whose address word was not set, is refused.
- A relocated location outside every LOAD segment's file bytes (or in `.bss`) is refused.
- Byte order: guest memory stays little-endian (`guest.h`); relocated words are written little-endian.
- Determinism: the scripted pad depends only on the call count; no clock.
- Paths with spaces: the repo's path has spaces; `generate.sh` and the lane quote every path.

## Lanes and checks
- host: `bash tools/host-lane.sh`, in the lanes container with `devkitpro-opt` mounted, ends `host lane: <n> passed,
  0 failed` (n = all tests in `tests/host`).

## Checks for the owner
none (the program's output is checked by the lane; running on a Switch is out of scope).
