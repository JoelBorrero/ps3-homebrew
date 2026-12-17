---
verdict: APPROVE
round: 1
---
# Code review

## Lanes run again
- checks (which runs host and big-endian lanes): `docker run ... ps3-homebrew-lanes bash -c '... PRIVATE_WORDS=/scratch/scratchpad/private-words.txt bash .pipeline/014-asset-converter/checks.sh'` - `ALL CHECKS PASSED` (host lane 3 passed, big-endian lane 3 passed, both ran asset_test / asset_roundtrip).
- `git status --short` before and after is identical; no `__pycache__`, `.assetc-*` or temp files left in the repo.

## Plan conformance
- Acceptance criteria met / missed: all met. Decisions 1 to 8 are implemented as written; the deviations in the report (error codes, `byteStride` on index views rejected, `asset.version` starting with 2) are documented.
- Out-of-scope changes: none. Only the 16 in-scope files are new; no tracked file changed.
- Third-party: no vendored code, no row needed. No commercial content; test assets are synthetic.
- Owner's checks: none.

## Attacks tried (all handled)
- C reader (`engine/src/asset.c`) built with `-fsanitize=address,undefined -fno-sanitize-recover=all`: 3,000,000 mutated headers (random byte flips, random truncation, buffers of exact size so ASAN sees any overread) over the converted rgba texture and quad mesh, with every accessor called on each accepted file: no report. About 844k were accepted, so the harness reached the accessor code. Header arithmetic uses 64-bit or values bounded by the range checks; no overflow found.
- Converter (run in the container, outside the repo): truncated PNG, PLTE with 0 entries, `tRNS` longer than the palette, IDAT only after IEND, 4096x4096 stream with 256 MiB of zeros declared (rejected in 0.4 s, bounded decompression works), 1x1 with 256 MiB of data, unicode input and output names; glTF with count 0, count 1e30, count as string/float/bool, `byteStride` 4 on VEC3, offsets of 1e400 and -4, `byteLength` 1e12, `NaN` in JSON, 100000-deep arrays, BOM, `asset` as int, null primitive, list/dict as accessor index, `/dev/zero` and non-ASCII URIs, 90003 vertices. Each exits 2 with one `assetc:` line, no traceback, no output file. Overlapping views are accepted (valid glTF).
- Determinism: output depends only on input; checks regenerates inputs, header and converted files and compares bytes.
- Test independence: expected values in both tests are literals or the plan's formulas, and `checks.sh` builds the texture and mesh bytes with its own writer. Residual: `tests/assets/make-inputs.py` and `tools/assetc.py` use the same paeth/average code, so a shared mistake would round-trip; both are the textbook definitions, so this is a note only.

## Findings
### [minor] Output files are created with mode 0600
- Where: `tools/assetc.py:414` (`tempfile.mkstemp`) then `os.replace` at :418
- Failing scenario: `python3 tools/assetc.py tex a.png a.ptex` as one user, then another user or a different container uid reads `a.ptex` (or `assets.h` from `regenerate.sh`): permission denied. I observed mode 600 on every output. Overwriting an existing 644 file also silently changes it to 600.
- Suggested fix: after writing, `os.chmod(tmp, 0o666 & ~umask)` (read the umask with `os.umask(0)` and restore), before the replace.

### [minor] A valid 4096x4096 PNG takes about 28 s and several 100 MB
- Where: `tools/assetc.py:77-88` (per-byte unfilter loop), `:159-173` (per-pixel `out +=`)
- Failing scenario: a legal 4096x4096 RGBA PNG (zeros, 40 bytes of deflate per row) converted in 28.4 s in the container; this is the largest accepted size and the loop is pure Python. Not a memory blowup (bounded to expected+1), only slow. A CI step with a timeout could trip on real art.
- Suggested fix: not required now. Optionally handle filter type 0 rows with a slice and build the output with `b''.join`/`bytes.translate`-style channel shuffles.

### [nit] `asset.version` is only checked by prefix
- Where: `tools/assetc.py:242`
- Failing scenario: `"version": "2.x-evil"` converts successfully. Harmless; use `re.fullmatch(r'2\.\d+', ...)`.

### [nit] Reader does not validate the bounding box
- Where: `engine/src/asset.c:75-78`
- Failing scenario: a hand-made `.pmsh` with NaN or min greater than max in the header opens with `ASSET_OK`; 015 culling that trusts `bounds_*` would misbehave. The converter never writes this, and the plan does not require validation.

### [nit] Docs say ancillary chunks are ignored but unknown critical chunks are also ignored
- Where: `docs/asset-converter.md` (PNG input paragraph), `tools/assetc.py:102-117`
- Failing scenario: a PNG with an unknown chunk whose first letter is upper case (critical per the PNG spec) converts instead of erroring, and data after IEND is ignored. Harmless for the stated inputs; mention it or reject it.

## Verdict
APPROVE: no blockers or majors. Fix the mode bit (minor) at the owner's discretion.
