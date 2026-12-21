---
round: 1
decision: close
---
# 032 triage, round 1

Review: `03-review.md`, APPROVE. There are no blockers or majors.

The reviewer's own runs:
- targeted host and big-endian lanes;
- fpgen seed 7;
- a special-value differential test of the base runtime against the new one on the host and on PPC64, which
  exercises the FMA-reorder branch;
- fpcost, with a ratio of 2.778.

checks.sh passed on its second run; the first failed only on the literal `g_fadd_` check, a style issue in the code.

| Finding | Decision | Note |
|---|---|---|
| Minor: absolute fpcost counts depend on the work folder's path length | Accept, docs | `docs/translator.md` says the counts shift by a few instructions and the ratio does not. |
| Minor: no before and after cost per FP instruction | Accept, docs | Whole program less start-up, per FP instruction: 35.7 before, 12.5 after. |
| Nit: cfbench has no FMADD or FNMUL, which GNU-mode games will have | Accept, docs | Caveat added. |
| Nit: `fpcost.sh:82`, a failed start-up count does not stop the script | Defer | The start-up count is informational only; it is in the backlog. |
| The six deviations in the implementation report | Accept | As the reviewer decided. |

The docs edits were made by the main session as trivial changes, outside the pipeline.
