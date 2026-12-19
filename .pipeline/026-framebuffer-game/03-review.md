---
verdict: APPROVE
round: 1
---
# Code review

Reviewed: `git diff 349d095 -- . ':(exclude).pipeline/026-framebuffer-game'` plus the untracked files (`apps/breakout/`,
`ports/breakout/`, `docs/breakout.md`, `docs/images/breakout-reference.png`, `tools/breakout-reference.py`, the new
tests), against `01-plan.md` with its "Plan review triage", `00-plan-review.md` and `02-impl-report.md`.

## Lanes run again
All in the lanes container with `ps3dev-opt` at `/opt` and `devkitpro-opt` at `/opt/devkitpro`, through checks.sh,
which runs every lane and reads each one's summary line:
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/026-framebuffer-game/checks.sh`: `ALL CHECKS PASSED`
  (exit 0). This covers:
  - host: `bash tools/host-lane.sh`: every test passed, including `nx_framebuffer_test`;
  - switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`: every test passed (`xlat_breakout`, and
    024's `xlat_nxhello`);
  - big-endian: `bash tools/big-endian-lane.sh`: passed, including `nx_framebuffer`;
  - ps3-emulator: `bash tools/ps3-emulator-lane.sh`: passed;
  - switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`: passed
    (`breakout_frames`, and 025's `nxhello_frames`, which proves `apps/nxhello` still links with the new hook);
  - the hand build of `xlat_breakout` with `BREAKOUT_DUMP`, its output equal to `.expected`, and
    `tools/breakout-reference.py --check` against the committed PNG;
  - `make pkg` of `apps/breakout` outside the repo, with nothing written into the repo.
- After the run, `git status --short --ignored` shows only the ticket's expected changes: no build folders, no
  `__pycache__`, no outputs.

## Plan conformance
- Acceptance criteria met:
  - `xlat_breakout.expected` and `breakout_frames.expected` are byte-identical: 5 different `frame <n> hash` lines.
    The hash is taken over the guest's bytes (`rt_mem`, which stays little-endian) before conversion on both
    lanes. So x86-64 and the PPU agreeing is a real cross-endian check of the translated game.
  - The patch is minimal, and the header explains every hunk. It changes only the key names (hid → pad API, with
    the same held meaning), moves the thread into the loop (`frame++ % 3 == 0`: the first update runs at once, as
    the thread's first iteration did, then every 3 frames ≈ upstream's 50 ms sleep), and removes sockets, nxlink,
    pthread and the sleep. There is no gameplay change. `third_party/` is untouched, and `git apply -p1 --check`
    passes.
  - `recomp.py` grows only by the six framebuffer names in `NX_LIB` and `itoa` in `LIB_COMMON`. The lookup is
    unchanged, so any other unlisted call still stops. `generate.sh` enforces `unsupported: 0` and
    `-fno-tree-vectorize`.
  - The wrappers in `nx.c` follow triage m5. Guest pointers are checked with `c_ptr` and the stride goes through
    `g_st32` (little-endian; the host test checks the bytes `00 14 00 00`). Anything unsupported stops with exit 3
    (8 such cases are tested in forked children). The buffer is zeroed.
  - `rt_c_itoa` matches newlib's `__itoa`: base 2–36, `'-'` only for base 10, unsigned 32-bit for the others,
    INT32_MIN handled, `""` and NULL for a bad base. The write is bounds-checked against the arena with `c_ptr` for
    exactly the bytes written. `ballCountChar[1]` gets 2 bytes on the guest stack, which is deterministic and
    documented.
  - The hook-macro deviation (`RT_NX_HOST_FRAMEBUFFER`) is justified and correct. `apps/nxhello/source/guest.c`
    defines only `RT_NX_HOST_HOOKS`, so it gets the default no-op, and `nxhello_frames` and `xlat_nxhello` pass.
  - `apps/breakout`:
    - `rgba_to_argb` builds a value from the bytes, so it is independent of the host's byte order. The big-endian
      test checks the texels' bytes in memory (A, R, G, B) under the BE lane's QEMU, so it is a real check.
    - Two textures are used in turn, indexed by `shown`. `video_flip` waits for the previous flip (VSYNC flip
      mode), so when frame N+1 rewrites texture (N+1)%2, frame N-1, which read it, has been flipped.
    - The texture cache is invalidated after each upload.
    - Pacing, frame skip (at most 1 in a row) and rebase behave as documented. The test build has no pacing.
    - START maps to `+` and quits; SELECT+START also quits (`+` is held), as the triage nit accepts. SELECT and
      Cross map to `-`. The D-pad and left stick map to Left/Right and StickL, which the game reads as
      AnyLeft/AnyRight.
  - The reference image is made by the tool from the frame-300 dump and checked by pixels in checks.sh. It shows
    only the game's own graphics.
  - Docs:
    - No newlib or developer build paths: the diff was grepped for `/home/`, `/Users/` and newlib paths, and the
      only hits are the repo's own `build/` folder names.
    - The private-word scan and the email scan pass.
    - Nothing built from libnx is in the repo.
    - The `docs/third-party.md` row names the patch.
- Out-of-scope changes: none. checks.sh section 8 passes. `docs/translator.md` and the backlog entry are allowed by
  the triage.
- checks.sh honesty:
  - Every lane is run and its summary line matched against the real test count.
  - The `unsupported: 0` greps check `generate.sh`, which enforces it on every build.
  - The PNG is checked by decoded pixels.
  - Nothing is weakened.
- Owner's checks: RPCS3 play and the frame-rate record are still open, as the report says. That keeps the ticket In
  review but does not block this verdict.

## Findings
### nit: the first frame-time line averages 119 intervals over 120
- Where: `apps/breakout/source/main.c` (`rt_nx_host_framebuffer`, `window_start = now` at `frames == 0`)
- Failing scenario: the first window starts at the end of iteration 0, but its line divides by 120. The first TTY
  line reads about 0.8% low. Later windows are exact.
- Suggested fix: none needed, or note it in `docs/breakout.md`. Do not treat the first line as a measurement.

### nit: on a 50 Hz video mode, play speed is below upstream's
- Where: `apps/breakout/source/main.c` (`period = freq * 1001 / 60000`) with `engine/ps3/video.c` (VSYNC flips)
- Failing scenario: on a PS3 that outputs 50 Hz, each shown frame waits for a 20 ms vsync. Pacing assumes 59.94 Hz,
  so frames run late and every other one is skipped. The game still plays slower than at 60 Hz. This is the same
  limitation as RPCS3's slow loop, which `docs/breakout.md` already covers.
- Suggested fix: none for this ticket; mention it if the owner's real-PS3 check shows it.
