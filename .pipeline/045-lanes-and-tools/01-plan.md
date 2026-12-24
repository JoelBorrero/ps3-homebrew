---
status: approved
ticket: 045
base_sha: 66555165bf43cfbecb5312ff765228111e960d6a
lanes: host, big-endian, ps3-emulator, switch-ps3-emulator
round: 1
---
# 045: Package versions

## Goal
The owner always knows which build of a program is installed: a package handed over for a test keeps its file name, title, APPID and CONTENTID, and
its version is higher than that of every build handed over before. (The shared check script, first planned here as part B, is ticket 046.)

## Why
- No Makefile sets a version. Every package says 01.00 in `APP_VER` and `VERSION`, the default in the SDK's `sfo.xml`.
- `make -j pkg` fails in a clean folder. In a folder built before, it exits 0 and keeps the old package.

## Non-goals
- A version line in the programs, a fingerprint of their contents, a version in every build: `00-plan-review-a.md`, A4. RPCS3 logs and shows the version.
- Asset packs (`tools/make-pack.py`) keep 01.00. Changes to any `main.c`, expected file, engine or translator code.

## Design
- **`apps/versions.txt`**: a row per APPID: APPID, last version handed over, program, title. All start at 01.00, which the owner has.
- **`tools/package.sh <program> [VARIABLE=value ...]`** is the only way to make a package for the owner. It always raises:
  1. The new version is the highest one of that APPID in the working tree's table and in the table of every local and remote branch, plus 0.01 (01.99
     gives 02.00). It stops if a `git` command fails, and never takes "no answer" for "no version". A branch without the table is fine.
  2. It builds in an empty folder with the SDK's own setting, `make pkg SFOXML=<file>`, where the file has the new number in both fields.
  3. It unpacks the `.pkg` with the SDK's `pkg -x`, reads `PARAM.SFO`, and compares both version fields, title, APPID, CONTENTID and file name with what
     was asked. For `.gnpdrm.pkg`, which cannot be unpacked, it checks the content id in the header, and says that its version was not read back.
  4. Only then it writes the row and puts the packages in the output folder given, under the number, with the ELF's SHA-256, the commit, whether the tree had changes, and
     the variant. After any failure the output folder and the row are as before.
- The number is chosen where `git` works and the build runs in the lanes container. How the script divides this is the implementer's choice; it must work from a
  worktree and from the main checkout, on the Mac's bash 3.2, with no network.
- **Variants** share the counter of their APPID: `BREAKOUT_PROFILE=1` and `KART_REPLAY=1`. The profiling build gets its own title, as the replay has.
- **Plain `make pkg`** keeps 01.00, which means "not handed over".
- **The `pkg` rule** waits for the program, then runs `make` in `build/`, which knows what depends on what, in every app's Makefile and in
  `tests/ps3-emulator/xlat_cthreads`.
- **Rule for people and agents**, in `AGENTS.md`: a package for the owner is made with `tools/package.sh` only, at the hand-over, one at a time, by the coordinator; the
  row is committed and pushed at once; the report and the message to the owner name the version. When rows conflict in a merge, the higher number wins.

## Acceptance criteria (testable)
- [ ] `tools/package.sh <program>` run twice gives two packages, the second higher by 0.01, both fields equal, with `base_sha`'s file name, title, APPID and
      CONTENTID. 01.99 gives 02.00.
- [ ] Two branches that hand over the same program get different numbers, also when one is only on the remote. A variant gets the next number.
- [ ] Plain `make pkg` gives 01.00.
- [ ] Each of these fails, and leaves no package and no changed row: only one of the two fields raised; a package left from the number before; a `make` that ignores
      `SFOXML`; another title, APPID or CONTENTID; a `git` that fails; an APPID with no row; a row not like `01.02`; a failed build.
- [ ] `make -j4 pkg` in a clean folder makes both packages for every app and `xlat_cthreads`; after a source change the package has the new program.
- [ ] These tests are one script in the repo, `tests/tools/package_test.sh`, about a minute, using a small app; the check of all apps is in this ticket's `checks.sh`.
- [ ] No `main.c` and no expected file changes.

## Files in scope
- new: `apps/versions.txt`, `tools/package.sh`, `tests/tools/package_test.sh`
- `apps/*/Makefile` and `tests/ps3-emulator/xlat_cthreads/Makefile` (the `pkg` rule; the profiling title)
- `AGENTS.md`, `docs/toolchain.md`, and docs that tell how to make a package for the owner

## Steps
1. `package_test.sh` with its cases. 2. The `pkg` rule. 3. The table and the script. 4. Docs. 5. `checks.sh`, lanes, report.

## Edge cases
- `pkg` with shaders, a pack or romfs files: `kart`, `sdlfiles`. Paths with spaces. Leftover `build/` folders.
- An older version over a newer one may be refused by RPCS3, and an uninstall may delete `USRDIR/save`: `docs/toolchain.md` says to copy `save` first.
- Two runs at the same moment: the second must not get the first one's number (a lock, or a check before the row is written).

## Lanes and checks
`checks.sh` in 042's style, with working `git` in the container, ends `ALL CHECKS PASSED`. It runs every program whose Makefile changed.

## Checks for the owner
1. In RPCS3, with Starfall 01.00 installed: install `starfall.pkg` 01.01. RPCS3 names version 01.01, replaces the old one, shows the version in the game list,
   and the high score is still there.
