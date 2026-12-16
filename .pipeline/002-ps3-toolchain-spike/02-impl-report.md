---
status: ready-for-review
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `tools/ps3dev-setup.sh`: host guard (`uname -s`/`-m`) first; pins `nightly-2026-12-16` and both SHA-256 sums;
      downloads with `curl -fsSL -o` into `mktemp -d`; verifies with `sha256sum`; unpacks into a staging folder inside
      the prefix (same filesystem) and renames into place; writes a stamp in each folder; second run prints
      `ps3dev: already installed` / `cg: already installed` with no network; an unstamped `ps3dev/` or `cg/` stops
      with a message naming the folder; `trap` removes the temp and staging folders; `apt-get` only for libraries
      `ldd` reports missing (small soname-to-package map; an unknown soname stops with a message).
- [x] `tools/ps3dev-env.sh`: sets `PS3DEV`, `PSL1GHT=$PS3DEV`, `PATH` (incl. `cgcomp`, `cgc`), `LD_LIBRARY_PATH`; safe
      under `set -u`.
- [x] `tools/build-sample.sh <workdir> [sample]`: git-only fetch of PSL1GHT at the pinned commit
      `17aa4365e5697663491f524bab9027ffa03ff74c` into `<workdir>/PSL1GHT` (via a `.tmp` folder, then rename), reuse if at
      the pin else fail, `make pkg`, prints `elapsed: <n> s`, `elf:`, `self:`, `pkg:`.
- [x] `docs/toolchain.md` with the six headings, measured times, `nproc`, installed size, type sizes from `ppu-gcc`.
- [x] `docs/third-party.md` rows for ps3dev SDK, Cg Toolkit, PSL1GHT; "No entries yet." removed.
- [x] `AGENTS.md` `## Toolchain` section (after `## Lanes`, 3 lines); `.pipeline/README.md` step 1 pushes with `-u`.
- [x] Nothing from the SDK, Cg or PSL1GHT in the repo; all downloads and builds were outside it.

Facts found (details in `docs/toolchain.md`):
- PSL1GHT commit: the SDK records it in `ps3dev/build.txt` (`PSL1GHT 17aa4365e5697663491f524bab9027ffa03ff74c ...`).
  It equals the plan's fallback commit, so the pinned commit is the SDK's own (not "assumed").
- SHA-256 of the files I downloaded: SDK `9093810820d58b06f3d28bcce138962a3f84e9c825a60e6add3664a15cf1d700`
  (300,304,545 bytes); Cg `e8ff01e6cc38d1b3fd56a083f5860737dbd2f319a39037528fb1a74a89ae9878` (24,829,131 bytes).
- `ppu-gcc` 13.2.0; pointer, long, long long, size_t 8 bytes, int 4 bytes; big-endian (from `-dM -E`).
- Measured (`nproc` = 4): SDK download 14 s (4.5 s in another run), Cg 1 s, SDK unpack 6 s, Cg unpack under 1 s, first
  full setup 56 s (incl. one `apt-get`, see doubts), fetch plus `rsxtest` build 3 s (`make pkg` 2 s), `checks.sh`
  26 s in total. Installed size: ps3dev 921,208 KB, cg 99,836 KB.
- Real install is at `/opt/ps3dev` and `/opt/cg` in this container.

## Deviations from plan (and why)
- none in what was built. Two wording points: the plan says "Cg cannot be redistributed"; Cg's licence text
  actually allows redistribution of unmodified binaries, but it is proprietary, so the repo still downloads it and
  stores none (`docs/toolchain.md` says what the licence says). The ps3dev repo has no licence file (checked in a
  clone), so its third-party row describes the bundled parts instead.

## Lanes run
`lanes: none`. Plan check script:
- `bash .pipeline/002-ps3-toolchain-spike/checks.sh` -> final output `ALL CHECKS PASSED` (run again after the last edit).

## Known gaps / doubts
- My first draft of the setup script scanned `cg/usr/bin/*` with `ldd`, which found `libGLU.so.1` missing for the
  unused `cgfxcat`, so it ran `apt-get install libglu1-mesa` once in this container. I narrowed the scan to the
  SDK tools plus `cgc`, so the final script needs no apt here; the package stays installed in this container.
  The soname-to-package map is a guess table (only `libGLU` was exercised); the `apt-get` path is otherwise untested.
- The macOS ARM64 / Apple silicon Cg route is not tried; the doc says so.
- The "samples that print to the TTY" list comes from grepping sources for `printf`/`puts`, not from running them.
- PSL1GHT's licence is read from its `LICENSE` file (MIT text). The SDK's mixed licences are summarised, not audited.
- Setup time depends on network speed; Decision 2's 3-minute threshold is met by a wide margin (56 s).

## Owner's checklist and results
none
