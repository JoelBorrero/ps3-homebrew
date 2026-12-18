---
round: 1
decision: close
---
# Triage

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| `generate.sh` copies a stale in-place build of `tests/switch/hello` | minor | accept | It now copies only `Makefile` and `source/` |
| `PadState` is 0x38 bytes in libnx 4.12.0, not 0x30 | nit | accept | `NX_PAD_STATE_SIZE 0x38`; comment and `docs/translator.md` say 56 bytes |
| Unaligned RELR locations are accepted | nit | accept | An address entry that is not 8-byte aligned is refused (exit 2) |
| A generate timeout prints no reason | nit | accept | The lane prints "generate.sh timed out after 120 seconds" on exit 124 or 137 |
| `devkitpro-volume.sh` deletes the old copy before moving the new one in | nit | defer | The new copy is complete before the delete, so a failed copy never loses the old one; recorded in the backlog |

## Fix plan (if decision = fix)
None: fixed by the main session at triage; `checks.sh` re-ran.

## Usage
- Rounds used: 1 of 3.
- Notes on quota cost: one plan review, one implementation, one code review.
