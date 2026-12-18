---
status: awaiting-owner
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] **Format and reader.** `game/kart/include/kart/pack.h` and `game/kart/src/pack.c`: `pack_open` checks every
  rule in Decision 1 and the triage's M1 and M2. The rules cover:
  - the header: magic, version, count, total size equal to the file size, zero reserved bytes;
  - entry names: `[a-z0-9_.]`, zero-padded, strictly increasing;
  - offsets: aligned, after the table, size at least 1, `size <= file_size - offset`, no overlaps;
  - the manifest: LF only, no CR or NUL, one key each, no unknown keys, the exact `driverN.*` set, name lengths, hex
    colours;
  - meshes and textures: opened with `asset.c`'s readers, then the limits, the kart space and every vertex inside
    its bounds. Float bits are compared as ordered integers, so the code has no float operations.

  `pack_error_text` gives the TTY reason. The file includes only `engine/asset.h`. It compiles with
  `-mgeneral-regs-only -I engine/include`.
- [x] **Tests.** host `tests/host/kart_pack_test.c`, which includes `asset.c` and `pack.c`:
  - every field of the test pack;
  - 92 single-file cases (damages, each refused with its code, plus boundary cases that must still open). They include each header field, truncation at all 2,268
    16-byte boundaries (plain and with the size patched), offset 0x10 with size 0xFFFFFFF8, overlaps, every manifest
    rule, missing entries, wrong-size textures and portraits, the mesh limits at and over 4,096 vertices and 12,288
    indices, and NaN, infinite, too-big, inverted and outside-vertex bounds;
  - 10,000 seeded single-byte corruptions: 9,743 opened in range, 257 refused, 0 out of range.

  Every case opens from an exact-size `malloc` copy and everything is freed. The test passes under ASan and UBSan in
  checks.sh. Big-endian `tests/big-endian/kart_pack.c` runs the same file and passes.
- [x] **Tool.** `tools/make-pack.py <folder> <out.kpk> [--pkg <APPID> <out.pkg>]` and `--c-array <folder> <out.h>`:
  - It imports `assetc` after setting `sys.dont_write_bytecode`. `assetc.py` needed no change: its functions were
    already importable.
  - It checks the manifest, the limits and the kart space, with clear messages.
  - It writes the `.kpk` deterministically: entries sorted, each source file used once (`meshN.pmsh`, `texN.ptex`,
    `faceN.ptex`).
  - `--pkg` writes its own SFO XML (`CATEGORY GD`, no `BOOTABLE`), runs PSL1GHT's `sfo` and `pkg` with content ID
    `UP0001-<APPID>_00-0000000000000000`, and refuses APPIDs outside `KPAK00001` to `KPAK99999`.
  - Errors print `make-pack: <file>: <reason>`, exit 2 and leave no output.
- [x] **Packs.** `tools/default-pack.py <out>` writes `default/`, `example/` and `pack_test/`, all art made by the
  script:
  - box karts and a winged kart as glTF;
  - quadrant textures in each driver's colour;
  - 64x64 portraits: a badge with the initial in the project's 8x8 font, read from `engine/src/font8x8.c`.

  PNGs use stored deflate and the glTF uses sorted keys. The committed copies are `assets/packs/default`
  (Ember, Tide, Sunny, Moss in 017's colours), `assets/packs/example` (Comet, Blaze) and `tests/kart/pack_test`
  (Alpha, Beta, sharing one mesh). The only committed `.kpk` and header are `tests/kart/pack_test.kpk` and
  `tests/kart/pack_test.h`.
- [x] **Build.** `apps/kart/Makefile`:
  - builds `build/default.kpk` with `python3 -B tools/make-pack.py`;
  - embeds it with a `%.kpk.o` rule through `bin2o`; `default_kpk.h` is in `HFILES`, so the C objects wait for it;
  - adds `apps/kart/shaders` to `SHADERS`, and adds a `KART_PACKS_TEST` flag.
- [x] **Game.**
  - `apps/kart/source/packs.c` and `packs.h`: loads the built-in pack, lists `/dev_hdd0/game`, keeps `KPAK*` names
    (which skips the repeated `.`), sorts them and reads the first 16. It stats each file before reading and skips
    one with a line in each case: no file, empty, over 2 MiB, read error, `pack_open` failure, out of RSX memory.
    It uploads meshes and textures once (shared entries share one copy) and then frees the file buffer.
  - New shader `apps/kart/shaders/kartlit.vcg/.fcg`: textured and lit, with the normal normalized.
  - `main.c`:
    - karts are drawn from each player's driver mesh;
    - the HUD shows the portrait plus `P<n>` and the name in the driver's colour;
    - driver select: one panel per view. Left and right (D-pad or a stick edge) change the driver across all packs,
      Cross confirms, Circle un-confirms, and the race starts when all have confirmed;
    - START after a race returns to the select with the last choices;
    - a pad that joins during the select or the countdown gets the first driver.
  - The replay build skips the select, uses default drivers 1 to 4, and neither scans nor prints pack lines.
  - The kart boxes and colours left `scene.c`/`scene.h`, since the default pack replaces them.
- [x] **ps3-emulator.**
  - `kart_frames` still prints 017's hash. `tests/kart/replay1*.h` and `kart_frames.expected` are unchanged.
  - The new `kart_packs_frames` test makes `KPAK90001` to `KPAK90005` and `KPKX90006`, then prints:
    - the 4 skip lines: empty file, no pack.kpk, bad magic, over 2 MiB. The over-2-MiB file is made by seeking and
      writing 1 byte;
    - `kart: packs 2`, then both packs with their driver names;
    - `kart: test folders left 0` after removing the folders.

    It then draws 3 select frames, confirms the first driver for 4 players, draws 3 race frames (one countdown tick
    each) and exits.
- [x] **Docs.** `docs/packs.md` covers the format, kart space, how to make and install a pack, the APPID rule,
  cosmetic only, only art you have the right to use, D17, limits and tests. `docs/kart.md` covers the select screen,
  the controls, the packs test build, Python 3 as a build requirement, the TTY and the tests.
- [x] **`checks.sh`.** `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/018-asset-packs/checks.sh` in the
  lanes container printed `ALL CHECKS PASSED`.
- [ ] **RPCS3 on the owner's Mac.** For the main session. Files: `/scratch/impl018/kart.pkg` (normal build) and
  `/scratch/impl018/example-pack.pkg` (example pack, APPID `KPAK00001`).

## Deviations from plan (and why)
- **Decision 4:** the default pack's mesh adds four wheel boxes to 017's body and top boxes. It is the same size
  and shape class, and the texture carries the colours.
- **Start-up choice:** at the first select, player n starts on driver n, so 4 players get 017's four colours by
  default. Pads that join during the select or the countdown get the first driver, as the triage says.
- **"At most 16 packs":** read as the first 16 `KPAK` folders by name plus the built-in pack, so up to 17 are
  listed. Folders after the 16th get `skipped: over 16 packs`.
- **`kart_packs_frames` TTY:**
  - it adds `kart: test folders left 0` to show that the cleanup worked;
  - it adds `kart: player <p> drives <driver> (<pack>)` lines, which the normal build also prints at each race start;
  - it opens no audio port and prints no `dropped` line, so its output is deterministic.
- **`assetc.py` unchanged:** it was already importable, so `docs/asset-converter.md` is unchanged. Its "Limits" line
  "No PS3 program loads these files from disk yet" is now out of date, since packs load `.pmsh`/`.ptex` from disk
  inside a `.kpk`. That file is in scope only if `assetc.py` changes, so I left it for the main session.

## Lanes run
In the lanes container, from the repo root:
- host: `bash tools/host-lane.sh`: `host lane: 31 passed, 0 failed` (`kart_pack_test` included).
- big-endian: `bash tools/big-endian-lane.sh`: `big-endian lane: 23 passed, 0 failed` (`kart_pack` included).
- ps3-emulator: `bash tools/ps3-emulator-lane.sh`: `ps3-emulator lane: 9 passed, 0 failed` (`kart_frames` with
  017's hash, and `kart_packs_frames`).
- `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/018-asset-packs/checks.sh`: `ALL CHECKS PASSED`.

  It covers regeneration byte for byte, the `.kpk` and C-array round trip, determinism, the package contents
  (`pkg -l`, `sfo -l` showing `GD` and `KPAK00001`), the APPID refusal, the no-float compile, ASan and UBSan, all
  three lanes, `make pkg` leaving the repo clean with `PYTHONDONTWRITEBYTECODE` unset, the docs words, personal
  data, build outputs and scope.

## Known gaps / doubts
- Nothing visual has been seen yet: RPCS3 headless uses the Null renderer. The kart textures (UV orientation), the
  portraits and the select layout need the owner's look in RPCS3.
- The packs test exercises only RPCS3's file system. On a real PS3, `/dev_hdd0/game` holds many folders. The scan
  filters by name and stats only `KPAK*` folders, so that should be fine.
- A GD package with no `ICON0.PNG`: the reviewer measured that `pkg` accepts it. Not yet tried: whether the RPCS3 GUI
  and the XMB install and show it without an icon.
- If `add_pack` runs out of RSX memory partway through a pack, the RSX memory already taken for that pack is not
  returned. The pack is skipped with a line. This is rare: the budget is about 27 MiB at the limits.
- `checks.sh` needs no fix.

## Owner's checklist and results
1. Optional: make a pack from your own PNG and glTF files with `tools/make-pack.py` (see `docs/packs.md`), install
   its package in RPCS3 and race with it.
   Result:
   Log or screenshot:
2. Real PS3 (HEN): the select screen and a race with the example pack installed.
   Result:
   Log or screenshot:

Main session, RPCS3 on the Mac (acceptance criterion):
1. The select screen shows the default pack's drivers. After installing `/scratch/impl018/example-pack.pkg`, Comet
   and Blaze appear and can be raced. A portrait shows on the HUD. The pack is not listed as a game.
   Result:
   Log or screenshot:

## Owner's checks: RPCS3 on the owner's Mac (main session, round-1 build)
- Installed `kart.pkg` and `example-pack.pkg` (APPID KPAK00001; RPCS3's installer lists it as "DLC", installs
  `PARAM.SFO` and `USRDIR/pack.kpk`). TTY: `kart: packs 2`, `pack 1 built-in: Default Karts: Ember, Tide, Sunny,
  Moss`, `pack 2 KPAK00001: Example Pack: Comet, Blaze`.
- Select screen: "PLAYER 1", portrait, `< Ember >`, "Default Karts", "DRIVER 1/6", "CROSS: READY". Left once gave
  Blaze from "Example Pack", 6/6; Cross started the countdown; `player 1 drives Blaze (Example Pack)`.
- Race: Blaze's winged orange kart drawn textured and lit, HUD portrait and name shown, about 17 to 25 ms a frame
  once running. An earlier start with Ember showed its red kart and portrait too.
- Not checked here: four players, a real PS3 (HEN).
