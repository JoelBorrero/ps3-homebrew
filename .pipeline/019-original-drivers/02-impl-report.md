---
status: awaiting-owner
round: 1
---
# Implementation report

**Round 1 fix:** the intermittent `kart_frames` hang is fixed at the root in `engine/ps3/video.c` (see "Round 1
fix" at the end). `kart_frames` now passes 10 of 10 lane runs, the full ps3-emulator lane passes 9 of 9, and the hash
is still `918beea687f5881f`. `checks.sh` now fails only on the scope line for `engine/ps3/video.c`, which the main
session said it would allow. The sections below describe round 0 as it was written then.

## Done (map to acceptance criteria)
- [x] `tools/drivers.py` (new, standard library only): primitives (box, bevelled box, octagonal box, tapered box,
      extruded convex polygon, cylinder/cone, UV sphere), a builder that orients every face outward and gives it a
      unit flat normal and atlas UVs, part ids per triangle, the four drivers (Bolt, Dulce, Vera Post, **Basalt**),
      the 128x128 atlases (8x8 flat cells in rows 0-63, eight 32x32 painted regions in rows 64-127), the 64x64
      portraits drawn with filled shapes, the integer rasteriser, and `--check`.
- [x] `tools/default-pack.py` writes the default pack from `drivers.py` (one `.gltf`, texture and portrait per
      driver; `kart.gltf` and the Ember/Tide/Sunny/Moss files are gone). `box_kart()` was removed (unused now);
      `box()`, `gltf()`, `kart_texture()`, `portrait()` are unchanged, and the example and test packs regenerate
      byte-identical.
- [x] `tools/pack-preview.py` (new): renders each driver in the 4-player quadrant chase view (639x359, cropped, 2x),
      a closer chase view, a side view and the portrait at 2x, with the game's light; writes an RGB PNG with its own
      fixed-Huffman deflate (no zlib build decides a byte). `docs/images/drivers.png` is its output (86 KB).
- [x] `tools/default-pack.py` and `tools/pack-preview.py` regenerate `assets/packs/default/` and
      `docs/images/drivers.png` byte for byte: run on the Mac (Python 3.11.9) and in the lanes container (Python
      3.12.3), all three pack folders `diff -r` identical and `drivers.png` `cmp` identical (Mac, container and the
      committed file).
- [x] `tools/drivers.py --check` passes: bounds, budgets (Bolt 1,380 vertices / 2,340 indices; Dulce 1,456 / 2,268;
      Vera Post 1,488 / 2,352; Basalt 1,384 / 2,166), winding vs normal, unit normals, flat faces, UVs half a texel
      inside their cell or region, signature parts from the chase camera at 639x359 (Bolt key 444 px; Dulce hat 216,
      fruit 60; Vera antenna 182, parcels 634; Basalt crystals 324; threshold 40), Basalt half width 0.96 vs 0.87
      (Bolt), 0.84 (Vera), 0.83 (Dulce), and colours (see Deviations).
- [x] `tests/host/kart_default_pack/` (`main.c`, `generate.sh`): `generate.sh` runs `make-pack.py --c-array` into the
      lane's temporary folder; the test opens the pack with `pack.c` and checks names, colours, budgets, every vertex
      in kart space, unit normals, UVs in 0..1, 128x128 textures, 64x64 portraits, the portrait border colour, and
      that no two drivers share a mesh or texture. Nothing generated is committed.
- [x] `tests/ps3-emulator/kart_packs_frames.expected`: the pack line and the four `drives` lines (Bolt). Passes.
- [x] `kart_frames` prints 017's hash `918beea687f5881f` when it completes (it is the intermittent failure below).
- [x] Docs: `docs/drivers.md` (briefs, D17 list and guard rails, how built, checks, how to change a driver, the
      closest colour pair), `docs/packs.md` (default pack row, regeneration and preview commands, the new host test),
      `docs/kart.md` (first-select drivers).
- [x] No personal data, nothing built left in the repo (checks.sh step 7 passes).
- [ ] `checks.sh` ends `ALL CHECKS PASSED`: **no**, only because of `kart_frames` (see below).
- [ ] RPCS3 on the owner's Mac: for the main session; `/scratch/impl019/kart.pkg` is the normal build of this tree
      (`make pkg` via `include /src/apps/kart/Makefile`; the Makefile names the package after the folder, so it was
      copied from `app.pkg`).

## What I changed after looking at drivers.png
First render: all four were recognisable, but:
- **Bolt:** the key's two discs lay almost flat and read as goggles; the brass-rimmed can head read as a top hat from
  behind. Changed the bow to two elongated flat lobes facing back and tilted up 52.5 degrees (bright brass, a darker
  painted ring), raised and enlarged it so it reads as a windup key's bow; replaced the head with an octagonal
  rounded tin box (no rim, flat teal top, no nub) and moved the eye's dark ring into the painted eye.
- **Basalt:** nearly black from behind (the game's light comes from the front) and its crystals looked like thin
  legs/spikes. Lightened the stone and wood, made the crystals two chunky hexagonal prisms per shoulder with short
  points growing up and out (not spikes, per D17), and made the arms rounded octagonal blocks whose elbows set the
  widest silhouette.
- **Dulce:** the shower head faced back as a dark disc that read as a frying pan; turned it to face forward-down
  over the tub. Lowered hat and fruit to fit y 1.5. Portrait mouth changed from a frown to a relaxed one.
- **Vera Post:** lowered and moved back the parcel stack so the helmet and braid show above it; portrait brows now
  angle down towards the middle (determined, not worried).
- Budgets: the first versions had 2,040 to 2,480 vertices; I replaced small bevelled boxes with boxes or octagonal
  boxes and dropped hidden parts to fit 1,500.

## Deviations from plan (and why)
- **Colour rule.** The triage says every pair must be at least 100 apart in RGB distance **and** at least 20 degrees
  in hue, and gives Dulce/Vera as "about 105 and 22.5". The real RGB distance of `e0782a` and `f2c718` is
  sqrt(18^2 + 79^2 + 18^2) = **83.0**, so that rule cannot pass with the owner's colours, which the triage says stay.
  `--check` implements the review's original wording (B1): a pair fails only when it is under 100 in RGB distance
  **and** under 20 degrees in hue (Dulce/Vera pass on hue, 22.5). It prints both numbers for every pair.
  `docs/drivers.md` gives the true numbers (83 and 22.5). The main session should confirm this reading or change a
  colour with the owner.
- **Camera constants:** the eye, target, field of view (cot 30 = a literal) and the light are literals; the camera's
  basis vectors are computed from them with the integer square root (deterministic), not pasted as literals.
- **Snapping:** after snapping to the 1/4096 grid, y is clamped to >= 0 (a wheel's flat bottom can round to -1/4096).
- `docs/drivers.md` lists Basalt's design guard rails and the D17 list from the triage; no other scope changes.
- Not touched: `apps/kart/Makefile` (its wildcard picks up the new files), `01-plan.md`, `checks.sh`.

## Lanes run
All in the lanes container (`docker run --rm --platform linux/amd64 -v ps3dev-opt:/opt ... ps3-homebrew-lanes`).
- Design checks: `python3 -B tools/drivers.py --check` - `drivers: ok`.
- host: `bash tools/host-lane.sh` (inside checks.sh) - passes with the expected count, including
  `PASS tests/host/kart_default_pack` and `kart_pack_test.c`.
- big-endian: `bash tools/big-endian-lane.sh` (inside checks.sh) - passes.
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` - **8 passed, 1 failed**: `FAIL kart_frames (timeout)`;
  `kart_packs_frames` passes.
- `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/019-original-drivers/checks.sh` - `CHECKS FAILED` with
  exactly two lines: "the ps3-emulator lane failed" and "the ps3-emulator lane did not pass kart_frames". Every other
  step (files, regeneration diffs, `pack_test.h`/`.kpk`, `--check`, host, big-endian, `kart_packs_frames`, 017's
  replay files unchanged, expected lists the four drivers, `make pkg` writes nothing in the repo, docs, personal data,
  build outputs, scope) passes.
- Determinism: `default-pack.py` and `pack-preview.py` on macOS and in the container: identical outputs.

## Known gaps / doubts
- **`kart_frames` fails intermittently in RPCS3 with the new pack (blocker for close).** Built once
  (`/scratch/impl019/kf/kf.self`, replay build of this tree) and run with `tools/rpcs3-run.sh`: 3 of 12 runs (lane runs included) complete
  (about 16 s, correct TTY and hash `918beea687f5881f`), 9 hang until the timeout (60, 90, 120, 150 or 400 s). The base commit's build
  (`/scratch/impl019/bkf`, old box-kart pack) completed 3 of 3 (15-20 s) in the same container, interleaved with
  them. In a failed run the TTY stops after `kart: go` and RPCS3 logs (kept in `/scratch/impl019/kf/rpcs3-2.log`):
  `RSX [0x0074e88]: SIG: Thread terminated due to fatal error: Verification failed (object: 0x0) (in file
  RSXFIFO.cpp:183, fetch_u32)`, with `FIFO: GET=0x0074e88, PUT=0x007b850 ... Semaphore Acquire: pos=0x74e7c`, then
  "Emulation has been frozen". The command stream per frame is the same size as before (one draw per kart and
  view); what changed is each draw's size (about 2,300 indices instead of 216) and 128x128 textures. So the new
  meshes change the RSX thread's timing, and something in the FIFO handling (RPCS3's Null renderer under amd64
  emulation, or the engine's command-buffer and flip/semaphore handling in `engine/ps3/video.c`) breaks. That code is
  outside this plan's files, so I did not change it and did not try to shrink the meshes to dodge it.
  Suggested next steps for the main session: run `kart_frames` and a 4-player race in RPCS3 on the Mac (a real
  renderer) to see whether the game itself hangs; if only the headless Null-renderer lane does, decide whether to
  investigate `video.c`'s flip wait / command buffer under a fix plan. checks.sh itself is not wrong.
- The preview's texturing is affine (not perspective-correct); it matters only on the few painted faces.
- Vera's helmet and the backs of all karts are fairly dark from behind, because the game's light comes from the
  front (+x); the preview shows the game's light, so RPCS3 should look the same.
- The colour rule reading above needs the main session's confirmation.

## Owner's checklist and results
1. Look at `docs/images/drivers.png` and say if any driver should change.
   Result:
   Log or screenshot:
2. RPCS3 or a real PS3: race once with each driver; each should be recognisable from behind.
   Result:
   Log or screenshot:

## Main session: replay build in RPCS3 on the owner's Mac
- The `KART_REPLAY` build of this tree, installed in RPCS3 on the Mac (real renderer): 3 of 3 runs printed
  `kart: hash 918beea687f5881f` and `kart: done after 532 frames`. The hang reproduces only in the headless lane
  (Null renderer, amd64 container): 9 of 12 runs there.
- Decision: the lane must pass at the root (AGENTS.md); a fix round is opened with `engine/ps3/video.c` added to
  this ticket's scope for that purpose.

## Round 1 fix

**Cause.** `video_flip()` queued the flip with `gcmSetFlip()` before it flushed the frame's commands with `rsxFlushBuffer()`. The system's flip call writes its own commands at the write position, then sets PUT to *the old PUT plus the size of what it wrote*. PUT has not been flushed for this frame yet, so that value lands inside the frame's earlier commands. Very often it lands in the middle of a method: on the header word, with the method's arguments past PUT. RPCS3's FIFO reader then fetches an argument beyond PUT and the RSX thread stops with "Verification failed (object: 0x0)" in `fetch_u32`. The later `rsxFlushBuffer()` sets PUT correctly, so whether the run dies depends on whether the RSX thread reads during that short window. That is why the hang was intermittent and timing-dependent: it showed up in the slow headless container, and not on the Mac. The new pack's larger draws made the window more likely to be hit, but the bug is in the order of the calls, not in the meshes. It was not caused by the ring wrapping, by the PPU running ahead of the RSX, by label reuse, or by vertex data being rewritten (see the evidence below).

**Evidence.**
- Instrumented build (the fix removed, PUT and the write position printed around `gcmSetFlip`; scratch only, not in the repo):
  - Every flip moves PUT from the old PUT to old PUT + 8, not to the write position + 8. For example, flip 34: PUT before 0x71994, write position 0x74e70, PUT after the flip **0x7199c**.
  - Flip 36: PUT after the flip 0x78374. The next flush sets PUT to 0x7b850.
- The failure logs (`/scratch/impl019/kf/rpcs3-2.log` and three more in `/scratch/impl019/var/A-kf/`) all stop at the same place:
  - GET = EXEC = 0x74e88, which is a `0xfeed0000` word (a header whose arguments lie beyond PUT), just after the semaphore acquire at 0x74e7c, address 0x40300010. That acquire is the `gcmSetWaitFlip` of flip 34.
  - PUT 0x7b850/0x7b85c, which is flip 36's flushed PUT.
  - The 0x74e70 + 8 = 0x74e78 region matches flip 34 exactly.
- The ring wrap is not the cause:
  - The buffer is 512 KiB and wraps every ~38 flips, but the stop happens mid-ring.
  - Variant A (one more `rsxFlushBuffer` *after* `gcmSetWaitFlip`, PUT still wrong during the flip) still failed 3 of 4 runs with the same signature.
- The PPU running ahead is not the cause either: `video_flip` already waits for the previous flip, and the stop happens while the RSX is only a frame behind.

**Fix.** `engine/ps3/video.c`, `video_flip()`: call `rsxFlushBuffer(context)` before `gcmSetFlip()`, so that PUT equals the write position when the system's flip call advances it. A comment explains why. The flush after the flip stays. No mesh, test or timeout changed.

**Run counts** (lanes container, Null renderer, 60 s timeout):
- Before: 3 of 12 manual runs ok in round 0; variant A 1 of 4.
- Fix as a scratch variant (`rsxFlushBuffer` before `gcmSetFlip`): 10 of 10 runs ok, every one `hash 918beea687f5881f`, 15-20 s each.
- Fix in the repo: `bash tools/ps3-emulator-lane.sh tests/ps3-emulator/kart_frames` run 10 times: **10 of 10 PASS**.
- Full `bash tools/ps3-emulator-lane.sh`: **9 passed, 0 failed** (basics3d, hello, input, kart, kart_packs, lane_selftest, split, sprites, triangle).
- `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/019-original-drivers/checks.sh`: `CHECKS FAILED` with one line only, `FAIL: files outside scope: engine/ps3/video.c`. The main session said it will widen the scope regex at close. Exact fix: in `checks.sh` line 76, add `|engine/ps3/video\.c` inside the `^(...)` alternation of `allowed=`.

**Builds left for the owner:**
- `/scratch/impl019/kart.pkg`: the normal build of `apps/kart`.
- `/scratch/impl019/kart-replay.pkg`: `tests/ps3-emulator/kart_frames`, the KART_REPLAY build.

Both include the fix. Worth re-running the replay on the Mac to confirm the hash there too; it should not change, since the fix only reorders a flush.

## Owner's checks: RPCS3 on the owner's Mac (main session, after the fix)
- Replay build with the fix: 3 of 4 runs printed `kart: hash 918beea687f5881f` and `done after 532 frames`; in the
  fourth, RPCS3 stalled during boot before the program printed anything (not the lane's FIFO hang). Relaunching
  RPCS3 seconds after closing it also once ended in RPCS3's "abnormally terminated" dialog at boot; waiting about
  10 s between runs avoided it.
- Normal build: TTY `pack 1 built-in: Default Karts: Bolt, Dulce, Vera Post, Basalt`. Each driver chosen on the
  select screen (portraits as in `drivers.png`) and raced: Bolt's key, Dulce's hat and fruit, Vera's parcels and
  helmet, Basalt's crystals all readable from the chase view; HUD portrait and name right; about 24 to 31 ms a frame.
- `drivers.png`: sent to the owner before the races; no change asked.
- Not checked here: four players at once, a real PS3 (HEN).
