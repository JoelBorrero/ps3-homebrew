---
round: 1
decision: close
---
# 036 triage, round 1
The review approves: no blockers, no majors. The fixes are to docs and one Makefile comment, no code.
1. Minor, alpha of a `BLEND` blit from an X format with an alpha mod: listed as a deviation. SDL's result there is a
   special case of one of its blitters; every other path agrees with our rule.
2. Minor, the unsupported vector instructions: `ADD` and `SHL` (vector, `2S`), named in `docs/sdlrender.md`, the Makefile
   and the backlog.
3. Minor, heap limits: the text now says they hold for a fresh heap, and why. A larger heap goes to the backlog.
4. Nit, masks with only `Rmask` 0: the stop is listed in the docs.
