---
verdict: APPROVE
round: 1
---
# Code review

Reviewed: `git diff e34062b -- . ':(exclude).pipeline/019-original-drivers'` and the untracked files (the working
tree, uncommitted), against `01-plan.md` (the triage overrides it), `00-plan-review.md` and `02-impl-report.md`,
including the Round 1 fix in `engine/ps3/video.c`.

## Lanes run again
All in the lanes container (`ps3-homebrew-lanes`, `ps3dev-opt` at /opt), on the tree as it is.
- checks.sh: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/019-original-drivers/checks.sh` gives
  `ALL CHECKS PASSED`. That covers the host lane (with `kart_default_pack`), the big-endian lane, the full
  ps3-emulator lane (with `kart_frames` and `kart_packs_frames`), regeneration, `--check`, `make pkg`, docs,
  personal data and scope.
- ps3-emulator, `kart_frames` alone: `bash tools/ps3-emulator-lane.sh tests/ps3-emulator/kart_frames` run 8 times
  in a row gave **8 of 8 PASS**, 58 to 63 s each with the build. The expected file includes
  `kart: hash 918beea687f5881f`, so each PASS also printed 017's hash. Counting checks.sh's run: 9 of 9.
- Determinism on the Mac (Python 3.11.9): `tools/default-pack.py` into scratch, then `diff -r` against all three
  committed pack folders: identical. `tools/pack-preview.py assets/packs/default`, then `cmp` against
  `docs/images/drivers.png`: identical. The container's run inside checks.sh (Python 3.12) matches too.
- `git diff --stat e34062b -- assets/packs/example tests/kart` is empty, so the example pack, the test pack,
  `pack_test.kpk` and `pack_test.h` are unchanged. After all runs the tree holds nothing new beyond the ticket's
  files: no ignored files, no `__pycache__`, no build output.
- Mutation probes of `--check`, in scratch: I monkeypatched `drivers.build` and changed only Bolt. Each mutation:
  - swapping one triangle's indices: caught ("winding disagrees with the normal");
  - negating one face's normal: caught;
  - moving one UV to 0.25 texel inside its cell: caught;
  - one vertex at y 1.6: caught (kart space);
  - untagging the key: caught (0 px);
  - shrinking the key into the body: caught (0 px).

  The check tests what the triage asks for.

## Plan conformance
- Acceptance criteria:
  - Regeneration byte for byte: met (Mac and container).
  - `--check`: met. It covers:
    - bounds and budgets (Bolt 1,380/2,340, Dulce 1,456/2,268, Vera 1,488/2,352, Basalt 1,384/2,166);
    - unit normals, winding against the normal, and flat shading;
    - UVs half a texel inside their cell or region;
    - signature parts from the game's chase camera (eye (-7,3,0), target (4,0.8,0), vertical FOV 60 through a
      literal cot 30, 639x359; this matches `scene_camera`, with the kart at y 0 as in `scene_kart_model`). Counts:
      key 444, hat 216, fruit 60, antenna 182, parcels 634, crystals 324; the threshold is 40;
    - Basalt's half width 0.96 against at most 0.87 for the others;
    - colours (see the finding below).
  - Host test: met. `tests/host/kart_default_pack/` generates the header in the lane's temp folder. The test checks
    names, colours, budgets, kart space, normals, UVs, sizes, portrait border and separate meshes and textures.
  - Lanes: met. `kart_frames` prints the hash, and `kart_packs_frames` lists Bolt, Dulce, Vera Post, Basalt.
  - No personal data and nothing built in the repo: met.
  - checks.sh `ALL CHECKS PASSED`: met.
- Rasteriser: integer throughout.
  - Vertices are in 1/16 pixel and edge functions are integer, with a correct top-left rule for the orientation it
    uses (bias 1 except for `ey<0` or `ey==0 && ex>0`).
  - Depth is an integer inverse depth, so it is affine in screen space and the interpolation is right. The test is
    strict `>`, so the first triangle keeps a tie.
  - UV weights follow the b/c swap: uv is ordered (i0, i2, i1).
  - Shading is integer.
- No libm on the output path:
  - Angles come from a literal cosine table.
  - `sqrt` is `math.isqrt` on an exact power-of-two scaling.
  - Positions and UVs snap to 1/4096.
  - The camera and light are literals.
  - `assetc`'s only `math` use is `isfinite` in validation.
  - The PNG uses its own fixed-Huffman deflate. zlib is used only for adler32 and crc32, which are deterministic.
- The check culls back faces while the game does not. Every primitive is closed (cones close at the apex, spheres at
  the poles, prisms and boxes have caps), so culling does not change which part is visible from outside. Fine.
- `default-pack.py`: only `box_kart` and the default entry were removed, and `make_default` was added. The example
  and test packs are byte-identical.
- Out-of-scope changes: `engine/ps3/video.c`, added to scope by the main session for the Round 1 fix (checks.sh's
  scope regex already allows it). Nothing else.
- Owner's checks: the main session ran the replay build on the Mac (3 of 3 OK). Two checks are still open: the visual
  check of `drivers.png`, and a race with each driver (portrait on the select screen, signature part from behind).
  The ticket stays In review until they are in. This does not block the verdict.

### The video.c fix (Round 1)
- Diagnosis: right. PSL1GHT's `gcmSetFlip` is the system's flip-command import (a stub in `libgcm_sys.a`). For the
  default context, the system writes the flip method at `current` and then advances the control register's PUT by
  the size it wrote, counting from the old PUT. RPCS3's HLE `cellGcmSetPrepareFlip` does this as `put += 8`, and the
  implementer's instrumented build measured it: PUT 0x71994 became 0x7199c while the write position was 0x74e70.
  Before the fix, the frame's commands were still unflushed, so PUT landed inside earlier methods. The failure logs
  (GET at a header just past flip 34's wait-flip acquire, PUT at a later flush) fit this.
- PSL1GHT's own `rsx.h` quick guide gives the old order (flip, then flush). That is why the bug looked like
  idiomatic code.
- Effect on other apps: `video_flip` is the only `gcmSetFlip` call in the repo. Every PS3 app goes through it, and
  all 9 ps3-emulator tests pass with unchanged expected output. The extra `rsxFlushBuffer` is only a sync and a PUT
  store, so it is harmless.
- Remaining window: none that I can find.
  - After the first flush, PUT equals `current`. The system writes 8 bytes and sets PUT to `current + 8`, which is
    consistent.
  - The second flush rewrites the same value.
  - The `gcmSetWaitFlip` words are flushed with the next frame, or by `rsxFinish` in `video_finish`.
  - If the flip command hits the end of the buffer, the context callback (PSL1GHT's `rsxContextCallback`) jumps and
    flushes first, so PUT and `current` still agree before the `+= 8`.
  - Real-PS3 behaviour is unverified, since `real-ps3` is not in this plan's lanes. The fix only makes PUT agree
    with what the system expects, so I expect no change there.

### Designs (`docs/images/drivers.png`, read)
- All four follow their briefs and the triage guard rails:
  - Bolt: a tin-can body and an octagonal tin head with one amber eye, no feet, no fuse; the brass key is on the back.
  - Dulce: loaf body, cream hat, fruit on top, a sky-blue tub with clawed feet and a shower head.
  - Vera: yellow and navy van with no horn and no lettering, white helmet with a dark visor, braid, parcels, whip
    antenna with a pennant.
  - Basalt: a rounded boulder, no slab face, a small head, chunky (not spiky) shoulder crystals, a wooden mine cart
    with a lantern, no barrels or bananas.
- None uses a plumber, a lettered cap, a dinosaur, a princess, a mushroom, a turtle, an ape or a known mascot's
  scheme.
- Readability from behind is the owner's call (see the nits).

## Findings

### minor: colour rule in `--check` differs from the triage text; the plan still says "and" and "about 105"
- Where: `tools/drivers.py:1191`; `01-plan.md` "Plan review triage", Colour rule (B1).
- Failing scenario: the triage requires at least 100 in RGB distance **and** at least 20 degrees of hue. It quotes
  Dulce and Vera as "about 105 and 22.5", but `e0782a` against `f2c718` is sqrt(18²+79²+18²) = **83.0**. As written,
  the rule fails on the owner's colours, which the same triage says stay. The implementation fails a pair only when
  it is under both thresholds, which is the reading B1 proposed and the triage said it accepted "in full". Given
  that, this reading is the one consistent with the owner's decision, and it is not a weakening of a check that ever
  passed. It is still a looser rule than the plan's text: hue alone at 20 degrees passes. The plan as written does
  not match the code.
- Suggested fix (main session, at close): amend the triage's colour line to "fail only if under 100 RGB **and**
  under 20 degrees", with the real numbers (83.0 and 22.5). `docs/drivers.md:27-28,79` already states them
  correctly. Keep Dulce against Vera in split-screen in the owner's RPCS3 check.

### minor: the scope addition is not recorded in the plan
- Where: `01-plan.md` "Files in scope"; `checks.sh:76`.
- Failing scenario: `checks.sh` allows `engine/ps3/video.c`, but `01-plan.md` does not list it. A later reader of the
  plan (or the summary) sees an engine change the plan never mentions.
- Suggested fix: add a triage line saying the main session added `engine/ps3/video.c` for the Round 1 FIFO fix, and
  name the fix in the close summary.

### minor: docs' D17 wording would forbid this ticket's own name
- Where: `docs/drivers.md:33-34`, "rock creatures named after minerals or called golems".
- Failing scenario: Basalt is a rock creature named after a rock. A later editor applying this list literally would
  call the current driver a violation. The triage's intent was names of existing rock creatures (species names),
  not stone words in general (00-plan-review M3: "any stone word that is not a species name").
- Suggested fix: reword to "rock creatures that share a name with an existing game's creature (species names), or
  are called golems".

### nit: Bolt's key bow reads as goggles from straight behind; Basalt's crystals are dark from behind
- Where: `docs/images/drivers.png` rows 1 and 4; `tools/drivers.py:692-697`, `:818-823`.
- The key passes the pixel check (444 px). In the quadrant view its two lobes, seen nearly face-on, still look a bit
  like a pair of goggles. Basalt's crystals are lit only by the game's front light and show as dark violet from
  behind. Both are for the owner's visual check, so no change is asked.

### nit: the pennant counts as part of Vera's antenna
- Where: `tools/drivers.py:770-771` (`part='antenna'` on the pennant prism).
- The brief names "a tall whip antenna with a pennant" as one feature, so this is defensible. The 182 px is not the
  bare whip alone, though.

## What I did not run
RPCS3 on the Mac (per instructions), a real PS3, and any network access.
