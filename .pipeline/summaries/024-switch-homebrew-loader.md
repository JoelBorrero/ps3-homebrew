---
status: done
base_sha: 703e7ed
rounds: 1 of 3
---
# 024: Switch homebrew loader

**Goal:** 005's libnx hello world is translated to C and runs in a lane: its position-independent ELF is loaded at a
fixed base with its relocations applied, starts at `main` without libnx's start-up code, and its libnx calls go by
symbol to runtime wrappers; the output matches what the program prints for a scripted pad.

## What changed
- **`translator/recomp.py`**: `--nx-map` (with `--stats`, `--functions`, `--lib-calls`), `--nx-list` and `--relocs`.
  An `NxImage` accepts AArch64 `ET_DYN` only, decodes RELR per the gABI and applies it little-endian to the whole
  image at base 0x10000000, and refuses RELA, REL, JMPREL, PT_TLS, PT_INTERP and malformed RELR (exit 2). The 7
  measured libnx calls go to `rt_nx_<name>`; newlib's `puts` and `printf` to 023's wrappers. A small `nx_entry` stub
  sets x0 = x1 = 0 and jumps to `main`, so 023's `rt_start` is unchanged.
- **`translator/runtime/nx.c`**: the 7 wrappers; the pad is scripted (+ from the 4th `padUpdate`).
- **`tools/host-lane.sh`**: a test folder with `generate.sh` has it run first (repo root, 120 s timeout) into a fresh
  temporary folder, added with `-I`; nothing is written in the repo.
- **`tools/devkitpro-volume.sh`**: copies the pinned image's `/opt/devkitpro` into the `devkitpro-opt` volume
  (`--pull=never`; verifies and records an existing copy).
- **New lane `switch-host`** (`AGENTS.md`): `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` with the
  volume mounted at `/opt/devkitpro`; test `tests/switch-host/xlat_nxhello`.
- **Docs**: "libnx programs (024)" in `docs/translator.md`; "The lanes" in `docs/switch-toolchain.md`.

## Decisions
- libnx tests have their own lane, so the host lane never needs devkitPro (cloud sessions cannot get it).
- No TLS support: the program has no TLS segment and never reads the thread pointer (measured); PT_TLS is refused.
- `read_map` keeps only allocated output sections for `--nx-map`: devkitA64's map puts debug sections at address 0.
- Nothing built or generated from a libnx program is committed (005).

## Deferred
- Volume script's replace order, overlapping RELR locations, build-id bytes, PS3 wrappers for 025 (`backlog.md`).

## Lanes and results
- switch-host: `host lane: 1 passed, 0 failed`; without the volume `FAIL ... (generate)`.
- host: `host lane: 22 passed, 0 failed`, with and without the volume; 023's regenerated files unchanged.
- The generated C compiles with `ppu-gcc`; `--relocs` matches `readelf -rW` (387 locations).
- `checks.sh`: ALL CHECKS PASSED (implementer, adversary, and the main session after triage).
- `tools/devkitpro-volume.sh` ran on the Mac: it verified the existing volume against the image and recorded it; a
  second run did nothing. Nothing was pulled.

## Owner's checks and results
None.

## Plan doc update
The Claude Docs connector refused access from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`): Status board: 024 Done. "Where we are": 024 added with a sentence; "Done":
020 to 024; "Next": 017 once 013 is closed, and 025. The changes listed in 005's, 016's and 020's to 023's summaries
are also still to make.
