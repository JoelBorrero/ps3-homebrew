---
round: 1
decision: close
---
# 034 triage, round 1

Review: `03-review.md`, APPROVE. There are no blockers and no majors. The reviewer's one post-fix checks.sh run printed
ALL CHECKS PASSED. The implementer's run had failed only on the docs-name check, which was fixed before that run.

| Finding | Decision | Note |
|---|---|---|
| Minor: `sdl.c:157` destroys a texture whose buffer the guest freed without a stop (silent out-of-bounds host write) | Accept, fixed by the main session | It now stops with a message, as `rt_c_free` does. `sdl_wrappers_test`, `xlat_sdlrender` and a ppu-gcc syntax build pass. |
| Nit: no unit test puts garbage in the upper bits of the pitch, count and size arguments | Defer | Backlog. |
| Nit: the test program hashes the area outside the partial lock but does not check it | Reject | The unit test checks it. |
| Nit: an unsupported docs claim about GLES2 mirroring, and "2 seconds" | Accept, fixed | Both claims removed. |
| Nit: the docker command in `docs/sdlrender.md` lacks `--pull=never` | Accept, fixed | |
| The 7 deviations in the implementation report | Accept | As the reviewer decided. |
