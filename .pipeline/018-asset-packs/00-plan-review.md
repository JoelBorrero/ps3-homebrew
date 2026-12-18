---
verdict: PLAN_CHANGES
round: 1
---
# 018 plan review (round 1)

The plan covers the 018 row and D17: a checked format, a tool, a built-in default pack, a select screen, packs that
only change looks, and no import tooling. Most file names, tools and lanes it relies on exist. Four things need to
change before implementation. The pack rules are too loose to test fully. The kart model's size and axes are not
fixed. The package type is wrong for a data-only pack. The emulator test is not defined and leaves pack discovery
untested, though the lane could test it.

## What I measured (lanes container, experiments in /scratch/pr018, nothing left in the repo)
- **RPCS3 headless, using `tools/rpcs3-run.sh`'s fresh config.** A probe program built with PSL1GHT called
  `sysLv2FsOpenDir("/dev_hdd0/game")`, which returned 0. The listing was `.`, `..`, `.` (a second time) and
  `TEST12345`. `sysLv2FsMkdir("/dev_hdd0/game/KPAK00001")` returned 0. Creating, writing and `stat`-ing a file
  inside it all worked, and the next listing showed `KPAK00001`. So the guest can create its own test pack folders
  in the lane, and the scan has to cope with a repeated `.` entry.
- **PSL1GHT packaging.** `sfo` and `pkg` are native binaries in `/opt/ps3dev/bin`, not Python. `$PS3DEV/bin/sfo.xml`
  sets `CATEGORY HG` and `BOOTABLE 1`. I copied the template with `HG` changed to `GD` and ran
  `sfo --title "A & <b>" --appid KPAK00001`. `sfo -l` shows `CATEGORY GD`, `TITLE_ID KPAK00001`, and the title
  unescaped and intact. `--title` is a command-line override, so no XML escaping is needed. Then
  `pkg --contentid UP0001-KPAK00001_00-0000000000000000 dir/ x.pkg` gave a 6.6 KB package. `pkg -l x.pkg` lists
  `PARAM.SFO`, `USRDIR` and `USRDIR/pack.kpk`, so a check can look inside the package.
- **Embedding.** `bin2o` is in `$PSL1GHT/base_rules`: `bin2s -a 64`, plus a header `<file_with_underscores>.h`
  declaring `x[]`, `x_end[]` and `x_size`. `data_rules` defines it only for `.bin`, `.ttf` and `.png`, so `pack.kpk`
  needs its own `%.kpk.o: %.kpk` rule. That rule is easy to add.
- **`-mgeneral-regs-only`.** A `pack.c` that includes `engine/asset.h` and copies `asset_mesh` structs compiles
  cleanly with `-I engine/include`. Without it (as `checks.sh` section 3 is written) the compile fails with
  `engine/asset.h: No such file or directory`. `engine/src/asset.c` itself fails the flag (`SSE register return with
  SSE disabled`, at `be_float`), so `pack.c` must call it, not `#include` it.
- **ASan/UBSan.** They work in the container. LeakSanitizer is on, so a test that does not free its buffers fails.
- **Size budget.** At the plan's limits a driver is about 424 KiB (mesh 155,712 B, texture 262,176 B, portrait
  16,416 B), and 4 drivers come to 1,737,216 B. That fits under the 2 MiB pack limit. Sixteen packs mean at most
  about 27 MiB of RSX memory and 32 MiB of file buffers. That is acceptable, so loading every pack at start-up is
  fine; see nit n2.
- **Title ID.** `KPAK00001` follows the PS3 pattern (4 letters, 5 digits). `KPAK` is not a Sony region prefix
  (BLUS, NPEB and so on), so a clash with a real title is unlikely.

## Findings

### M1 (major): the pack and manifest rules leave gaps that the tests cannot pin down (Decisions 1, 2, 8)
The plan says entries "must not overlap and must lie inside the file", but several cases that decide safety and
determinism are open. A reader that implements only what is written could accept two entries with the same name, a
name like `ab\0c`, or a manifest with `driver5.*` keys when `drivers=2`. Each implementer would pick a different rule,
and the damage list would not catch the difference. The driver name has no length limit at all, while the pack name
has one (1 to 24), and the HUD and select panel have fixed widths.

Suggested change: state these rules in Decision 1 and `docs/packs.md`, and add each one to Decision 8's damage list.
- **Header.** `total size` equals the size the reader is given. Bytes 12 to 31 are zero.
- **Entry names.**
  - 1 to 16 bytes of `[a-z0-9_.]`, then only zero bytes.
  - Names strictly increasing in byte order. This also rules out duplicates and matches the tool's sorted output.
- **Entry sizes and offsets.**
  - `size >= 1`.
  - `offset >= align16(32 + 24 * count)`, and `offset % 16 == 0`.
  - `offset + size <= total`, computed in 64-bit or as `size <= total - offset` after `offset <= total`. Add the
    damage *offset 0x10, size 0xFFFFFFF8* (it wraps in 32 bits).
- **Manifest grammar.**
  - Lines end in LF only: a CR or NUL is refused. The last line may lack an LF.
  - `key=value` splits at the first `=`, with no trimming. The value is not empty.
  - Each key appears once, and unknown keys are refused.
  - `drivers` is `1` to `4`. Every `driverN.*` key with N from 1 to `drivers` is present, and none with a higher N.
  - `driverN.name` is 1 to 16 printable ASCII characters.
  - `color` is exactly 6 hex digits.
- **Damages to add.** A duplicate entry name, a name not zero-padded, a duplicate key, a missing `driverN.texture`,
  a `driver3.name` with `drivers=2`, a CR in the manifest, a manifest over 4 KiB, and no `pack.txt` entry.
- **Fuzz harness.** Copy each damaged pack into a `malloc` buffer of exactly `size` bytes. In the compiled-in array,
  neighbouring data hides over-reads from ASan.

### M2 (major): the kart model's space and size are neither defined nor enforced (Decisions 1, 6, 10)
In 017, `apps/kart/source/scene.h` builds karts "2 units long along +x, 1.2 wide", and heading 0 points along +x.
glTF models usually face +Z, and `assetc.py` keeps glTF's axes. The plan accepts any `.pmsh` up to 4,096 vertices,
whatever its scale.

A pack whose mesh is 500 units wide would cover the other players' split-screen views. That breaks "packs change
only how karts look" and makes races unfair. A mesh in centimetres would be invisible. One facing +Z would drive
sideways. The reader also accepts NaN or inverted bounds (see the 014 note in `backlog.md`).

Suggested change:
- Document the model space in `docs/packs.md`: units, forward +x, up +y, origin at the ground centre.
- Have `pack.c` refuse a kart mesh whose bounds are not finite, or not inside a fixed box such as x in [-1.5, 1.5],
  y in [0, 2], z in [-1, 1].
- Have it also refuse a mesh with a vertex position outside the declared bounds.
- `pack.c` must stay float-free (checks.sh section 3), so compare the float bit patterns as integers. Map
  sign-magnitude to an ordered integer and reject exponent 0xFF.
- Add damages: a NaN bound, a box too big, and a vertex outside the box.
- `default-pack.py` writes the default karts in that space.

### M3 (major): the pack package would be a bootable game with no EBOOT (Decision 3)
`--pkg` will naturally reuse PSL1GHT's `sfo.xml`, which says `CATEGORY HG` and `BOOTABLE 1`. A package holding only
`USRDIR/pack.kpk` with that `PARAM.SFO` would show in the XMB as a game that fails to start. The plan never names
the category. The only package check, `test -s ex.pkg`, would pass whatever is inside.

Suggested change:
- `make-pack.py` writes its own SFO XML with `CATEGORY GD` (game data, which installs to
  `/dev_hdd0/game/<APPID>/` and appears under Game Data Utility, where it can be deleted). Drop `BOOTABLE`, or set
  it to 0. Use content ID `UP0001-<APPID>_00-0000000000000000`.
- Measured: `sfo` with an edited template and `pkg` together make a valid 3-item package.
- In `checks.sh` section 2, add: `pkg -l ex.pkg` lists `USRDIR/pack.kpk`. Extract it with `pkg -x` and confirm
  it equals `ex.kpk`. `sfo -l` on the `PARAM.SFO` shows `TITLE_ID` `KPAK00001` and `CATEGORY` `GD`.
- Add to the owner's RPCS3 check (and the real-PS3 one): the pack is not listed as a game, and it shows up in the
  select screen after install.

### M4 (major): `kart_packs_frames` is not defined, and pack discovery goes untested though the lane can test it (Decision 5, acceptance criteria)
The test is called "the normal build with a scripted select", but the normal build reads pads and never exits. The
lane needs `sysProcessExit` and a fixed TTY, so a build flag is required, and neither `apps/kart/Makefile` nor the
plan names one.

As planned, the test can only print `kart: packs 1`. In RPCS3, `/dev_hdd0/game` holds just `TEST12345`. So none of
`packs.c` gets tested: the folder filter, the size check before reading, the skip lines, sorting by folder name, or
the 16-pack cap. That is the one part of this ticket that runs only on the PS3. I measured above that the guest can
create folders and files under `/dev_hdd0/game` in the lane.

Suggested change:
- Define a flag, for example `KART_PACKS_TEST=1`.
- Before the scan, the test build writes fixtures from compiled-in arrays:
  - `KPAK00003/USRDIR/pack.kpk`: the test pack.
  - `KPAK00001/USRDIR/pack.kpk`: an empty file.
  - `KPAK00002/USRDIR/`: no file.
  - `KPAK00004/USRDIR/pack.kpk`: a damaged pack.
  - `KPAK00005/USRDIR/pack.kpk`: a file just over 2 MiB, made with a seek, not a buffer.
  - A non-`KPAK` folder.
- It then scans, prints, confirms the first driver for each player and exits.
- Expected TTY: `kart: packs 2`, the default pack and the test pack in order, and one skip line for each bad folder
  in folder order.
- Say outright that the `KART_REPLAY` build neither scans nor prints pack lines, so `kart_frames.expected` stays
  byte-identical. Section 4 of `checks.sh` already enforces that.
- Mention that the listing can return `.` twice.

### Minor
- **m1 (`checks.sh` section 3).** The `-mgeneral-regs-only` compile has no `-I engine/include`, so a `pack.c` that
  includes `engine/asset.h` fails it (measured). Add the flag, or have the plan require a relative include.
  Also note that `pack.c` must not `#include` `asset.c`, which uses floats.
- **m2 (`__pycache__`).** `make-pack.py` imports `assetc`, and the game build runs it. A normal `make -C apps/kart`
  on the owner's machine, or a lane run without `PYTHONDONTWRITEBYTECODE`, writes `tools/__pycache__/`, which is not
  in `.gitignore`. `checks.sh` exports the variable, so it never sees this. Have the Makefile call `python3 -B`, or
  have `make-pack.py` set `sys.dont_write_bytecode = True` before the import. In section 5, run `make pkg` with the
  variable unset and include `tools` in the `git status` before/after comparison.
- **m3 (committed `.kpk`).** The acceptance criteria say "rebuilds the committed `.kpk` files" (plural), but Decision
  4 builds the default pack's `.kpk` at build time, and `checks.sh` compares only `tests/kart/pack_test.kpk`. If a
  `.kpk` were committed under `assets/packs/default/`, the `diff -r` against `default-pack.py`'s output would fail.
  State that only `tests/kart/pack_test.kpk` is committed. Also say who makes `tests/kart/pack_test/`'s sources:
  `default-pack.py`, or committed by hand.
- **m4 (embedding).** Spell out the build rule: `pack.kpk` is built into `build/` by `python3 -B tools/make-pack.py`
  and depends on `assets/packs/default/*`. A `%.kpk.o: %.kpk` rule uses `$(bin2o)`, which gives `pack_kpk`,
  `pack_kpk_size` and 64-byte alignment. The C objects wait for `pack_kpk.h`, the same way they wait for `HFILES`.
  Python 3 becomes a build dependency of `apps/kart`, so note that in `docs/kart.md`.
- **m5 (select screen).** It is not said whether START after a race goes back to the select screen or reuses the
  choices. It is also not said how a pad that connects during the select screen is handled, given 017's
  join-during-countdown rule. Decide both and write them in `docs/kart.md`.
- **m6 (ticket size).** This is a large ticket: a format and fuzzed reader, a tool with packaging, a generator, build
  embedding, file-system discovery, a new shader and model drawing, a HUD portrait, a 4-player select UI and an
  emulator test. 017 needed two rounds. One option, if the main session prefers it: 018 keeps the format, tool,
  default pack and drawing, and a follow-up takes discovery and the select screen. Otherwise, keep step 3 last as
  planned and budget for it.

### Nits
- n1: `checks.sh` section 2. `cp -R assets/packs "$L/gen/packs"` is never used.
- n2: Say in Decision 6 that the pack file buffers are freed after the copy to RSX, with names copied out. Otherwise
  32 MiB of main RAM stays held for nothing.
- n3: `default-pack.py` should write PNGs with stored deflate, as 014's `make-inputs.py` does. Then the committed
  bytes do not depend on the zlib version (the macOS and container Pythons may differ).
- n4: Decision 1 calls the colour "the HUD and map colour", but 017 has no map.
- n5: The ASan run has LeakSanitizer on, so the test must free what it allocates.

## Verdict
PLAN_CHANGES. Before implementation, fix M1 to M4: tighten the format rules and their damages, fix and check the
kart model space, make the package a `GD` data package and check what is inside it, and define the emulator test
build so it covers pack discovery. The minor findings can be fixed at the same time.
