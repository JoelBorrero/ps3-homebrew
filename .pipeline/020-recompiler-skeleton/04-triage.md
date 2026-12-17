---
decision: close
round: 1
---
# 020 triage

Review verdict: APPROVE, 2 minor and 3 nits, no blocker or major.

| # | Finding | Decision | Why |
|---|---|---|---|
| 1 | `write` compares the whole 64-bit fd; Linux uses the low 32 bits (`translator/runtime/runtime.c`) | Fixed by the main session: the fd is cut to 32 bits | Match Linux |
| 2 | Pointer-authentication hints run as no-ops but change x17/x30 or trap under QEMU (`translator/recomp.py`) | Fixed by the main session: `XPACLRI`, the `1716`, `Z` and `SP` forms are unsupported (stop with exit 3); Limits updated | Silently wrong is worse than a clean stop; no test program uses them |
| 3 | `SMULH`/`UMULH` with `Ra` != 31 rejected, undocumented | Documented in Limits | Should-be-one field; rejecting is defensible |
| 4 | `write` error numbers differ from Linux for a closed stdout and zero-length writes | Documented in Limits | As the plan specified; 023 can refine |
| 5 | 16+ segments, overlapping segments, a `write` across adjacent segments | Documented in Limits; `backlog.md` for 021's arena | Linker output never produces them |
