---
verdict: PLAN_CHANGES
round: 1
---
# 045, part A (package versions): plan review

The goal is right and the version does reach the package. But the plan can still give the owner two different builds with one number, and
it builds much more than the wish needs. 0 blockers, 4 majors, 8 minors, 3 nits. With the changes below, part A is one table, one script,
the `pkg` rule and a few lines of docs.

## Checked and found right
- **The fields.** The SDK's `sfo.xml` has `APP_VER` and `VERSION`, both `01.00`, category `HG`. Two digits, a point, two digits is the right
  form for both. RPCS3 shows both at each start (`SYS: Version: APP_VER=01.00 VERSION=01.00`, the owner's log).
- **An equal version over itself.** The owner's log of 2026-12-24 shows `Overwritten file` for `PARAM.SFO`, `ICON0.PNG` and `EBOOT.BIN`,
  for Breakout (twice) and Starfall. Each package entry has the overwrite bit (`type=0x80000001` and `0x80000003`).
- **Saved data survives** that install in RPCS3. Starfall's `USRDIR/save/highscore.dat` is of 2026-12-23 20:05; the program around it was
  replaced on 2026-12-24 09:49. The package has no `save` entry, so nothing touches it.
- **A higher or lower version cannot be tried here.** `--installpkg` without `--headless` aborts: the image's RPCS3 has only the wayland and
  xcb display plugins. The owner's check is needed.
- **The fingerprint's stability.** `hello`'s ELF is the same in two build folders and from two copies of the repo. Breakout's generated C is the
  same from two copies of the repo, with the same output folder. `apps/`, `engine/`, `game/` and `translator/runtime/` have no `__DATE__`,
  `__TIME__`, `__FILE__` or `assert(` in their `.c` and `.h` files. In a fixed folder I found no false alarm.
- **The `pkg` rule** (`make` again in `build/`) works on `hello` with `-j4` in a clean folder. Other programs were not tried.

## Majors

### A1. Two parallel tickets give the owner two builds with the same version
Part A, "`--raise` adds 1" and "Two branches that raise the same program conflict in its row, which is wanted".
The number comes from the branch's own table. The conflict shows at the merge; the owner installs before the merge.
**Scenario, happening now:** 044 hands over `starfall.pkg` and `kart.pkg` (its plan, "Checks for the owner"), and 045 hands over `starfall.pkg`.
Both branches start at 01.00, so both give Starfall 01.01 with different contents. The second install says "version 01.01" over 01.01.
**Change:** a number is given only at a hand-over, by the coordinator, one at a time, and its row is committed and pushed at once. The
script takes the highest version of that APPID in the table of the working tree and of every local and remote branch
(`git for-each-ref`, `git show <ref>:apps/versions.txt`), then adds 1. If git fails, it stops. At a merge conflict the higher number
wins. Test it with two branches.

### A2. A package made with plain `make pkg` carries a handed-over version
Part A, `apps/version.mk`; acceptance criterion 1.
Every build takes the row's version, whatever its contents. Only `tools/package.sh` compares the fingerprint, and only for programs in `HANDED`.
**Scenario:** the row says 01.02, the owner has 01.02, an agent changes the engine and runs `make pkg` as `docs/starfall.md:56` says.
That package also says 01.02, and nothing complains.
**Change:** turn it round. Plain `make pkg` stays at the SDK's 01.00, which then means "not handed over". Only `tools/package.sh` gives a
higher number, through the SDK's own setting: `make pkg SFOXML=<file>`. Tried on `hello`: no change to the program or the version part of its
Makefile, and `hello.pkg` has 01.02 in both fields. The script must build in an empty folder: with `build/` left over, asking for 01.03
exits 0 and keeps 01.02 (tried).

### A3. Programs that share an APPID do not share a counter
`apps/kart/Makefile` (`KART_REPLAY`: "installing one package replaces the other"), `docs/breakout.md:163` (the profiling build).
- `BREAKOUT_PROFILE=1` has Breakout's title and APPID, and would have its version: three equal facts, two programs.
- `KART_REPLAY=1` has another title, so `tools/package.sh kart` would refuse it, or it is made by hand without any check.

The profiling build was made for the owner in 027 and 028.
**Change:** one row and one counter per APPID. `tools/package.sh <program> [VARIABLE=value]` passes the setting to make and raises the
same counter. The report names the variant with its number. Give the profiling build its own title, as the replay has. The programs in
`apps/sdlrender` each have an APPID, so they need nothing special.

### A4. The fingerprint and the version line cost most of part A and do not serve the wish
Part A, `version.mk`, the version line, `HANDED`; "Files in scope".
- **Fingerprint.** It exists to notice that somebody forgot to raise. If the only script that makes a package for the owner always
  raises, nobody can forget. A number used for an identical build harms nobody. What the fingerprint costs: a new number after every
  review round, though the owner never got the one before; a new number for every handed program after a new SDK; a second row change per
  branch; and one more build in every whole run (three packages took 1021 s of processor time, by the plan).
- **Version line.** RPCS3 already logs the version at each install and each start, and shows it in its list. A real PS3 shows no TTY
  (`tests/ps3-emulator/xlat_cthreads/source/main.c`). So the line helps nobody, and it changes about ten `main.c` files and every
  Makefile, and makes every emulator lane test depend on the table.

**Change:** drop `apps/version.mk`, `APP_VERSION`, the version line, the fingerprint column and `HANDED`. `tools/package.sh` always raises.
It prints the ELF's SHA-256 and the commit (and whether the tree had changes) for the implementation report: that ties a number to
its source better than a hash in a table.

## Minors

- **m1. The acceptance criteria name an old state.** The checks of 042 passed on 2026-12-24, so "whose checks are open since 042" and "042's open
  checks" are wrong. Do not hand over three programs again for nothing. One, `starfall` 01.01, is enough for the owner's check. If 044 hands
  it over first, use that one.
- **m2. A lower version may be refused.** RPCS3 has the message `The new app version (%s) is smaller than the installed app version (%s)`. Whether it applies to
  category `HG` was not seen. If it does, going back to an older package or to a 01.00 one needs an uninstall, which may delete `USRDIR/save`.
  Change: the docs say so and say to copy `save` first; the owner's check gets a last step, 01.00 over 01.01, after copying `save`.
- **m3. `.gnpdrm.pkg` cannot be read back with `pkg -x`.** It gives no `PARAM.SFO` (tried), and `docs/hello-ps3.md:54` tells the owner to use this
  file when the other will not install. Criterion 1 says "every package". Its data is encrypted another way: nearly every
  byte differs from the `.pkg`. Change: the script checks the content id in its header and that the same run in an empty folder made
  it, and the plan says that its version is not read back. Do not add keys to read it.
- **m4. `xlat_cthreads` would break its lane.** Its lane test is the normal build: there is no test flag, only `CTHREADS_SB_REPORT` for the owner's
  package (its Makefile, lines 27 to 35). "Test builds do not print it" is false there. With A4 this goes away; if the line stays, put it
  under `XLAT_CTHREADS_FILE`.
- **m5. Early exits.** If the line stays, "at its start" must mean the first statement of `main`: `apps/sdlrender`, `breakout` and `nxhello` call
  `video_init` first and exit when it fails, so the run that most needs a version would print none.
- **m6. Git in part A.** "Lower than `base_sha`'s fails" and A1 need git, and git does not work in the container from a worktree until part B is
  merged. Change: choose the number on the Mac and pass it in, or mount `.git` read-only and stop when a `git` command fails. The script
  must also say where it gets `base_sha`; with A1's rule it does not need it.
- **m7. Nothing proves that a wrong version is caught.** The criteria plant a changed title, APPID, string and file, but never a wrong version in
  the package, and the same table feeds the build and the check. Change: plant these, each must fail: an `sfo.xml` with only one of the two
  fields raised; a package left from the number before; a make that ignores `SFOXML`. When a check fails, no package is left in the
  output folder and the row is unchanged.
- **m8. Packs are left out without a word.** `tools/make-pack.py:218` writes 01.00 in every pack, category `GD`. The owner can install them, and the
  goal says "a program". Change: name packs in the non-goals, or let `--pkg` take a version.

## Nits

- `apps/starfall/Makefile` has no `pkg` rule of its own; it includes `apps/sdlrender/Makefile`. So ten app Makefiles change, not eleven.
- With `-j`, the new rule also has to be tried where shaders, a pack or romfs files are built: `kart` and `sdlfiles`. The criterion covers it.
- The version is not in the file name, by the owner's wish. The script can put the packages in a folder named after the number, so that an
  old and a new `starfall.pkg` are not mixed up.

## Would the criteria catch a wrong version in a package?
A wrong number in the `.pkg`: yes for programs in `HANDED`, though no planted fault proves it (m7). The same number on two different
packages: no (A1, A2, A3), and that is the owner's real doubt. Replace criteria 1 to 4 with:
- [ ] `tools/package.sh <program>` run twice gives two packages, the second one higher by 0.01 (01.99 gives 02.00), both fields equal, with
      `base_sha`'s file name, title, APPID and CONTENTID.
- [ ] Two branches that hand over the same program get different numbers. A variant with the same APPID gets the next number.
- [ ] Plain `make pkg` gives 01.00.
- [ ] Each planted fault of m7 fails, and leaves no package and no changed row.
- [ ] No `main.c` and no expected file changes.

Keep criterion 5 (`make -j4 pkg`) as it is.

## Can be cut
`apps/version.mk`, the version line in every program, the fingerprint, `HANDED`, the headless RPCS3 criterion, and two of the three packages.
What stays: `apps/versions.txt` (APPID, version, name, title), `tools/package.sh`, the `pkg` rule, `AGENTS.md` and `docs/toolchain.md`.

## Should part A go ahead?
Yes, once A1 to A4 are folded in. It can still be merged first by itself.
