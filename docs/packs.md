# Asset packs

Written by ticket 018. Kart Racer's drivers and karts come from **packs**: single `.kpk` files that anyone can build
from their own PNG and glTF files with `tools/make-pack.py`, and install on the PS3 as their own package. Packs are
**cosmetic only**: they change how a kart and its driver look (mesh, texture, portrait, name, HUD colour), never how
a kart drives. Every kart has the same size for the race logic, speed and handling whatever its mesh, so races stay
fair and the replay hash of 017 does not change.

Only put art in a pack that you made yourself or have the right to use and share. This project ships only its own
art, and has no tool, format support or guide for importing other games' assets (decision D17 in
[plan.md](plan.md)).

## The packs the project ships

| Folder | Pack | What |
|---|---|---|
| `assets/packs/default/` | Default Karts | The four original drivers of [drivers.md](drivers.md) (Bolt, Dulce, Vera Post, Basalt), each with its own kart. Built into the game. |
| `assets/packs/example/` | Example Pack | Two drivers (Comet, Blaze) on a winged kart, to try installing a pack. |
| `tests/kart/pack_test/` | Test Pack | Two small drivers sharing one box mesh, for the tests. |

All three folders are written by `tools/default-pack.py` (standard library only, the same bytes on every run: PNGs
with stored deflate, glTF with sorted keys). The default pack's drivers come from `tools/drivers.py`
([drivers.md](drivers.md)); the example and test packs' portraits are a badge in the driver's colour with the
initial in the project's 8x8 font. To remake them:

```
python3 -B tools/default-pack.py /tmp/packs
cp /tmp/packs/default/* assets/packs/default/
cp /tmp/packs/example/* assets/packs/example/
cp /tmp/packs/pack_test/* tests/kart/pack_test/
python3 -B tools/make-pack.py tests/kart/pack_test tests/kart/pack_test.kpk
python3 -B tools/make-pack.py --c-array tests/kart/pack_test tests/kart/pack_test.h
python3 -B tools/pack-preview.py assets/packs/default docs/images/drivers.png
```

`tools/pack-preview.py <pack folder> <out.png>` draws any pack's drivers into one picture (the in-game chase view, a
closer chase view, a side view and the portrait), so a pack can be checked without a PS3.

No `.kpk` is committed under `assets/`: the game's build makes the default pack's `.kpk` itself (see
[kart.md](kart.md)). The only committed `.kpk` is `tests/kart/pack_test.kpk`, with its C array
`tests/kart/pack_test.h`; the host test `tests/host/kart_default_pack` builds the default pack's C array in the lane's
temporary folder.

## Making a pack

1. Make a folder holding your PNG and glTF files and a `pack.txt`:

   ```
   name=My Pack
   drivers=2
   driver1.name=Rocket
   driver1.mesh=rocket.gltf
   driver1.texture=rocket.png
   driver1.portrait=rocket-face.png
   driver1.color=ff8a1a
   driver2.name=Pebble
   driver2.mesh=rocket.gltf
   driver2.texture=pebble.png
   driver2.portrait=pebble-face.png
   driver2.color=3fa0ff
   ```

   - `name`: 1 to 24 printable ASCII characters. `drivers`: 1 to 4.
   - For each driver N from 1 to `drivers`: `driverN.name` (1 to 16 printable ASCII characters), `driverN.mesh` (a
     `.gltf` or `.glb` file in the folder), `driverN.texture` and `driverN.portrait` (PNG files in the folder),
     `driverN.color` (6 hex digits, `RRGGBB`: the driver's name colour on the HUD and the select screen).
   - Lines end in LF only; each key once; no other keys. Drivers may share files: each file goes into the pack once.
   - `pack.txt`, the files it names and a mesh's buffer file may be links, but only to a file inside the pack folder.

2. Model the kart in **kart space**: the same units as the track (017's karts are 2 long and 1.2 wide), **+x
   forward, +y up**, the origin on the ground at the kart's centre. The whole mesh must lie inside x -1.5 to 1.5,
   y 0 to 1.5, z -1 to 1. glTF models usually face +z: turn yours to face +x before exporting. Node transforms are
   ignored (see [asset-converter.md](asset-converter.md) for what the converter reads): apply them to the mesh.
   At most 4,096 vertices and 12,288 indices; `POSITION`, `NORMAL` and `TEXCOORD_0`.

3. Draw the texture (each side a power of two from 16 to 256, read through the mesh's UVs, nearest filtering) and a
   64x64 portrait (shown on the select screen and the HUD; alpha is used).

4. Build it:

   ```
   python3 -B tools/make-pack.py my-pack my-pack.kpk
   source tools/ps3dev-env.sh
   python3 -B tools/make-pack.py my-pack my-pack.kpk --pkg KPAK01234 my-pack.pkg
   ```

   The tool converts the files with `tools/assetc.py`, checks every limit on this page (a mesh outside kart space
   is refused with its bounds) and writes the `.kpk` with the same bytes on every run. `--pkg` also writes a PS3
   package. Errors print `make-pack: <file>: <reason>` and leave no output. `data after the IEND chunk` means that the
   program that saved the PNG left old bytes at its end: open the picture and save it again as a new file.

## Installing a pack

**APPID rule:** a pack's package installs to `/dev_hdd0/game/<APPID>/USRDIR/pack.kpk`, and Kart Racer reads every
folder there whose name starts with `KPAK`. Give each pack its own APPID from `KPAK00001` to `KPAK99999`
(`make-pack.py` refuses any other); installing a package with an APPID already used replaces that pack. The
package is game data (`PARAM.SFO` category `GD`, titled with the pack's name), not a game, so it should not appear
as something to start; on a real PS3 it is expected under the XMB's Game Data Utility, which can delete it (not yet
checked on a console). RPCS3's installer lists it as "DLC" and installs it under `dev_hdd0/game/<APPID>/`.

- **RPCS3:** File, Install Packages, pick the `.pkg`. Start Kart Racer: the pack's drivers are in the select screen.
- **A PS3 with HEN:** install the `.pkg` with the Package Manager, as for Kart Racer itself.

At start-up the game prints `kart: packs <n>` and one line per pack on the TTY; a pack that fails a rule is skipped
with one line, `kart: pack <folder> skipped: <rule>`, never a crash. The first 16 `KPAK` folders by name are read;
later ones are skipped (`over 16 packs`). Two packs with the same name are both listed, in folder order. The
built-in default pack is always first.

## The `.kpk` format

Every number is big-endian; the reader (`game/kart/src/pack.c`) reads the header and table byte by byte.

**Header** (32 bytes):

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | magic `KPAK` |
| 4 | 2 | version 1 |
| 6 | 2 | entry count, 1 to 64 |
| 8 | 4 | total size: the file's size, at most 2 MiB (2,097,152 bytes) |
| 12 | 20 | zero |

**Entry table** (from offset 32, 24 bytes per entry):

| Offset | Size | Field |
|---|---|---|
| 0 | 16 | name: 1 to 16 bytes of `[a-z0-9_.]`, then only zero bytes |
| 16 | 4 | offset of the entry's data: a multiple of 16, at or after the end of the table rounded up to 16 |
| 20 | 4 | size, at least 1; `offset + size` at most the total size (checked without wrapping) |

Names are strictly increasing in byte order (so no duplicates). Entries must not overlap; gaps between them are
allowed. `make-pack.py` names entries `meshN.pmsh`, `texN.ptex`, `faceN.ptex` and `pack.txt`.

**`pack.txt`** (at most 4 KiB): the manifest, as in the folder above but naming entries instead of files: lines of
`key=value` split at the first `=`, no trimming, keys and values not empty; LF line ends (the last line may have
none), no CR or NUL, no empty lines; each key once; unknown keys refused; all five `driverN.*` keys present for N =
1 to `drivers` and none above; names printable ASCII (`name` 1 to 24, driver names 1 to 16); colours exactly 6 hex
digits, either case.

**Meshes** are 014's `.pmsh` and **textures and portraits** 014's `.ptex` ([asset-converter.md](asset-converter.md)),
opened with `engine/src/asset.c`'s checked readers, plus these rules: a mesh has at most 4,096 vertices and 12,288
indices, finite bounds inside kart space (x -1.5..1.5, y 0..1.5, z -1..1) and every vertex inside its bounds (the
reader compares the floats' bit patterns as integers, so it uses no floating point); a texture's sides are powers
of two from 16 to 256; a portrait is 64x64.

A pack that breaks any rule is refused as a whole, with one of these reasons: bad size, bad magic, bad version, bad
entry count, reserved bytes not zero, bad entry name, entry names out of order, bad entry offset or size, entries
overlap, no pack.txt, bad pack.txt, bad key in pack.txt, bad value in pack.txt, missing entry, bad mesh, mesh
outside the kart space, bad texture. Or, before opening: no pack.kpk, empty file, over 2 MiB, read error.

## Limits

- At most 4 drivers a pack, 16 installed packs, 2 MiB a pack. Every pack is copied into RSX memory at start-up and
  its file buffer freed.
- No tracks, sounds, music or gameplay stats in packs. No downloading packs on the console; delete them with the
  XMB.

## Tests

- `tests/host/kart_pack_test.c` (host lane, and `tests/big-endian/kart_pack.c` on big-endian PowerPC): the test pack
  opens with every field right; each damage (every header field, truncation at every 16-byte boundary, names,
  order, offsets including offset 0x10 with size 0xFFFFFFF8, overlaps, every manifest rule, missing entries, wrong
  texture sizes, mesh limits and kart space) is refused with its code; 10,000 seeded single-byte corruptions either
  open with every field in range or are refused. Each pack is opened from an exact-size `malloc` copy; the ticket's
  checks also run it under AddressSanitizer and UndefinedBehaviorSanitizer.
- `tests/ps3-emulator/kart_packs_frames` (emulator lane): the game built with `KART_PACKS_TEST` makes its own folders
  under `/dev_hdd0/game` (one good pack, an empty file, no file, a damaged pack, a file over 2 MiB, and a folder not
  named `KPAK...`), scans them, prints the packs and a skip line per bad folder, removes the folders, draws the select
  screen and a few race frames, and exits.
