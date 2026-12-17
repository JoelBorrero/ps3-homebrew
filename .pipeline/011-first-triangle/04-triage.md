---
round: 1
decision: close
---
# Triage

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| `rsxSetZMinMaxControl` and `rsxSetUserClipPlaneControl` left at defaults | nit | reject | The real-renderer frame on the Mac is correct (9 of 9 samples within 2); add them when depth arrives (015) |
| `assert_samples` would end in a traceback on a tiny image | nit | defer | `backlog.md`: turn it into exit 2 with a message |
| `docs/first-triangle.md` says shaders land in `apps/triangle/` | nit | accept | Fixed by the main session: they land in `apps/triangle/build/` |
| F12 and the screenshots folder are unverified | nit | defer | Still unverified (the Mac's screen was locked); check with the owner's START test and correct the doc then |

## Fix plan (if decision = fix)
None: one documentation line fixed by the main session.

## Usage
- Rounds used: 1
- Notes on quota cost: plan review and code review on Sonnet, implementation on Opus (RSX code), as the pipeline
  README allows. The ticket stays In review, with its pull request open, until the owner's checks 3 and 4 are in.
