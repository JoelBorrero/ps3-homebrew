---
status: done
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `tools/assetc.py` (`tex`, `mesh`, `header`), decisions 1 to 3. Standard library only; one catch-all turns every
      failure into `assetc: <file>: <reason>` with exit 2; output is written to a temporary file and renamed only on
      success.
- [x] `engine/src/asset.c` and `engine/include/engine/asset.h`, decision 4 (includes only stdint, stddef, string).
- [x] `tests/assets/make-inputs.py` and the seven inputs (`rgba.png`, `palette.png`, `grey-alpha.png`, `filters.png`,
      `filters-rgb.png`, `triangle.gltf`, `quad.glb`); the PNGs use stored deflate blocks; rerunning gives the same bytes.
- [x] `tests/assets/regenerate.sh` and `tests/assets/generated/assets.h`, decision 6.
- [x] `tests/host/asset_test.c` and `tests/big-endian/asset_roundtrip.c`, decision 7 (191 and 198 checks, 0 failed).
      The big-endian test also checks the in-place data with `memcpy` and 16-byte alignment.
- [x] Error handling of `assetc.py` (every error input of check 2 exits 2, no traceback, no output file).
- [x] `docs/asset-converter.md`, decision 8.
- [x] No personal data, no binaries beyond the committed PNG/GLB inputs, no build output; only files in scope.

## Deviations from plan (and why)
- The status is `done` as the task asked; the template offers `ready-for-review | awaiting-owner`.
- The test inputs' index values were left open by the plan: `quad.glb` uses indices 0, 1, 2 in both primitives, so the
  merged mesh has indices 0 to 5 (the second primitive's offset is exercised). Its second `bufferView` starts at byte 76
  (3 index bytes padded to 4).
- `make-inputs.py` writes into the folder the script is in (not the current directory); the check's copy-and-run works
  the same.
- Reader error codes for cases the plan lists loosely: a data size field that is not pitch * height (including one past
  the end) is `ASSET_E_OFFSET`; index data that does not fit (padding included) is `ASSET_E_SIZE`.
- Converter choices beyond the plan: buffer URIs may use `/` subfolders but no percent-escapes; `asset.version` must
  start with 2; a `byteStride` on an index view is an error. All are in the docs.

## Lanes run
- host: `bash tools/host-lane.sh` (in the lanes container) - `host lane: 3 passed, 0 failed` (includes `asset_test`)
- big-endian: `bash tools/big-endian-lane.sh` (in the lanes container) - `big-endian lane: 3 passed, 0 failed`
  (includes `asset_roundtrip`)
- checks: `PRIVATE_WORDS=<list> bash .pipeline/014-asset-converter/checks.sh` (in the lanes container) -
  `ALL CHECKS PASSED`

## Known gaps / doubts
- Nothing was run on a real PS3 or in RPCS3; none is planned (no PS3 program uses the files yet).
- glTF and PNG parsing is only exercised by the committed inputs and the error inputs of `checks.sh`.
- None found in `checks.sh` itself.

## Owner's checklist and results
none
