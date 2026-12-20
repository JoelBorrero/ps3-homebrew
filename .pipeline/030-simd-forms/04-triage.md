---
round: 1
decision: close
---
# Triage, round 1

The adversary approved round 1 (`03-review.md`): no blocker or major. checks.sh ALL CHECKS PASSED (implementer's
run, all four lanes). The reviewer swept 10,368 encodings against objdump (exactly 17 accepted, all correct) and
re-ran simd2 under QEMU (byte-identical).

| Finding | Severity | Decision |
|---|---|---|
| simd2's `umov xzr` case cannot fail | nit | Backlog |
| fpgen.py not extended to the new forms | nit | Backlog |

## Usage
- Rounds used: 1 of 3. One checks.sh run; lanes one at a time (D19).
