---
status: approved
ticket: 018
base_sha: e9c1067
lanes: host, big-endian, ps3-emulator
round: 1
---
# 018: Asset packs

## Goal
Kart Racer (017) loads its drivers and karts from **packs**: single files that anyone can build from their own PNG
and glTF files with a tool in this repo, and install on the PS3 as their own package. A default pack, made for this
project, is built into the game, so it always has drivers. Before each race, every player picks a driver from any
installed pack. Packs change only how karts and drivers look, never how they drive, so races stay fair and 017's
replay hash is unchanged.

## Non-goals
- New driver art: the default pack holds today's four coloured karts as meshes and simple portraits (019 replaces it).
- Tracks, sounds or music in packs; gameplay stats in packs.
- Any tool, format support or guide aimed at importing another game's assets (D17). The tool takes generic PNG and
  glTF files only.
- Downloading packs on the console; deleting packs (the XMB's own delete does that).

## Decisions
1. **The pack file** `pack.kpk`, every number big-endian (documented in `docs/packs.md`):
   - Header (32 bytes): magic `KPAK`, version 1, entry count (1 to 64), total size, then zeros.
   - Entry table: per entry a 16-byte name (ASCII `[a-z0-9_.]`, zero-padded), offset (16-byte aligned, after the
     table), size. Entries must not overlap and must lie inside the file.
   - Entry `pack.txt`: a manifest of `key=value` lines (ASCII, at most 4 KiB): `name` (1 to 24 printable
     characters), `drivers` (1 to 4), then per driver `driverN.name`, `driverN.mesh`, `driverN.texture`,
     `driverN.portrait` (entry names) and `driverN.color` (6 hex digits, the HUD and map colour).
   - Entries named by the manifest are 014's `.pmsh` (at most 4,096 vertices and 12,288 indices) and `.ptex` files
     (power-of-two sizes from 16 to 256; portraits 64x64), opened with `engine/src/asset.c`'s checked readers.
   - Limits: file at most 2 MiB; at most 16 packs are listed; a pack failing any rule is skipped with one TTY line
     naming the pack folder and the rule, never a crash.
2. **The reader** `game/kart/src/pack.c` (portable, no file I/O): `pack_open(bytes, size, &pack)` checks everything
   above and gives each driver's name, colour, mesh and textures as checked asset structs. It never reads past
   `size`, never trusts an offset or count before checking it, and needs no allocation.
3. **The tool** `tools/make-pack.py <pack folder> <out.kpk>`: reads a `pack.txt` whose driver entries name PNG and
   glTF files in that folder, converts them with `tools/assetc.py`'s functions (imported, not copied), checks the
   limits and writes the `.kpk` deterministically (entries sorted by name). `--pkg <APPID> <out.pkg>` also wraps
   it as a PS3 package installing `USRDIR/pack.kpk` under that APPID (packs use APPIDs `KPAK00001` to `KPAK99999`;
   the tool refuses others), with the pack's name as the title. Standard library only, plus PSL1GHT's own
   packaging tools for `--pkg`.
4. **The default pack** `assets/packs/default/`: `pack.txt` and source files made for this project by
   `tools/default-pack.py <out folder>`, which writes both `default/` and `example/` there (committed output: four box karts in 017's colours as glTF, a small texture each, and
   64x64 portraits with a coloured badge and the driver's initial in the 8x8 font). Its `.kpk` is built during the
   game's build and linked into the program as a byte array, so the emulator lane and a fresh install always have it.
5. **Finding packs on the PS3** (`apps/kart/source/packs.c`): at start-up, list `/dev_hdd0/game/`, and for each
   folder whose name starts with `KPAK` read `USRDIR/pack.kpk` (size checked before reading, at most 2 MiB) with
   `sysLv2FsOpenDir`/`sysLv2FsOpen`; the default pack is always first. TTY: `kart: packs <n>` and one line per pack.
6. **Drawing a driver.** A new textured lit shader (`apps/kart/shaders/kartlit.vcg/.fcg`, written for this project)
   draws each kart mesh with its texture; meshes and textures are copied into RSX memory once at start-up. The HUD
   shows the driver's portrait and name next to the position.
7. **Driver select** (before the countdown): one panel per player in its view: portrait, driver name and pack name;
   left/right changes driver across all packs, Cross confirms, Circle un-confirms; the countdown starts when every
   player has confirmed. Two players may pick the same driver. The `KART_REPLAY` build skips the screen and uses the
   default pack's drivers 1 to 4, so 017's hash and `kart_frames` are unchanged.
8. **Tests.** Host `tests/host/kart_pack_test.c` reads a committed test pack, `tests/kart/pack_test.kpk` (built by
   `make-pack.py` from `tests/kart/pack_test/`), compiled in through a generated header `tests/kart/pack_test.h`
   (a byte array written by `make-pack.py --c-array`), since the lanes give tests no data files. Open succeeds and
   every field is right; then every one of a list of damages is refused with the right error: each header field out of
   range, truncation at every 16-byte boundary, overlapping entries, an offset past the end, a bad name byte, a
   manifest without `name`, a driver naming a missing entry, a texture of the wrong size, a mesh over the limit, a
   colour that is not hex; plus 10,000 deterministic seeded single-byte corruptions that must each either open with
   every field still in range or be refused, never crash (also run under UBSan and ASan in checks.sh). Big-endian
   `tests/big-endian/kart_pack.c` runs the same test. `tools/make-pack.py` has a round-trip check in checks.sh
   (rebuilding the committed `.kpk` from its folder gives identical bytes).
9. **Example pack** `assets/packs/example/` (two drivers, different colours and initials, made by the same script)
   to try installing a pack in RPCS3; the main session installs it on the owner's Mac and checks it appears in the
   select screen.
10. **Docs.** `docs/packs.md`: the format, how to make a pack from your own PNG and glTF files, limits, the APPID
    rule, installing it; that packs are cosmetic; and that only art you have the right to use belongs in a pack.
    `docs/kart.md`: the select screen.

## Acceptance criteria (testable)
- [ ] host: `kart_pack_test` and every 017 test pass; big-endian: `kart_pack` passes.
- [ ] ps3-emulator: `kart_frames` still prints 017's hash; a new `kart_packs_frames` test (the normal build with a
      scripted select: everyone confirms the first driver) prints `kart: packs 1`, the default pack's name and its
      four driver names.
- [ ] `tools/make-pack.py` rebuilds the committed `.kpk` files byte for byte; `--pkg` makes a package.
- [ ] RPCS3 on the owner's Mac (main session): the select screen shows the default pack's drivers; after installing
      the example pack's package, its two drivers appear too and can be raced; a portrait shows on the HUD.
- [ ] No personal data; nothing built left in the repo.
- [ ] `.pipeline/018-asset-packs/checks.sh` ends `ALL CHECKS PASSED`.

## Files in scope
- `game/kart/include/kart/pack.h`, `game/kart/src/pack.c`
- `tools/make-pack.py`, `tools/default-pack.py`
- `assets/packs/default/*`, `assets/packs/example/*`
- `apps/kart/Makefile`, `apps/kart/source/*`, `apps/kart/shaders/*`
- `tests/host/kart_pack_test.c`, `tests/big-endian/kart_pack.c`, `tests/kart/pack_test.kpk`, `tests/kart/pack_test.h`,
  `tests/kart/pack_test/*`, `tests/ps3-emulator/kart_packs_frames/Makefile`,
  `tests/ps3-emulator/kart_packs_frames.expected`
- `docs/packs.md`, `docs/kart.md`, `docs/asset-converter.md` (only if `assetc.py` gains importable functions),
  `tools/assetc.py` (only to make its functions importable, no format change)

## Steps
1. Pack format, reader and its host and big-endian tests; the tool.
2. Default and example packs; the build embeds the default pack.
3. Finding packs, the shader and drawing, the select screen; emulator tests.
4. Docs; checks pass; the main session checks it in RPCS3 with the example pack installed.

## Edge cases
- A pack folder with no `pack.kpk`, an empty file, a file over 2 MiB, or a read error: skipped with a TTY line.
- More than 16 packs: the first 16 by folder name.
- Two packs with the same name: both listed, in folder order.
- A driver name with characters the 8x8 font lacks: shown as `?`.
- Byte order: the `.kpk` header and table are read byte by byte; asset data stays big-endian for the RSX as in 014.

## Lanes and checks
- host, big-endian, ps3-emulator: all tests, as `checks.sh` runs them.

## Checks for the owner
1. Optional: make a pack from your own PNG and glTF files with `tools/make-pack.py` (see `docs/packs.md`), install
   its package in RPCS3 and race with it.
2. Real PS3 (HEN): the select screen and a race with the example pack installed.

## Plan review triage
The adversary's review (`00-plan-review.md`, PLAN_CHANGES) was accepted in full; the ticket stays one ticket. These
amendments override the decisions above where they differ:
- **Format rules (M1):** the header's total size equals the file's size and its reserved bytes are zero; entry names
  are `[a-z0-9_.]`, zero-padded with nothing after the first zero, and strictly increasing; each entry's size is at
  least 1; the first offset is at or after the end of the table; `offset + size` is checked without wrapping
  (`size <= file_size - offset`). Manifest: LF line ends only, no CR or NUL; each key at most once; unknown keys
  refused; all five `driverN.*` keys present for N = 1 to `drivers` and none above; driver names 1 to 16 printable
  ASCII characters. Each rule has a damage case in `kart_pack_test` (offset 0x10 with size 0xFFFFFFF8 among them),
  and the fuzz test copies each damaged pack into an exact-size `malloc` buffer so ASan sees any over-read; the test
  frees what it allocates.
- **Model space (M2):** a kart model is in 017's kart space: units as the track's, +x forward, y up, origin on the
  ground at the kart's centre, bounds within x -1.5..1.5, y 0..1.5, z -1..1. `pack.c` refuses bounds outside that,
  non-finite bounds and any vertex position outside the bounds, comparing float bits as integers (it stays
  float-free). `docs/packs.md` states the model space; `make-pack.py` checks it too, with a clear message.
- **Pack packages (M3):** `make-pack.py --pkg` writes a PARAM.SFO with `CATEGORY GD` (game data, not bootable) and
  the pack's name as title; checks.sh inspects the package with PSL1GHT's `pkg -l` and `sfo` tools (it holds
  `PARAM.SFO` and `USRDIR/pack.kpk`, category `GD`, title id `KPAK00001`).
- **Emulator test (M4):** `kart_packs_frames` builds with `KART_PACKS_TEST`: the program first creates its own folders
  under `/dev_hdd0/game/` (`KPAK90001` good, `KPAK90002` empty file, `KPAK90003` no file, `KPAK90004` damaged,
  `KPAK90005` over 2 MiB, `KPKX90006` not a pack folder), scans, prints `kart: packs 2` (default plus the good one),
  one skip line per bad `KPAK` folder naming it and the rule, the packs' names and driver names, removes its folders
  and exits. The `KART_REPLAY` build neither scans nor prints pack lines, so `kart_frames.expected` is unchanged.
- **Minor:** `pack.c` includes `engine/asset.h` only (never `asset.c`); checks compile it with `-I engine/include`.
  Every Python run in the build uses `python3 -B`; the clean-repo check covers `tools`. No `.kpk` is committed under
  `assets/`; the committed test files are `tests/kart/pack_test.kpk` and `tests/kart/pack_test.h`, and the sources
  in `tests/kart/pack_test/` are written by `tools/default-pack.py` too (a third folder, `pack_test/`, a two-driver
  pack). PNGs are written with stored (level 0) deflate, so bytes do not depend on zlib. The Makefile embeds the
  default pack with a `%.kpk.o` rule through PSL1GHT's `bin2o`, after a rule that builds `$(BUILD)/default.kpk`
  with `make-pack.py`; Python 3 is a build requirement (the lanes and the Mac have it). Pack file buffers are freed
  after the data is copied to RSX memory. The select screen comes back on restart with each player's last choice;
  a pad that connects during selection joins with the first driver; "map colour" is dropped (017 has no map).
