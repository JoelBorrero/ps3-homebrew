---
verdict: PLAN_CHANGES
round: 1
---
# 019 plan review (adversary, round 1)

Read: AGENTS.md, docs/plan.md (019 row, D17), .pipeline/summaries/018-asset-packs.md, docs/packs.md,
tools/default-pack.py, tools/make-pack.py, tools/assetc.py, apps/kart (Makefile, source/main.c, source/scene.c,
shaders/kartlit.*), engine/ps3/video.c, engine/src/viewport.c, tools/host-lane.sh, tests/host/kart_pack_test.c,
tests/ps3-emulator/kart_packs_frames*, kart_frames.expected, the plan and checks.sh.

The plan's shape is right (generator in code, the example and test packs untouched, a regen-and-diff check, no game
code change). One check cannot pass with the approved colours, and the two "deterministic" pieces (the preview and the
signature check) are not defined enough to be built and reproduced. Two of the four briefs need guard rails for D17.

## Findings

### B1 (blocker): the hue check fails on the approved colours. Decision 7, Decision 5
"No two drivers' HUD colours are within 60 degrees of hue" cannot pass. HSV hues: Bolt `1fa5a0` 177.8, Dulce `e0782a`
25.7, **Vera `f2c718` 48.2**, Gravel `8a4fd8` 265.8. Dulce and Vera are **22.5 degrees** apart. Four hues can be at
most 90 degrees apart, so 60 is tight anyway.
**Fix:** keep the owner's colours. Change the check to one they pass and that still means "tell apart in a split
view", for example a minimum hue gap of 20 degrees **or** a minimum RGB distance (say 100 on 0..255 per channel, Euclidean;
Dulce to Vera is about 105). Write the exact rule and number in the plan. Also note in docs/drivers.md that Dulce and
Vera are the closest pair (orange and yellow), so the owner can judge it in RPCS3.

### M1 (major): "byte for byte" output is not reproducible as planned. Decisions 1, 6; acceptance criterion 1
Measured: the same Python script printing `math.sin`/`cos`/`tan`/`atan2`/`exp` for 25,676 inputs gives **3,369
different lines** between the owner's Mac (Python 3.11.9, macOS libm) and the lanes container (Python 3.12.3, glibc
2.39), for example `cos(2*pi/3)` = `-0.49999999999999983` on macOS and `-0.4999999999999998` on glibc. After packing to
float32 none of the sampled values differed, so the glTF bytes are probably safe. The preview is not. A rasteriser that
works in doubles from a camera built with `tan`/`sin`/`cos` will differ in the last bits. That decides edge pixels
(edge function exactly 0) and depth ties. Coplanar faces where primitives touch make depth ties common. docs/packs.md
tells people to regenerate on their own machine, so the owner's Mac would produce a different `drivers.png`.
**Fix (write it into Decision 6):**
- No libm in any output path. For cylinder and sphere vertices, use a small table of exact constants per segment count,
  or snap every generated position and UV to a 1/4096 grid (exactly representable in float32) before writing. The
  camera's view vector and focal length go in as literal constants, not `tan(fov/2)`.
- The rasteriser reads the float32 values from the pack (as the game does), projects each vertex once to **integer
  fixed point** (for example 1/16 pixel, `int(round(...))` of an exact product), and uses integer edge functions with a
  top-left fill rule. Depth is an integer (for example 24-bit). A tie keeps the first triangle (strict `<`), and
  triangles are drawn in index order. Shading is integer: `(51 + 204*max(0, n·l)) // 256`-style with a fixed-point light.
- Check it: run `pack-preview.py` and `default-pack.py` on the host (macOS) and in the container and `cmp` the
  outputs. Record both in 02-impl-report.md.

### M2 (major): the signature-part check is not defined. Decision 7
The check claims to be "measured on the preview's behind view as a count of its pixels". But `pack-preview.py` renders
from the pack folder's glTF, which carries no part tags, and the plan gives no threshold or view size. Counting by
colour does not work either: Bolt's brass key shares its colour with the brass trim. As written, two implementers
would write two different checks, and either could pass trivially.
**Fix:** specify the following.
- `drivers.py` keeps a part id per triangle (for example `key`, `hat`, `fruit`, `antenna`, `parcels`, `crystals`) next
  to the mesh it writes. `--check` rasterises that tagged mesh with the **same** integer rasteriser module into an id
  buffer, after the depth test.
- The view is the game's chase camera: `scene.c` CAMERA_BACK 7, CAMERA_HEIGHT 3, CAMERA_AHEAD 4,
  CAMERA_LOOK_HEIGHT 0.8, FOVY 60, the kart at heading 0, with the 4-player quadrant size from `viewport.c` at 1280x720
  (about 639x359). Write these as constants.
- Thresholds: each signature part has at least N visible pixels (state N; at about 2.5 px a 0.06 unit is 2 to 3 px
  wide here, so something like 40 px per part, and for Dulce and Vera each named part separately). Optionally also at
  least P% of the driver's own covered pixels.
- "Gravel is the widest from behind": define it as the mesh's z extent (max |z|) being greater than every other
  driver's by at least 0.05, or as the pixel width in the same view. Pick one.
- Make the check fail with a message that names the driver, the part and the count.

### M3 (major, D17): two briefs come close to existing characters. Section "The four drivers"
I am not redesigning these; these are guard rails so the approved briefs do not read as look-alikes.
- **Gravel**: the name together with "stone golem" lines up with a well-known monster franchise's rock line, where
  "Graveler" and "Golem" are both species names. "A wide block of stone with a face" also reads as Thwomp or Whomp
  from the kart series' own world. A crystal-glow face is close to that franchise's gem-eyed ghost. **Fix:** put this to
  the owner as a one-word choice: keep "Gravel" or pick another name (any stone word that is not a species name). Ask
  before close, since the owner approved the name. Whatever the name, the implementer should make the body a rounded
  boulder torso with arms, not a flat slab with a face on the front, with no spikes, and keep the crystals on the
  shoulders, not the eyes, as the dominant feature.
- **Bolt**: "small round body plus a big windup key on its back", in a kart racer, is the signature of the walking-bomb
  enemy from the same series that is forbidden in the list. **Fix (within the brief):** the body is a tin can (a
  cylinder or a rounded box with rivets), not a sphere. No fuse or nub on top, no feet showing, one amber eye (already
  in the brief), teal (already in the brief). docs/drivers.md should note this as a D17 constraint so later edits keep
  it.
- Minor, same section: **Vera Post** in yellow with navy trim on a mail van is close to some national postal services'
  trade dress. Use no post-horn, crown or lettering on the van or helmet. "Bolt" is also a film title. The
  "capybara with a fruit on its head in a bath" is a public meme, not a character, but keep Dulce clear of the
  existing capybara mascot brands' simple dot-eyed style; the brief's half-lidded face already does that. The mine cart
  with a lantern evokes the ape series' mine-cart levels. That is acceptable as a generic object, but give it no barrel
  and no banana.
- Add to the "not to be used" list in the plan and docs: bombs with windup keys, rock monsters named after
  minerals, stone slabs with faces.

### m1 (minor): commit a generated 3.3 MB header, or generate it in the lane? Files in scope, checks.sh step 2
Measured with a stand-in default pack at the plan's budgets (four meshes of about 1,500 vertices and 4,500 indices,
four 128x128 textures, four portraits): `.kpk` **537,376 bytes**, `make-pack.py --c-array` header **3,291,666 bytes**.
`gcc -O2` compiles it in about 1.0 s, and with ASan and UBSan in about 1.0 s. That is fine for the lane, but every art
tweak adds a 3.3 MB diff and one more file to keep in sync. `tools/host-lane.sh` already supports a test **folder** with
`generate.sh`, whose output goes on `-I` in a temporary folder.
**Suggest:** `tests/host/kart_default_pack/` holding `test.c` and `generate.sh` (`python3 -B tools/make-pack.py
--c-array assets/packs/default "$1/default_pack.h"`). Nothing is committed and it cannot drift. Update the file list,
checks.sh step 1 and step 8's `allowed` regex, and drop the `cmp` against `tests/kart/default_pack.h`. If you keep the
committed header, the current `cmp` in step 2 is correct.

### m2 (minor): match the preview's light to the game's. Decision 6
The game's light is a fixed world direction (`scene_light`: 0.35, 0.9, 0.25), applied as `0.2 + 0.8*max(0, n·l)`
(kartlit.vcg). For a kart at heading 0 seen from behind, faces pointing -x get only the 0.2 ambient. A brass key or
crystals facing the camera will be dark brown or near black in the game unless they have up-facing faces. Use the
game's light and formula in the preview (integer form, see M1) so `drivers.png` shows what RPCS3 will show. Ask the
implementer to give each signature part up-facing or slanted faces, not only faces toward -x.

### m3 (minor): atlas UVs and nearest filtering. Decision 3
`set_texture` uses NEAREST, CLAMP_TO_EDGE and one mip level, so mip bleeding cannot happen. Cell-edge bleeding can,
when a UV lands exactly on a cell boundary. RPCS3 and real hardware can round that differently. **Suggest:**
flat-colour faces put all their UVs on the **centre** of their cell's texel. Painted faces keep their UVs at least half
a texel inside the cell. `--check` asserts this per triangle. 128x128 is within 018's power-of-two 16..256 rule.

### m4 (minor): winding and normals should be checked, not only seen. Edge cases
The game never enables culling (`engine/ps3/video.c:168` disables it and nothing turns it on again), so a wrong winding
does not show in RPCS3. A wrong normal does, because the shader lights by the normal. Add to `--check`: for every
triangle, `cross(b-a, c-a)·n > 0`, and `n` is unit length within 1e-6. A "hole in drivers.png" is a weak signal at
preview size.

### m5 (minor): height budget. Briefs
y ≤ 1.5 has to hold Dulce's seated body plus hat plus fruit, and Vera's "tall" whip antenna and pennant. The bounds
check catches an overflow, but say in the plan that the antenna rises from behind the seat (about 0.6 to 1.5), so
nobody shrinks the driver to make room.

### n1 (nit): checks.sh
- Step 8's regex has an alternative `docs/(images/drivers\.png|...)\.md` that matches nothing useful. It is harmless,
  because `docs/images/drivers\.png` is listed separately.
- Step 2 checks `pack_test.kpk` but not `tests/kart/pack_test.h`. Add a `--c-array` regen and `cmp` for it too, since
  `default-pack.py` is being refactored.
- `kart_packs_frames.expected` changes in 5 lines (the pack line and the four `drives` lines), not only "driver
  names". That is fine, but say so in Decision 8.

## Checked and fine
- Budgets: 1,500 vertices and 4,500 indices per driver against 018's 4,096 and 12,288. RSX load at 4 views × 4 karts ×
  1,500 vertices is about 24k vertices a frame, trivial. The pack is about 0.54 MB against the 2 MiB limit.
- The example and test packs stay byte-identical as long as `box()`, `gltf()`, `kart_texture()` and `portrait()` are
  unchanged. checks.sh `diff -r`s all three regenerated folders and `cmp`s `pack_test.kpk`, which would catch drift.
  The `diff -r` of `default/` also catches the old `kart.gltf` and `ember*.png` left behind.
- `kart_frames` and 017's hash: the replay build skips packs (`main.c` `#ifndef KART_REPLAY`), and its expected output
  holds no driver names.
- Thin parts: at the chase camera (distance about 7.6, focal about 312 px for a 359 px quadrant), 0.06 units is about
  2.5 px. That is acceptable. Depth is Z24S8 with near 0.5, so there is no z-fighting at this scale.
- No other file mentions Ember, Tide, Sunny or Moss besides those the plan lists (docs/packs.md, the default pack,
  default-pack.py, kart_packs_frames.expected).

## Measured
- Lanes container `ps3-homebrew-lanes` (Python 3.12.3, glibc 2.39) and the host (macOS, Python 3.11.9): libm results
  differ in 3,369 of 25,676 lines; none differ after rounding to float32 or snapping to a 1/4096 grid.
- A stand-in default pack at the plan's budgets, built with `make-pack.py`: 537,376 bytes in 0.24 s. Its `--c-array`
  header is 3,291,666 bytes and takes 0.36 s to write; gcc -O2 compiles it in 1.05 s, and ASan with UBSan in 0.99 s.
- Hues from the approved colours: 177.8, 25.7, 48.2 and 265.8 degrees.
All experiments ran in /scratch/pr019; nothing was written in the repo except this file.
