---
verdict: PLAN_CHANGES
round: 1
---
# 026 plan review (adversary, round 1)

The approach works: a scratch port of the game, built with the pinned devkitA64/libnx and translated with
`recomp.py --nx-map`, ran 900 frames on the host and in RPCS3, and the framebuffer hashes matched bit for bit.
The plan's translator scope is still incomplete, though, and three parts of `checks.sh` cannot pass or check
nothing as written. There are 4 majors, 7 minors and 2 nits.

## What was measured (lanes container, both volumes; scratch copy in `/scratch/pr026`, nothing in the repo)

- **Unpatched upstream with the pinned libnx:** fails at `KEY_MINUS`, `KEY_LEFT`, `KEY_RIGHT` (gamelogic.c), so a
  patch is needed.
- **The sketched port** builds in 3.5 s:
  - pad API: `padConfigureInput`, `padInitializeDefault`, `padUpdate`, `padGetButtons`, `HidNpadButton_Plus`,
    `_Minus`, `_AnyLeft`, `_AnyRight`;
  - thread, sockets, nxlink and `sleep` removed;
  - `updateWorld` runs every third loop.
- **The patched ELF:**
  - `ET_DYN`;
  - no `PT_TLS`;
  - `RELASZ 0`;
  - RELR 104 bytes;
  - its own functions: `checkOverlap`, `initWorld`, `main`, `render`, `renderAttractText.part.0`, `renderBlocks`,
    `renderScore`, `updateWorld`;
  - its only indirect branches are `ret`.
- **Library calls the program's code makes** (a probe over `LibProgram`):
  - already handled: `appletMainLoop`, `padConfigureInput`, `padInitializeWithMask` (`padInitializeDefault` is inline),
    `padUpdate`, `memcpy` ×10 (struct copies). `padGetButtons` is inline (`NX_CONSTEXPR`, reads `buttons_cur`).
  - missing (recomp stops with `library function nwindowGetDefault called at 0x100001d4 is not replaced`):
    `nwindowGetDefault`, `framebufferCreate`, `framebufferMakeLinear`, `framebufferBegin`, `framebufferEnd`,
    `framebufferClose`, and **`itoa` ×2 (newlib)**.
- **`--stats`:** `unsupported: 18`. All 18 are in `updateWorld`: GCC 15's `-O2` SLP vectoriser emits `mov v.s[1], w`
  (INS), `zip1 v.4s`, `mov x, v.d[n]` (UMOV) and `ld1 {v.s}[1]`. With `make DEFINES=-fno-tree-vectorize`:
  `unsupported: 0`.
- **Host run** (my wrappers for the 6 libnx functions and `itoa`, frame-driven script, FNV-1a 64 over the 1280x720x4
  guest bytes):
  - generating the C takes 0.2 s and compiling it with gcc `-O2` takes 2.5 s;
  - **900 frames take 6.3 s** on the owner's M1 under the container's x86-64 emulation. The host lane's default
    `HOST_TIMEOUT` is 10 s.
  - The frame-300 picture is correct (bricks, ball, paddle, score, balls).
- **PS3 run:** the same harness built with ppu-gcc (`-std=c11 -Dasm=__asm__`) and run with `tools/rpcs3-run.sh`, without
  RSX.
  - **Hashes identical to the host's at frames 1/300/600/900**: byte order holds.
  - Guest clock: 17.2 s for 900 frames (**19.1 ms per frame before any upload or conversion**).
  - Whole run: 28 s wall time, against the lane's 60 s `PS3_TIMEOUT`.
- **RGBA8 and byte order:** `RGBA8(r,g,b,a)` is `r | g<<8 | b<<16 | a<<24`, so a little-endian store gives bytes R, G,
  B, A. The plan is right.
- **libnx `framebufferCreate`:**
  - accepts 1 to 3 buffers and formats 1 to 7;
  - with `framebufferMakeLinear`, `framebufferBegin` returns the single shadow linear buffer (`fb+48`) every frame.
- **Lanes container tools:** **`patch` is not installed** (`dpkg -l patch`: `un`). git 2.43 is present; `git apply -p1`
  applies a `diff -ru` patch both outside a repo and in a build folder inside one.
- **Timing:** devkitA64 build plus translation ≈ 4 s, well inside generate.sh's 120 s.
- **Private words:** 0 files in the repo hit the private word list.

## Findings

### Major

1. **Decision 2, "Translator", and Edge cases: `updateWorld` is vectorised into four SIMD forms the recompiler lacks.**
   - **Why it matters:** `recomp.py --vector-list` has no INS (general), ZIP1, UMOV or LD1 (single lane). The 18 words
     become `rt_unsupported`, so the program stops on the first `updateWorld` after a game starts. Both tests and the
     RPCS3 check would fail at run time, not at translation.
   - **Suggested change:** build the patched game with `make DEFINES=-fno-tree-vectorize`. The upstream Makefile
     already puts `$(DEFINES)` in `CFLAGS`, so this needs no patch hunk; measured: 0 unsupported. Record it in the
     plan, `generate.sh`, `apps/breakout/Makefile` and `docs/breakout.md`, and add a check that `--stats` ends
     `unsupported: 0`.
   - **Alternative:** add those four instructions to the recompiler with tests. Their test files would need adding to
     "Files in scope" and to `checks.sh`'s scope regex.

2. **Decision 2: `itoa` is a newlib call that is not replaced.**
   - **Why it matters:** `renderScore` and `renderBallCount` call `itoa`. It is not in `LIB_COMMON`, so translation
     stops with "library function itoa ... is not replaced". The plan says only `NX_LIB` grows and calls everything
     else "already translated code", which is wrong for this game.
   - **Suggested change:** add `itoa` to `LIB_COMMON` (`translator/recomp.py`) and `rt_c_itoa` to
     `translator/runtime/libc.c`: `int` value, base 2 to 36, returns x1. Note in the plan that upstream's
     `char ballCountChar[1]` makes `itoa` write 2 bytes into a 1-byte array. That overflow lands on the guest stack;
     it is deterministic and must not be rejected. Add `--lib-list` and `--nx-list` to the docs'
     wrapper lists.

3. **`checks.sh` section 2, Decision 3 and acceptance criteria: `patch` does not exist in the lanes container.**
   - **Why it matters:**
     - `patch -p1 --dry-run` always fails, so section 2 always reports "does not apply cleanly". Its second half then
       never runs.
     - An `apps/breakout/Makefile` or `generate.sh` that calls `patch` cannot build in the switch-host or
       switch-ps3-emulator lanes.
     - The image cannot be changed without the network.
   - **Suggested change:** use `git apply -p1 --check` and `git apply -p1` everywhere: checks.sh, generate.sh,
     the app Makefile, the acceptance criterion's wording and `ports/breakout/README.md`. Measured: it works on a
     `diff -ru a b` patch outside a repo and inside one.

4. **`checks.sh` section 4 and Decision 5: the reference-image check verifies nothing and cannot find its input.**
   - **Why it matters:**
     - `$f` is computed and never used.
     - `find "$L" -path "*xlat_breakout*" -name frame300.rgba` can never match. host-lane's work folder is a bare
       `mktemp -d` (no "xlat_breakout" in its path) and is deleted by its `trap` on exit.
     - The fallback runs `generate.sh`, which only builds and translates. Nothing runs the program, so no dump is
       made.
     - `breakout-reference.py --check <png>` is then given no dump.
     - Decision 5 also does not say where the test writes the dump. host-lane runs the test with the repo root as
       its working folder, so a relative path writes into the repo, and a fixed `/tmp` path is shared state.
   - **Suggested change:**
     - The test writes `frame300.rgba` only when an environment variable names a path (for example `BREAKOUT_DUMP`);
       the default is no file.
     - checks.sh section 4 runs `generate.sh "$L/ref"` and builds `tests/switch-host/xlat_breakout/*.c` exactly as
       host-lane does (`gcc -std=c11 -O2 ... -I "$L/ref"`).
     - It runs that build with `BREAKOUT_DUMP=$L/ref/frame300.rgba`, then
       `breakout-reference.py --check docs/images/breakout-reference.png "$L/ref/frame300.rgba"`. Drop the `find`.

### Minor

5. **Decision 2 and Edge cases: what libnx does with `framebufferMakeLinear` is described wrongly.**
   - libnx returns the same shadow linear buffer from every `framebufferBegin`, and `framebufferEnd` copies it out.
     There is no buffer the guest alternates between.
   - "flips buffers" and the edge case "the guest never writes the buffer being shown" do not apply.
   - Allocating 2 guest buffers wastes 8 MiB of the 32 MiB guest heap (`c_alloc` rounds 3.6 MB up to a 4 MiB class).
   - Suggested spec:
     - `framebufferMakeLinear` allocates one zeroed 1280×720×4 buffer;
     - `framebufferBegin` returns it with stride 5120 (and is an error without MakeLinear);
     - `framebufferEnd` calls the hook;
     - `nwindowGetDefault` returns a non-null guest block;
     - `framebufferCreate` and `MakeLinear` return 0 in x0.

6. **Decision 4, the host test's time and checkpoints: the run uses most of its time budget.**
   - 900 frames took 6.3 s of the host lane's 10 s `HOST_TIMEOUT` on the owner's machine.
   - With a plausible script (start, move, let it drop), the frame-600 and frame-900 hashes were identical: the game
     was already over, so the last checkpoint added nothing.
   - Suggested change: either run about 600 frames, or choose the checkpoints and the script so that every checkpoint
     shows play in progress (a brick broken, a ball lost). Record the measured run time in the plan.

7. **Decision 4: "plus the score and balls left" has no source.**
   - The game prints nothing, and the test cannot see guest globals: the generated C has no symbols.
   - Either drop those lines, or say how the test gets them. For example, `generate.sh` writes a header with
     `worldState`'s guest address from `aarch64-none-elf-nm`. In `struct WORLD_STATE`, `balls` is at +2064, `score`
     at +2068 and `gameover` at +2072 (the blocks are 170 × 12 bytes).

8. **Byte-order test coverage: the RGBA-to-A8R8G8B8 conversion is never tested on a big-endian CPU.**
   - `nx_framebuffer_test.c` runs only in the host lane, because the big-endian lane runs `tests/big-endian`.
   - The emulator test hashes before conversion.
   - Suggested change: add a `tests/big-endian/` copy, or a wrapper that includes the host test (and add it to the
     scope), or have the PS3 test also print the converted bytes of a few known pixels.

9. **Decision 1, play speed: "play speed matches upstream" holds only at 60 fps.**
   - RPCS3 measured 19.1 ms per frame before upload and conversion. With vsync that is 30 fps, so the game would run
     at half speed.
   - Either state that play speed follows the frame rate and record it with the frame-time line, or flip without
     waiting for vsync.

10. **Decision 3, RSX: one texture is overwritten while the RSX may still be reading it.**
    - Overwriting the single texture without waiting risks tearing or a half-updated frame.
    - Use two textures in turn, as nxhello does with its two vertex buffers, or wait for the previous flip.
    - Name the texture format: linear A8R8G8B8, pitch 5120, as nxhello's `set_font_texture` does with
      `GCM_TEXTURE_FORMAT_LIN`, because 1280×720 is not a power of two.

11. **Files in scope and the checks.sh section 8 regex: three changes are missing.**
    - **`docs/translator.md`:** 024 and 025 documented the libnx wrappers and host hooks there. The new hook
      `rt_nx_host_framebuffer`, the six `NX_LIB` entries and `itoa` belong there too, but the file is not in scope.
    - **Default hook:** the plan should say `nx.c` defines a default `rt_nx_host_framebuffer` in its
      `#ifndef RT_NX_HOST_HOOKS` block, so `xlat_nxhello` still links.
    - **Test hooks:** `xlat_breakout/main.c` must define all five hooks.
    - **Reference image size:** a stored-deflate 1280×720 RGBA PNG puts about 3.7 MB in git.
      `nxhello-reference.png` is 3 KB, made with zlib level 9. Have `--check` compare decoded pixels, which does not
      depend on the zlib version, and write with `zlib.compress(raw, 9)`.

### Nit

12. **Decision 3, START:** START is mapped to +, and + quits upstream, so pressing START exits at once. A player is
    likely to press it to start a game. Say so in `docs/breakout.md` ("- starts, START quits"). SELECT+START is then
    redundant but harmless.
13. **`ports/breakout/README.md`, the upstream link:** the link names a person in its URL path. Point to
    `third_party/switch-breakout/UPSTREAM.md` instead of repeating it outside `third_party/` (D18's exception covers
    only that folder). Also state that the patch carries MIT-licensed context lines, under
    `third_party/switch-breakout/LICENSE`.

## The rest of checks.sh

- Sections 1, 3, 5, 6, 7 and 8 match the repo's lanes:
  - the test-count expressions equal host-lane's discovery;
  - `PASS .*$t$` matches the emulator lane's lines.
- Section 7's word check covers `third_party/` as well; it gets 0 hits today.
- The scope regex otherwise covers the plan's files (`translator/runtime/[a-z_]+\.[ch]` admits `libc.c` for `itoa`).
