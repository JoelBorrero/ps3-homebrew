# The drivers

Written by ticket 019. Kart Racer's built-in pack ([packs.md](packs.md), "Default Karts") holds four original
drivers designed for this project: Bolt, Dulce, Vera Post and Basalt. Each is one low-poly mesh (kart and driver
together), a 128x128 texture and a 64x64 portrait, all made in code by `tools/drivers.py`, so every byte is ours and
can be rebuilt. They only change how a kart looks: every kart drives the same.

![The four drivers: in game, from behind, from the side, and their portraits](images/drivers.png)

`docs/images/drivers.png` is drawn by `tools/pack-preview.py` from `assets/packs/default`: for each driver, the kart
as the game shows it in a 4-player quadrant (shown at twice its size), the same chase view closer, a side view, and
the portrait.

## The four briefs

| Driver | HUD colour | Driver | Kart | Read from behind |
|---|---|---|---|---|
| **Bolt** | teal `1fa5a0` | A windup tin robot: a tin-can body with a brass band, a rounded tin head with ear bolts and one round amber eye. | A riveted tin box with rounded edges, brass bumpers, bolt-head (hexagonal brass) hubs, a small exhaust. | The big brass windup key on its back, its two lobes tilted up to catch the light. |
| **Dulce** | warm orange `e0782a` | A relaxed capybara: a wide loaf-shaped body, a boxy snout with sleepy half-lidded eyes, a floppy cream bucket hat with a small orange fruit on top. | A sky-blue bathtub on wheels with a white rim, clawed brass feet over the wheels, a shower-head antenna. | The hat and the fruit. |
| **Vera Post** | signal yellow `f2c718` | A mail courier in a navy jacket with a reflective band, a white helmet with a dark visor, a long braid streaming back. | A stubby delivery van cut down to a kart, yellow with a navy stripe, a mail slot in its nose, a parcel rack. | The tall whip antenna with its pennant, and the parcels strapped behind the seat. |
| **Basalt** | violet `8a4fd8` | A rounded boulder with chunky violet crystals growing from its shoulders, rounded stone arms whose elbows reach past the cart's sides, a small head with two crystal-glow eyes and moss on the brow. | A creaky wooden mine cart with an iron rim on fat octagonal stone wheels, a lantern at the front. | The crystals, and the widest silhouette of the four. |

Portraits: Bolt's round eye in a rounded tin head with the key poking up behind; Dulce's sleepy face under the hat
with the fruit on top; Vera with her visor up, determined eyes and the braid over one shoulder; Basalt's craggy face,
crystal-glow eyes, moss on the brow and crystals on the shoulders.

**Colours.** The four HUD colours are far apart except one pair: Dulce (orange) and Vera Post (yellow) are the
closest, 83 apart in RGB distance and 22.5 degrees apart in hue. Check that pair in a split-screen race.

## Not to be used (D17)

None of the drivers may be or resemble a character from an existing game. Not to be used: plumbers, caps with
letters, dinosaurs, princesses, mushrooms, turtles, apes, a known mascot's colour scheme; a round body with a windup
key, a stone slab with a face, rock creatures called golems or sharing a species name with an existing game's creature, post horns and postal lettering,
barrels and bananas. So, when changing them:
- Bolt's body stays a tin can (a cylinder), never a ball; no fuse or nub on top, no feet showing.
- Basalt stays a *rounded* boulder with arms, no spikes and no flat slab face; the crystals sit on the shoulders and
  stay chunky (not spikes), the face stays small.
- Vera's van and helmet carry no horn, crown or lettering.
- Basalt's mine cart carries no barrel and no banana. Dulce's face keeps its half-lidded eyes.

## How they are built

`tools/drivers.py` (Python 3 standard library only) builds each driver from a few primitives, each placed with a
turn and a position: boxes, bevelled boxes (every edge chamfered), octagonal boxes (four edges chamfered), tapered
boxes, extruded convex polygons, low-segment cylinders and cones, and UV spheres. Every face is flat-shaded with its
own vertices, wound counter-clockwise seen from outside, and given a unit normal.

- **Model space** is 018's kart space: +x forward, y up, origin on the ground at the kart's centre, inside
  x -1.5..1.5, y 0..1.5, z -1..1. Wheels stand on y = 0 on a flat face, as 017's karts do.
- **Budget:** at most 1,500 vertices and 4,500 indices a driver (the four use about 1,380 to 1,490 vertices).
- **Texture:** a 128x128 atlas. Rows 0 to 63 are 8x8 cells of flat colour; a flat face's UVs sit on its cell's
  centre texel. Rows 64 to 127 are eight 32x32 painted regions (rivets, the eye, the key's lobes, the grille, Dulce's
  eyes and snout, the tub's bubbles, the mail slot, the stripe, the parcels' tape, the jacket band, the pennant, the
  helmet band, the planks, the lantern, Basalt's face); a painted face's UVs stay at least half a texel inside its
  region. The game samples nearest, clamped, so no colour bleeds from a neighbour.
- **Portraits** are drawn with filled circles, ellipses, polygons and thick lines on a badge in the driver's colour.
- **The same bytes everywhere:** nothing on an output path calls the maths library. Angles come from a table of
  literal cosines in steps of 7.5 degrees, square roots are integer square roots, positions and UVs are snapped to a
  1/4096 grid, and the preview's rasteriser works in integers. `tools/default-pack.py` and `tools/pack-preview.py`
  give identical files on macOS and in the Linux lanes container.

`tools/drivers.py` also holds the rasteriser `tools/pack-preview.py` uses: vertices in fixed point at 1/16 pixel,
integer edge functions with a top-left fill rule, integer inverse depth where a tie keeps the first triangle, back
faces culled, and the game's light (the direction 0.35, 0.9, 0.25 and `0.2 + 0.8 * max(0, n.l)`), so the pictures
show what the game shows: faces turned away from the light (most of the back of a kart) are dark, which is why the
signature parts have faces that point up or slant.

## Checks

`python3 -B tools/drivers.py --check` builds the four drivers and fails, naming the driver and part, unless:
- every vertex is inside kart space and each mesh is within the budget;
- every triangle's winding agrees with its normal, every normal is unit length, every face is flat-shaded, and every
  UV is at least half a texel inside its cell or region;
- each signature part (Bolt's key; Dulce's hat and her fruit; Vera's antenna with its pennant and her parcels;
  Basalt's crystals) shows at least 40 pixels after the depth test from the game's chase camera (`scene.c`: 7 back,
  3 up, looking 4 ahead at height 0.8, field of view 60 degrees) in a 4-player quadrant, 639x359;
- Basalt's half width (the largest |z|) is at least 0.05 more than every other driver's;
- no two HUD colours are both under 100 apart in RGB distance and under 20 degrees apart in hue.

`tests/host/kart_default_pack` (host lane) builds the pack with `tools/make-pack.py --c-array` into the lane's
temporary folder and opens it with the game's reader: four drivers with these names and colours, meshes in kart space
and within the budget, 128x128 textures and 64x64 portraits.

## Changing a driver

Edit its `build_...` function, paint or portrait in `tools/drivers.py`, then:

```
python3 -B tools/drivers.py --check
python3 -B tools/default-pack.py /tmp/packs
cp /tmp/packs/default/* assets/packs/default/
python3 -B tools/pack-preview.py assets/packs/default docs/images/drivers.png
```

Look at `docs/images/drivers.png` before committing: each driver should be recognisable from behind in the "in game"
column.
