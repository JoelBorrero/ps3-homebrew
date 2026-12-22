---
verdict: APPROVE
round: 1
---
# Code review

## Lanes run again
- `PRIVATE_WORDS=<word list> bash .pipeline/036-sdl2-surfaces/checks.sh`, once - `ALL CHECKS PASSED`, exit 0. It keeps no
  logs when it passes. It covers host, big-endian, switch-host, and switch-ps3-emulator with `sdlsurface_frames`,
  `sdlrender_frames` and `sdlview_frames`.
- `PS3_TESTS_DIR=tests/switch-ps3-emulator PS3_TIMEOUT=180 bash tools/ps3-emulator-lane.sh` on `breakout_frames` and
  `nxhello_frames`, once - `ps3-emulator lane: 2 passed, 0 failed`, exit 0.

## Probes (outside the repo)
- **Against SDL 2.28.5.** The portlib's own surface code under `qemu-aarch64` and `sdl.c` on x86-64 (address and
  undefined-behaviour sanitizers on) ran the same 20,000 seeded cases: 15,989 blits, 1,936 self-blits (`NONE`, no key or
  mods) and 2,075 fills. All 16 format pairs, both modes, keys, mods, clips, NULL rects, and one rect as both.
  - Return values, both rects, `MapRGB`, `MapRGBA`, fills, skipped pixels and `NONE` results: no difference. The X byte
    was left out for blits (a documented deviation).
  - `BLEND`: colours differ by at most 2. Alpha differs by at most 1, except in finding 1.
  - SDL gave the same bytes with NEON reported on and off.
- **Converting a keyed surface** (`SDL_ConvertSurface`): keyed pixels get alpha 0 and keep their colour, others keep
  their alpha, X formats get 255, mods are not applied. This agrees with the rule for textures.
- **Clipping at the extremes:** 10,000 blits with x and `w` from `INT32_MIN` to `INT32_MAX`, against a separate model in
  128 bits: 0 wrong, no sanitizer report.
- **Handle table:** 800,000 random creates and destroys with up to about 3,000 live surfaces and as many textures,
  `SDL_DestroyRenderer` and `SDL_Quit` between rounds. Every entry was found by its address, every live surface kept its
  own pixels, the format's `refcount` was right, and the table stayed at about 8,280 entries. No sanitizer report.
- **Reuse test:** with reuse turned off, 6 checks of `sdl_surface_test` fail, the 98,000 pairs included. With reuse one
  destroy early, 9 fail.

## Plan conformance
- Acceptance criteria: all met. The program calls all 14 functions and covers what the criterion lists.
- Expected values worked out again from the rules, all right: `BLEND` ARGB8888 on ARGB8888 (`a7693c28`); `BLEND` with
  every mod (`721c2418`); all mods to XBGR8888 (`00013264`); `BLEND` of alpha 0 on XRGB8888 (`000a141e`); "both off the
  left"; the source at `INT32_MIN`; the destination at `INT32_MIN`, `INT32_MAX`; the texture pixel `6a3c28a7`.
- `libc.c`: the mark (0x40) does not meet the class (at most 22) or `C_FREE`. `c_block` is the only gate for `free` and
  `realloc`, and gives 0 for a marked block. The damage check only sees free blocks, whose mark is gone. Thread stacks,
  thread-local blocks, the libnx framebuffer and `printf`'s buffer are never marked, so they are released as before.
  `calloc` needs no change.
- Indexes and pointers: nothing holds an `sdl_handle *` across a table growth. Textures die with their renderer, so no
  stored renderer or target address can name a reused entry.
- Out-of-scope changes: none.
- Owner's checks: none required.

## Findings
### [minor] 1. A `BLEND` blit from an X format with an alpha mod gives another alpha than SDL
- Where: `translator/runtime/sdl.c:1637` (`sdl_blit_row`); the claim at `docs/translator.md:1608`
- Failing scenario (reproduced on both sides): a white XRGB8888 pixel, blend mode `BLEND`, alpha mod 128, is blitted onto a
  new (all zero) ARGB8888 surface. SDL gives `ff7f7f7f`, this runtime `80808080`. A program that fades an opaque picture
  onto a clear layer and makes a texture of the layer gets an opaque picture on a Switch and a see-through one here,
  silently. The largest alpha difference seen was 226.
- It happens only for XRGB8888 to ARGB8888 and XBGR8888 to ABGR8888, with an alpha mod below 255, no colour mod and no
  key. SDL has a special case there that sets the destination's alpha to 255. In every other case the alphas agree, within
  1. The code follows the plan's rule, so this is a gap in the plan and the docs: they say `BLEND` only rounds
  differently.
- Suggested fix: add it to "Deviations from SDL", or set the alpha to 255 in that case, with a test.

### [minor] 2. The docs and the report leave out half of the unsupported vector instructions
- Where: `docs/sdlrender.md:63`, `tests/switch/sdlsurface/Makefile:21`, `.pipeline/036-sdl2-surfaces/02-impl-report.md`
  ("Deviations from plan": "4 `ADD` (vector, `2S`) words")
- Failing scenario (reproduced): built without `-fno-tree-vectorize`, the program has 4 unsupported words: 2 `ADD`
  (vector, `2S`) and 2 `SHL` (vector, immediate, `2S`): `0ebe87dd`, `0ebe87bd`, `0f2257ff`, `0f22579c`. A backlog ticket
  that adds only `ADD` `2S` still leaves this program, and any game that scales a rect by 4, unsupported.
- Suggested fix: name both in the three places and in the backlog. The flag itself is documented and justified.

### [minor] 3. The docs' heap limits hold only for a fresh heap
- Where: `docs/translator.md:1554`; the allocator is `translator/runtime/libc.c:213` (`c_alloc_locked`)
- Failing scenario (reproduced): a program makes 7 surfaces of 1280x720, frees them all, then makes one of 1920x1080.
  It stops with `out of guest heap for 8294400 bytes`, with nothing large in use: a freed block only serves its own size
  class. A game that changes screens can meet this. The docs say that 3 such surfaces fit.
- The allocator is older than this ticket, so only the text is at fault here.
- Suggested fix: say that freed blocks are never split or joined and that `malloc`, thread stacks and lock buffers share
  the 32 MiB. Put it in the backlog with the larger heap.

### [nit] 4. SDL picks XRGB8888 whenever `Rmask` alone is 0
- Where: `translator/runtime/sdl.c:1478`; `docs/translator.md:1550`
- Settled by running SDL: masks `0, ff00, ff, 0`, `0, 0, ff, 0` and `0, ff0000, ff00, ff` all give `0x16161804`;
  `ff0000, 0, 0, 0` fails. Here the first three stop, loudly. The report's doubt was right, and the plan's "as in SDL" is
  true only in part.
- Suggested fix: test `!r` alone, with one more mask set in the unit test, or list the stop.

## Notes, not findings
- The blit's cost per pixel is stated openly in the report and is a fair backlog item.
- The unit test does not cover reuse of renderer handles. The report says so, and the probe above did not reach 1,024 of
  them. The code is shared by all kinds.

## Verdict
`APPROVE`: 0 blockers, 0 majors, 3 minors, 1 nit.
