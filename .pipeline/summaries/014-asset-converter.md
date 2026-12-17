---
status: done
base_sha: c500818
rounds: 1 of 3
---
# 014: Asset converter

**Goal:** a host tool turns PNG images and glTF 2.0 meshes into files the PS3 can use in its own byte order, and a
portable reader opens them.

## What changed
- **`tools/assetc.py`** (Python 3 standard library). `tex in.png out.ptex`, `mesh in.gltf|in.glb out.pmsh`,
  `header out.h name=file ...`. Errors print `assetc: <file>: <reason>` and exit 2, never a traceback, and leave no
  output file.
- **`.ptex`:** a 32-byte big-endian header (`PTEX`, version 1, format 1 = `A8R8G8B8` linear, width, height, pitch,
  offset 32, size), then texels as the bytes A, R, G, B. Input: 8-bit PNG of colour types 0, 2, 3 (with `tRNS`), 4, 6,
  non-interlaced, up to 4096x4096.
- **`.pmsh`:** a 64-byte big-endian header (`PMSH`, version 1, format 1, vertex and index counts, offsets, bounding
  box), then vertices of 8 floats (position, normal, UV; 32 bytes) and `uint16` indices. Input: the first mesh of a
  `.gltf` or `.glb`, all its triangle primitives merged; `POSITION` and `NORMAL` required, `TEXCOORD_0` optional; up to
  65535 vertices. glTF's conventions are kept: Y up, counter-clockwise front faces, UV origin top-left.
- **`engine/src/asset.c`.** `asset_tex_open` and `asset_mesh_open` check every field and offset and point into the
  caller's buffer; accessors return texels, vertices and indices on any host.
- **Tests.** Seven committed inputs made by `tests/assets/make-inputs.py` (stored deflate, so the bytes do not depend
  on the zlib build); `tests/assets/generated/assets.h` from `regenerate.sh`; `tests/host/asset_test.c` and
  `tests/big-endian/asset_roundtrip.c` check every value against literals, and the big-endian test reads the data in
  its native order.
- **`docs/asset-converter.md`.** Formats, inputs, commands, limits.

## Decisions
- Python with the standard library instead of vendored `stb_image` or `cgltf`: no third-party code or downloads.
- The data offsets are 16-byte aligned only; a PS3 program copies the data into RSX memory before drawing (015).
- The mesh header carries a bounding box for 015's camera.

## Deferred
- Pure-Python PNG filtering is slow (about 28 s for 4096x4096 RGBA).
- The glTF version check is by prefix; the reader accepts a NaN or inverted bounding box; unknown critical PNG
  chunks and data after `IEND` are ignored without a word in the docs (all in `backlog.md`).

## Lanes and results
- host: `bash tools/host-lane.sh` printed `host lane: 3 passed, 0 failed`.
- big-endian: `bash tools/big-endian-lane.sh` printed `big-endian lane: 3 passed, 0 failed`.
- The ticket's checks script printed `ALL CHECKS PASSED` for the implementer, the adversary and the main session.
- The adversary ran 3,000,000 mutated headers through the reader under ASan and UBSan with no report.

## Owner's checks and results
none

## Plan doc update
The Claude Docs connector answered 403 at close, so the plan doc was not updated by this session. Make these changes
there (the same ones are in `docs/plan.md`): status board, 014 Done; "Where we are", add 014 to the done tickets and
the sentence on `tools/assetc.py` after 012's; "Done", 014 closed after one round; "Next", 013 (Input, sound, timing)
or 015 (3D basics) on the engine track, and 020 on the translator track.
