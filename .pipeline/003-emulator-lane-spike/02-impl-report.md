---
status: ready-for-review
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `tools/rpcs3-setup.sh`: pinned AppImage (SHA-256 checked before unpacking), unpacked to `$RPCS3_PREFIX/rpcs3`
  (default `/opt`); host, TMPDIR and `libegl1` steps as planned; stamp; skip line; trap cleanup. Fresh install took
  1 to 2 s here.
- [x] `tools/rpcs3-run.sh`: fresh config (76 HLE names, Null renderers, exit-on-finish), `timeout -k 5`, TTY between
  markers, result line and exit codes 0/124/3/n/2.
- [x] `tools/ps3-emulator-lane.sh`: build in a temp copy, run, compare TTY with `.expected`; reasons as planned.
- [x] `tests/ps3-emulator/lane_selftest/{Makefile,source/main.c}` and `lane_selftest.expected`. The Makefile is
  PSL1GHT's `threadtest` Makefile with title, app id and libs (`-llv2`) changed; `docs/third-party.md`'s PSL1GHT row
  says so.
- [x] `docs/rpcs3.md` with the seven headings; the missing-firmware lines and the self-test TTY are real output.
- [x] `AGENTS.md` row and Toolchain line (5 non-empty lines); `docs/third-party.md` RPCS3 row (GPL-2.0, not in the repo).

## Deviations from plan (and why)
- The plan's temporary-location rule is wrong in one detail. With `TMPDIR` unset, a run folder made by plain
  `mktemp -d` lands in `/tmp`, and RPCS3 then aborts with "RPCS3 should never be run from a temporary location!",
  naming the **config folder** (`$XDG_CONFIG_HOME/rpcs3/`), not only the install folder. So `tools/rpcs3-run.sh`
  makes its run folder with `mktemp -d /var/tmp/rpcs3-run.XXXXXX`, not under `TMPDIR`. The plan's edge case "the run
  folder may be there (TMPDIR)" does not hold: it works only when `TMPDIR` is a folder other than `/var/tmp` itself.
  Documented in `docs/rpcs3.md` Limits.
- `--appimage-extract` makes `squashfs-root` a symlink to `AppDir`; the setup script moves the real folder (a plain
  `mv` of the symlink left a dangling `/opt/rpcs3`; found and fixed while testing).
- The run script has `rpcs3-run: usage` and a seconds check (not in the plan; exit 2).

## Lanes run
`lanes: none`. The ticket's checks:
- `PRIVATE_WORDS=<list> bash .pipeline/003-emulator-lane-spike/checks.sh` - `ALL CHECKS PASSED`, 75 s wall time
  (first attempt failed two checks, both my bugs: the literal AppImage name was missing from the setup script, and
  the failure diff was indented so check 4 saw no `-`/`+` lines; fixed, rerun passed). `checks.sh` not edited.
- PS3 emulator lane: `bash tools/ps3-emulator-lane.sh` -
  ```
  PASS tests/ps3-emulator/lane_selftest
  ps3-emulator lane: 1 passed, 0 failed
  ```
  about 5.7 s. Two runs gave identical output.
- `bash tools/rpcs3-run.sh rsxtest.self 20` ends `rpcs3: timeout` (rsxtest never exits), not firmware missing.

## Known gaps / doubts
- The `Missing Firmware` log line appears in good runs; only `Firmware is missing` with a non-zero exit is trusted.
- RPCS3 prints `QCommandLineParser: option not expecting values: "headless"` yet runs headless anyway (no window,
  `QT_QPA_PLATFORM=offscreen`); harmless, left in the stderr file.
- `TMPDIR=/var/tmp` would make RPCS3 refuse (documented). The run script does not guard against it.
- Check 3 uses `RPCS3=''` and `RPCS3_PREFIX`; it relies on `${RPCS3:-...}` treating empty as unset (it does).
- No build outputs were left in the repo (`git status` shows only scoped files).

## Owner's checklist and results
none

## Round 2
Applied `04-triage.md`'s fix plan. Changed: `tools/rpcs3-run.sh`, `tools/ps3-emulator-lane.sh`, `docs/rpcs3.md`.
- `rpcs3-run.sh`: prints a newline before `--- end TTY ---` when `TTY.log` is non-empty and has no final newline;
  exits 2 when `mktemp` fails (no more writes to `/config`); refuses `seconds` below 1 (exit 2).
- `ps3-emulator-lane.sh`: reads timeout/firmware/exit from `rpcs3-run.sh`'s last line, not its exit code; takes the TTY
  as the lines between the first `--- TTY ---` and the last `--- end TTY ---`; default tests folder is
  `<script folder>/../tests/ps3-emulator` (works from any current folder).
- `docs/rpcs3.md`: final-newline rule, marker-line limit and no-spaces-in-folder-names rule written down. The LLVM
  claim is backed by the `PPU: LLVM: Compiled module` lines seen in `RPCS3.log`. The `.fake.self` claim was wrong: it
  boots and prints the same TTY (tested), so the doc now says so.
- Probes (fresh `/var/tmp` folders, removed after): fake RPCS3 writing `line1\nlast` gives `last` then the end marker
  on its own line; a real-RPCS3 lane test whose guest prints `one\ntwo` without a final newline passes against
  `one\ntwo\n`; a guest printing `a`, `--- end TTY ---`, `b` passes against the same text; `rpcs3-run.sh x.self 0`
  exits 2 with a message; the lane run from `/` finds its default tests and passes.
- Not done (deferred in triage): SIGTERM orphan, concurrent setups.
- `checks.sh` (same PRIVATE_WORDS command), untouched: tail `ALL CHECKS PASSED`.
