---
decision: close
round: 1
---
# 014 triage

Review verdict: APPROVE, 2 minor and 3 nits, no blocker or major.

| # | Finding | Decision | Why |
|---|---|---|---|
| 1 | Outputs made with `mkstemp` get mode 0600 (`tools/assetc.py`, `write_atomic`) | Fixed by the main session (a one-line trivial change): the temporary file gets `0666 & ~umask` before the rename | Files should get the mode `open()` gives |
| 2 | Pure-Python PNG filtering: a 4096x4096 RGBA image takes about 28 s | Deferred (`backlog.md`) | Correct and bounded; speed matters when real art arrives |
| 3 | `asset.version` is only checked by prefix | Deferred (`backlog.md`) | Harmless for our own files |
| 4 | The reader accepts a NaN or inverted bounding box | Deferred (`backlog.md`) | The converter never writes one; 015 can validate when it uses the box |
| 5 | Unknown critical PNG chunks and data after `IEND` are ignored, undocumented | Deferred (`backlog.md`) | Document or reject with the next converter change |
