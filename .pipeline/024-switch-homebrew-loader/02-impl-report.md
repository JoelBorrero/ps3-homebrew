---
status: ready-for-review
round: 1
---
# Implementation report

The plan has no "Checks for the owner", so the status is `ready-for-review`.

## Done (map to acceptance criteria)
- [x] **switch-host lane:** in the lanes container with `devkitpro-opt` mounted,
      `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` prints `PASS tests/switch-host/xlat_nxhello` and
      `host lane: 1 passed, 0 failed`. With `DEVKITPRO=/nonexistent` it prints
      `FAIL tests/switch-host/xlat_nxhello (generate)` (the message names the missing toolchain) and `0 passed, 1 failed`.
- [x] **host lane unchanged:** `bash tools/host-lane.sh` ends `host lane: 22 passed, 0 failed`, with `DEVKITPRO` set to
      the volume and to `/nonexistent` (checks.sh section 2). Tests without `generate.sh` are compiled exactly as
      before (the `-I <out dir>` is added only when a folder has `generate.sh`).
- [x] **`--relocs`:** 387 lines, each `<address+0x10000000> <word+0x10000000>`; the addresses equal readelf's 387
      locations and each value is the file's word plus the base (checked by checks.sh's Python, with the awk fix below).
- [x] **`--lib-calls` / `--functions`:** `--lib-calls hello.elf --nx-map hello.map` lists `appletMainLoop consoleExit
      consoleInit consoleUpdate padConfigureInput padInitializeWithMask padUpdate printf puts`, all in `--nx-list` or
      `--lib-list`; `--functions` lists `main` alone.
- [x] **Refusals, exit 2 with a message:** a static non-PIE ELF with `--nx-map`:
      `recomp: s.elf: not a position-independent executable (e_type 2, ET_DYN needed with --nx-map)`; the hello world
      linked with `-z nopack-relative-relocs`: `recomp: rela.elf: has RELA relocations (DT_RELASZ 9288); only RELR
      relocations are supported`. Also tried by hand: a RELR table starting with a bitmap, and a location in `.bss`
      (patched copies in scratch), each refused with its message.
- [x] **ppu-gcc:** the generated `nxhello.c` with the runtime compiles with `ppu-gcc -std=c11 -O2 -Wall -Wextra -Werror -c`
      (checks.sh section 3).
- [x] **Nothing from a libnx program in the repo:** the ELF, map, NRO and `nxhello.c` are made only in the lane's (or
      checks') temporary folder; `git status` shows only the files in scope.
- [ ] **checks.sh ends `ALL CHECKS PASSED`:** it does not, for one reason: checks.sh's own readelf parsing is wrong (see
      "Known gaps"). Everything else passes; with the one-line fix below applied to a scratch copy, the copy prints
      `ALL CHECKS PASSED`.

What was built:
- `tools/devkitpro-volume.sh` (pinned digest, `--pull=never`, exit 2 without Docker or the image): a recorded copy is
  left alone; a copy with no record is compared with the image (`diff -r --no-dereference`) and recorded when equal;
  otherwise it copies into `devkitpro.new` and moves it in place only when complete. The record is
  `.devkitpro-source` (the digest) at the volume's root, outside the mounted `devkitpro/` subpath.
- `tools/host-lane.sh`: the `generate.sh` rule (decision 2): from the repo root, `timeout -k 5 120 bash
  "<abs test>/generate.sh" "$W/gen"` (fresh folder per test), `FAIL <test> (generate)` with its output on failure or
  timeout, then `-I "$W/gen"`.
- `translator/recomp.py`: `--nx-map` (also for `--stats`, `--functions`, `--lib-calls`), `--nx-list`, `--relocs`;
  class `NxImage` (ET_DYN check, PT_INTERP/PT_TLS refused, dynamic section read, RELA/REL/JMPREL refused, gABI RELR
  decode, relocation applied little-endian to the whole file image before 023's keep/drop of library bytes,
  everything moved to `NX_BASE = 0x10000000`); `NX_LIB` (the 7 measured names); `wrapper_c` maps them to `rt_nx_<name>`;
  `LibProgram(data, map, nx)` reuses 023's code; `generate_lib` adds the entry function for `--nx-map` only.
  023's output is byte-identical: `tests/translator/regenerate.sh` run in a scratch copy of the repo reproduced every
  committed file in `tests/` (`diff -r` empty).
- `translator/runtime/nx.c` (included by `runtime.c` after `libc.c`) and its declarations in `guest.h`: the 7 wrappers
  as decision 5 says (consoleInit returns a zeroed 64-byte guest heap block; padInitializeWithMask zeroes the 48-byte
  PadState; padUpdate is the call-count script; appletMainLoop returns 1; the rest do nothing).
- `tests/switch-host/xlat_nxhello/{main.c,generate.sh}`, `tests/switch-host/xlat_nxhello.expected` (the planned bytes).
- Docs: `docs/translator.md` "libnx programs (024)" (with an `nx-list` block like `lib-list`), `docs/switch-toolchain.md`
  "The lanes" (volume script, full lanes command, why the lane's ELF differs from 005's hash), `AGENTS.md` lane row
  `switch-host` and the Toolchain line.

## Deviations from plan (and why)
- **How x0 = x1 = 0 reaches `main`.** `rt_start` (in `libc.c`, not in the files in scope) always sets x0 = 1 and
  x1 = argv before jumping to `rt_program.main_addr`. To keep `rt_start` and `libc.c` unchanged, the generated C for
  `--nx-map` has a small function `nx_entry` in its dispatch table at `0x10000000 - 0x10` (no code is there) that sets
  x0 = x1 = 0 and goes to `main`; `main_addr` is that address. x30 stays `RT_RET_MAIN`, so `main`'s return ends the
  program as in 023. This is the "same entry hook" (`main_addr`), but the start address is the entry function's, not
  `main`'s own.
- **Map entries outside allocated output sections are ignored with `--nx-map`.** Not in the plan, needed: devkitA64's
  map puts `main.o`'s `.debug_*` and `.comment` input sections at address 0, inside `.text`'s range (0 to 0x210c8),
  so 023's rule would take them as code (overlap error). `read_map` got an optional `outputs` flag that also returns
  each entry's output section (023's call is unchanged); `--nx-map` keeps entries whose output section is an
  allocated ELF section.
- **PT_TLS refused.** The plan says the ELF has none; `--nx-map` exits 2 on one rather than ignoring it.
- **Decision 6 names `tests/host/xlat_nxhello.expected`**; decisions 3, "Files in scope" and checks.sh say
  `tests/switch-host/xlat_nxhello.expected`, which is what was written.

## Lanes run
All in the lanes container (`ps3-homebrew-lanes`, `--platform linux/amd64`, `ps3dev-opt` at `/opt`, `devkitpro-opt`
mounted at `/opt/devkitpro` with `volume-subpath=devkitpro`), from the repo root.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - `PASS tests/switch-host/xlat_nxhello`,
  `host lane: 1 passed, 0 failed`.
- host (regression): `bash tools/host-lane.sh` - `host lane: 22 passed, 0 failed`.
- checks: `PRIVATE_WORDS=<word list> bash .pipeline/024-switch-homebrew-loader/checks.sh` - one line
  `FAIL: --relocs does not match readelf and the base (...)`, then `CHECKS FAILED` (cause below). The same script with
  only the awk line fixed (scratch copy) - `ALL CHECKS PASSED`.
- `tools/devkitpro-volume.sh`, run on the owner's Mac (not in the container; Docker 29.8.2, the volume already
  existed, made by hand before this ticket, with no record): first run printed
  `devkitpro-volume: devkitpro-opt holds a toolchain with no record of its source; comparing it with the image`, then
  `devkitpro-volume: devkitpro-opt matches devkitpro/devkita64@sha256:1fc388c3…; recorded`, exit 0 (8 s). Second run:
  `devkitpro-volume: devkitpro-opt already holds the toolchain from devkitpro/devkita64@sha256:1fc388c3…; nothing to
  do`, exit 0. Nothing was pulled; the volume's contents were not changed apart from the new `.devkitpro-source`.

## Known gaps / doubts
- **checks.sh is wrong in section 3 (`--relocs`).** binutils 2.45.1's `readelf -rW` prints each RELR entry's first
  location on the entry's own line, after an index (`0000:  000000000002a000 000000000002a000  __frame_dummy_...`), and
  only the other locations alone on a line. The awk keeps only lines whose first field is hex, so it collects 370 of
  the 387 locations (counted with that awk on the lane's ELF), so the address comparison fails. The exact fix, in
  `.pipeline/024-switch-homebrew-loader/checks.sh` (the line that writes `$L/re.addr`):

  ```
  -    /opt/devkitpro/devkitA64/bin/aarch64-none-elf-readelf -rW "$E" | awk '$1 ~ /^[0-9a-f]+$/ {print $1}' | sort > "$L/re.addr"
  +    /opt/devkitpro/devkitA64/bin/aarch64-none-elf-readelf -rW "$E" | awk '$1 ~ /^[0-9]+:$/ {print $3; next} $1 ~ /^[0-9a-f]+$/ {print $1}' | sort > "$L/re.addr"
  ```

  With it the script prints `ALL CHECKS PASSED` (run as above). I did not edit checks.sh.
- The plan says 023's map rule alone selects only `main.o`'s code on devkitA64's map; it selects `main.o`'s debug
  sections too (they are at 0, inside `.text`). Fixed with the output-section filter (see Deviations).
- The lane's ELF differs per build folder (debug paths, build id); the generated C's data can include the build-id
  note, so `nxhello.c` may differ between runs while its code and output do not. Nothing of it is kept.
- The generated C's data includes newlib's merged strings (with the build-machine paths). It exists only in temporary
  folders; nothing of it was written to the repo or this report.
- The big-endian lane and the PS3 run are 025's (non-goal); only the `ppu-gcc` compile is checked here.

## Owner's checklist and results
none
