---
verdict: APPROVE
round: 1
---
# Code review

Reviewed `git diff 703e7ed -- . ':(exclude).pipeline/024-switch-homebrew-loader'` plus the untracked
`tests/switch-host/`, `tools/devkitpro-volume.sh` and `translator/runtime/nx.c`, against `01-plan.md` (with its triage),
`00-plan-review.md` and `02-impl-report.md`. Every run below was in the lanes container (`ps3-homebrew-lanes`,
`linux/amd64`, `ps3dev-opt` at `/opt`, `devkitpro-opt` mounted with `volume-subpath=devkitpro`, nothing pulled).
Experiments were in a scratch folder outside the repo; the repo was mounted read-only for all of them except the lanes
and checks run, and `git status --ignored` afterwards shows only the ticket's files.

## Lanes run again
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - `PASS tests/switch-host/xlat_nxhello`,
  `host lane: 1 passed, 0 failed`, exit 0.
- host (regression): `bash tools/host-lane.sh` - `host lane: 22 passed, 0 failed`.
- checks: `PRIVATE_WORDS=<list> bash .pipeline/024-switch-homebrew-loader/checks.sh` - `ALL CHECKS PASSED` (the
  RELR-index awk fix the report describes is in commit 664783d).
- switch-host from a copy of the working tree at a path with a space (`.../sp ace/repo`): passes.

## Plan conformance
- Acceptance criteria met / missed: all met, verified rather than taken from the report.
  - switch-host passes; with `DEVKITPRO=/nonexistent` it fails `(generate)` (checks.sh section 2).
  - host lane passes with and without the volume.
  - `--relocs`: 387 locations, each the file word plus 0x10000000, equal to `readelf -rW` (checks.sh).
  - `--functions` is `main` alone; `--lib-calls` lists only `NX_LIB` and 023 names.
  - Refusals: a static non-PIE ELF and the RELA link exit 2 with a message (checks.sh). I also tried hand-patched
    copies of the lane's ELF with `--relocs`. Each of these exits 2 with a message naming the problem: a table that
    starts with a bitmap; the last bitmap set to all ones (bits past the segment's file bytes); a location in `.bss`;
    a location far outside; a word that runs over the segment's last file byte; `DT_RELASZ` 24; `DT_REL`;
    `DT_JMPREL`; `DT_PLTRELSZ`; `PT_TLS`; `ET_EXEC`; truncated or non-ELF input; an oversized `DT_RELRSZ`;
    `DT_RELRSZ` not a multiple of 8. `--map` on the PIE also exits 2.
  - `relr_locations` matches a reference decoder from the gABI on synthetic tables: address only, bit 1, bit 63, two
    full bitmaps in a row, and two address runs.
  - ppu-gcc compiles the generated C (checks.sh section 3).
  - Nothing from a libnx build is in the repo. Every generated file is written under `$W/gen` (the lane) or the
    checks' `mktemp` folder. `guest_bytes` is numeric, and the generated C holds one string literal and no word of the
    private list (count 0, file contents not printed).
- 023 unchanged: `tests/translator/regenerate.sh` run in a scratch copy of the working tree gives `diff -r` empty
  against the repo's `tests/`. `read_map(text)` without `outputs` returns the same 4-tuples as before.
- Determinism: two generates in different folders give `nxhello.c` files that differ only in 2 lines of
  `guest_bytes`: the GNU build-id note's bytes, as the report says. Both binaries print the same bytes, equal to
  `xlat_nxhello.expected`, exit 0. The pad script depends only on the call count.
- generate rule in `tools/host-lane.sh` (probed with a test folder and `TMPDIR` that both have spaces):
  - a failing `generate.sh` gives `FAIL <t> (generate)` and its stdout and stderr, indented;
  - a passing one runs with its out dir empty and the included header is found;
  - a `sleep 300` generator is killed after 120 s, `FAIL (generate)`, and no `sleep` is left running;
  - a plain `.c` test without `generate.sh` passes as before;
  - the lane's temporary folder is removed at the end.
- Deviations in the report: all three are sound.
  - `nx_entry` at `NX_BASE - 0x10` keeps `rt_start` and `libc.c` unchanged. x30 stays `RT_RET_MAIN`.
  - The `read_map` outputs filter is needed: devkitA64 puts debug input sections at address 0. A line in column 0
    that is not a `.name` resets the output section to None, so `LOAD` and `/DISCARD/` entries are dropped.
  - The `PT_TLS` refusal is stricter than the plan and is tested above.
- Byte order: relocated words are packed `<Q` into the image. The wrappers write guest memory only through
  `g_ld64`/`g_st64` and `memset` of zero, so nothing depends on the host's byte order.
- `tools/devkitpro-volume.sh` (read, not run: it would touch `devkitpro-opt`):
  - every `docker run` has `--pull=never`, and a missing image exits 2 before anything runs;
  - a recorded copy is left alone;
  - a failed read of the volume exits 1 without touching it;
  - the copy is made into `devkitpro.new` under `set -e`, so a failed `cp` leaves the old `devkitpro/` in place.
- Out-of-scope changes: none (checks.sh section 6).
- Owner's checks: none in the plan.

## Findings

### minor - generate.sh copies stale in-place build products, so the lane can translate an old ELF
- Where: `tests/switch-host/xlat_nxhello/generate.sh:17-18`
- Failing scenario: `tools/switch-build.sh` builds in place (`-v "$dir:/project"`), so after
  `bash tools/switch-build.sh tests/switch/hello` the folder holds `build/`, `hello.elf`, `hello.nro` and the map (all
  git-ignored). Suppose the owner then edits `tests/switch/hello/source/main.c` and runs the switch-host lane.
  `cp -R` copies the stale `build/` and `hello.elf` with them. It gives every copy a fresh mtime, in directory order,
  so `make` can find the targets up to date and skip the rebuild. The lane then translates and tests the old binary
  and passes or fails for the wrong code. Nothing leaks into the repo, but the lane's result is wrong.
- Suggested fix: copy only the sources (`Makefile` and `source/`, plus any other folder the Makefile reads). Or run
  `make clean` in the copy, or `rm -rf "$out/hello/build" "$out/hello"/*.elf "$out/hello"/*.nro "$out/hello"/*.nacp`,
  before `make`.

### nit - The PadState size is 56 bytes, not 48
- Where: `translator/runtime/nx.c:11-12`, `docs/translator.md:587`
- Failing scenario: in libnx 4.12.0's `pad.h` (checked in the volume), `PadState` ends with
  `HidAnalogStickState sticks[2]` (0x20-0x2f) and `u32 gc_triggers[2]` (0x30-0x37), so `sizeof` is 0x38. The wrapper
  zeroes only 0x30 bytes, leaving `gc_triggers` as the stack held them. `main.o` reads only 0x10 and 0x18, so this
  program is not affected, but the comment and the doc are wrong.
- Suggested fix: `NX_PAD_STATE_SIZE 0x38`, and "56 bytes" in the comment and in `docs/translator.md`.

### nit - RELR accepts unaligned and overlapping locations
- Where: `translator/recomp.py` (`NxImage.__init__`, the `done` set; `relr_locations`)
- Failing scenario: a table with address entries `A` and `A + 4` relocates two overlapping words (each gets the base
  added, so the second corrupts the first's upper half), and an address that is 2 mod 8 is accepted. Both run with exit
  0 (probed). No linker emits them, so only malformed input is affected.
- Suggested fix: refuse a location that is not 8-aligned. That also rules out overlaps, since exact repeats are already
  caught.

### nit - A generate timeout prints no reason
- Where: `tools/host-lane.sh:56-59`
- Failing scenario: a generator that hangs gives `FAIL <t> (generate)` with an empty log after 2 minutes, with
  nothing saying that it timed out.
- Suggested fix: keep the exit status and print `    (timed out after 120 s)` when it is 124 or 137.

### nit - devkitpro-volume.sh deletes the old copy before the new one is in place
- Where: `tools/devkitpro-volume.sh:61-63`
- Failing scenario: if `rm -rf /v/devkitpro` fails partway (an I/O error, or a lanes container holding the subpath
  open), `set -e` stops the script with the old copy half deleted and the new one still in `devkitpro.new`. This
  only happens when the old copy was already judged different from the image, so no good contents are lost. The
  lanes mount is also read-write, though the lane never needs to write the toolchain.
- Suggested fix: `mv /v/devkitpro /v/devkitpro.old && mv /v/devkitpro.new /v/devkitpro && rm -rf /v/devkitpro.old`.
  Optionally add `,readonly` to the lanes `--mount` in the docs and AGENTS.md.
