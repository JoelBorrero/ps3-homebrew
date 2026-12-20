---
status: done
base_sha: 349d095
rounds: 1 of 3
---
# 026: Framebuffer game

**Goal:** an existing open-source 2D Switch homebrew game runs on the PS3 through the translator, with controller
input, and its frame rate is recorded.

## What changed
- **The game:** switch-breakout (MIT), kept unmodified in `third_party/switch-breakout/` at `75747e7` (D18).
  `ports/breakout/breakout.patch` (applied with `git apply` in build folders only) moves it to libnx's pad API, runs
  its update every third loop instead of on a thread, and drops sockets and nxlink. Built with
  `-fno-tree-vectorize` so the recompiler sees no unsupported SIMD forms.
- **Translator:** `recomp.py` gains libnx's six framebuffer functions and `itoa`; `translator/runtime/nx.c` implements
  one linear 1280x720 RGBA framebuffer in guest memory and a host hook per finished frame; `libc.c` gains
  `rt_c_itoa`.
- **`apps/breakout`** ("Switch Breakout", HBKR00026): converts each frame to A8R8G8B8 into one of two RSX textures in
  turn, draws it full screen, paces the loop at 59.94 Hz with frame skip, prints frame times; D-pad or stick, Cross or
  SELECT to start, START quits.
- **Tests:** switch-host `xlat_breakout` and switch-ps3-emulator `breakout_frames` (600 scripted frames, five
  framebuffer hashes, identical on both); host `nx_framebuffer_test`; big-endian `nx_framebuffer`.
- **Docs:** `docs/breakout.md`, `docs/translator.md`, `docs/third-party.md`, the reference image
  `docs/images/breakout-reference.png`.

## Decisions
- D18: the upstream source stays verbatim with its notices in `third_party/`; changes live in a reviewed patch.
- The vectoriser is turned off rather than adding four SIMD forms to the recompiler in this ticket (backlog, 027).

## Deferred
- SIMD forms, the slow play in RPCS3, frame-time nits, real-PS3 check (`backlog.md`).

## Lanes and results
- host 33, switch-host 2, big-endian 24, ps3-emulator 9, switch-ps3-emulator 2 passed; checks.sh ALL CHECKS PASSED
  (implementer, adversary).

## Owner's checks and results
- RPCS3 on the owner's Mac (main session, at the owner's go-ahead): the game started with Cross, the paddle moved, a
  game was lost to "GAME OVER", START quit. Frame time about 44 to 52 ms per loop iteration (about 80 of 120 frames
  shown): about a third of upstream's speed.
- Real PS3: not run (HEN).

## Plan doc update
The Claude Docs connector cannot be reached from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`): D18; Status board: 026 Done. "Where we are": 026 added with a sentence, 020 to
026 done; "Done": 026 closed after one round with a game played in RPCS3; "Next": 027. The changes listed in 005's,
013's, 016's to 019's and 020's to 025's summaries are also still to make.
