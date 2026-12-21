---
verdict: PLAN_CHANGES
round: 1
---
# 034 plan review (adversary, plan mode)

## What I checked, and how

I read `AGENTS.md`, `.pipeline/README.md`, `01-plan.md` and `checks.sh`, plus `docs/assessment.md` ("SDL2 step: cost"),
`docs/translator.md` (024, 025, 026), `translator/runtime/nx.c`, the `--nx-map` parts of `translator/recomp.py`
(`NxImage`, `LibProgram`, `wrapper_c`, `calls`), `tests/switch/hello`, `tests/switch-host/xlat_breakout`,
`tests/switch-ps3-emulator/breakout_frames`, `apps/breakout` and `docs/third-party.md`.

Read-only probes in the lanes container, one job at a time. Nothing in the repo was written, and no lane or RPCS3 was
run. I wrote a throwaway SDL2 program in the scratchpad that makes the same calls the plan lists. I built it in the
container's `/tmp` with devkitA64 and `switch.specs`, and linked it with `sdl2.pc`'s `Libs`. Results:

- **Link:** it fails with `sdl2.pc`'s `Libs` alone: Mesa's nv50 codegen leaves `exp2f` and `log2f` undefined. It
  links with `-lm` added. The ELF is 15 MB.
- **Segments:** no `PT_TLS` and no `PT_INTERP`. `.tdata` and `.tbss` exist (Mesa's `_egl_TLS`, libnx's
  `fsdev_last_result` and `g_fsPriority`), but `switch.ld` places them inside the RW `PT_LOAD` and emits no TLS
  header. `main.o` never calls `__aarch64_read_tp`.
- **Relocations:** `DT_RELASZ` is 0 and `DT_RELR` is present: RELR only. `NxImage` accepts the ELF.
- **SDL_main:** `SDL_main.h` has no Switch case, so `main` stays `main`, and `sdl2.pc` does not link
  `libSDL2main`. `--functions` gives `main`.
- **Undefined names in `main.o`:** the 21 `SDL_*` names the plan implies (`SDL_CreateTexture` included), plus `puts`
  (GCC's rewrite of `printf("%s\n", SDL_GetError())`). No inline header code made other calls.
- **recomp.py as it is today:** `--stats` reports `unsupported: 0`. `--lib-calls` stops at
  `library function SDL_Init ... is not replaced`, as expected.
- **recomp.py with the 21 names added to `NX_SET` in memory** (a monkeypatch in the container, not an edit):
  `--lib-calls` lists exactly those 21 names plus `puts`. Translation takes 1.6 s and writes **3.1 MB of C**, nearly
  all of it library data (see M3).
- **Default blend mode:** the disassembly of `SDL_CreateTexture` in `libSDL2.a` never stores to the texture's
  `blendMode` (offset 28, which `SDL_SetTextureBlendMode` writes). A new texture is therefore `SDL_BLENDMODE_NONE`
  (calloc), whatever its format.
- **Argument bits:** the disassembly of the probe's `main.o` shows the call
  `SDL_SetRenderDrawColor(r, f, 2*f, 3*f, 255)` passed as `mov w4, #0xffffffff` for the 255, and `w3 = 3*f` with no
  masking, which reaches 357 by frame 119 (see M1).

**Feasibility answer:** yes. The program links (with `-lm`) and translates with `--nx-map`. Nothing in it hits the
translator's refusals: no RELA, no `PT_TLS`, no `SDL_main` and no stray inline calls. `SDL_INIT_VIDEO` drags all of
EGL and Mesa into the ELF, but only as untranslated bytes.

## Findings

### M1 (major): Uint8 and int arguments arrive with unspecified upper bits, and the plan says to "clamp"
**Location:** 01-plan.md, "Renderer rules", first bullet ("The draw colour is clamped to the target"); "Wrappers"
(nothing on argument widths).

Under AAPCS64 the callee owns the extension of sub-register arguments. Disassembling the probe's `main.o` shows:
- `SDL_SetRenderDrawColor(r, f, 2*f, 3*f, 255)` is called with `w4 = 0xffffffff` and `w3 = 3*f`, which is 357 at
  frame 119.

**Failing scenario:** a wrapper that reads `cpu->x[3]` as an `int` and clamps to 0..255 gets 255 for the 357, where
SDL gets `357 & 0xff = 101`. A wrapper that reads `(int)cpu->x[4]` gets -1 and clamps the alpha to 0. Both give a
silent wrong picture. The plan's own test program will animate colour with `f`-based expressions, so this is likely
to happen. The switch-host and PS3 lanes would still agree with each other, so the hash check cannot catch it.

**Change:**
- Write the rule into the plan. A `Uint8` argument is `(uint8_t)cpu->x[n]`. An `int` or enum argument is
  `(int32_t)(uint32_t)cpu->x[n]`. `Uint32` flags are `(uint32_t)cpu->x[n]`. A pointer is the whole `x[n]`.
- Struct fields read with `g_ld32` are cast to `int32_t`, so negative `SDL_Rect.x` works (`g_ld32` zero-extends).
- Drop "clamped".
- Make the unit test pass a colour with garbage in bits 8 to 63 of the register.

### M2 (major): LockTexture's rect, pitch and unlock conversion are unspecified, and the test covers only the NULL rect
**Location:** 01-plan.md, "Edge cases", "Locked textures"; "A host unit test" (no lock case).

SDL 2.28 says `*pixels` is "appropriately offset by the locked area". For the GLES2 backend on Switch, `*pitch` is the
whole texture's row length (`w * 4`), not `rect.w * 4`. The plan says only "returns a guest buffer and pitch" and
"converted only on UnlockTexture".

**Failing scenario:** a game does `SDL_UpdateTexture(t, NULL, ...)` on a streaming texture, then
`SDL_LockTexture(t, &r, ...)` and `SDL_UnlockTexture(t)`. If unlock converts the whole guest buffer, it overwrites the
host copy that `UpdateTexture` wrote outside `r` with stale guest bytes. If lock returns the buffer's base, ignoring
`r`, the game writes at the wrong offset. Neither case is exercised by the test program (lock with NULL) or by the
listed unit-test cases.

**Change:**
- Specify all of this:
  - `*pixels` is `buf + r.y * pitch + r.x * 4` (stored with `g_st64`);
  - `*pitch` is `w * 4` (stored with `g_st32`);
  - `r` is clipped to the texture;
  - unlock converts only the locked rect.
- Add a rect lock after an `UpdateTexture` to the unit test.

### M3 (major): the licence rows are incomplete, and "none of its code is ... shipped" is not true of the package
**Location:** 01-plan.md, "Licences"; "Test program" (`sdl2.pc: SDL2, EGL, glapi, drm_nouveau, nx`).

`sdl2.pc` links `libEGL.a` and `libglapi.a` (Mesa, MIT), `libdrm_nouveau.a` (MIT), `libstdc++` and `libpthread`.
AGENTS.md requires a row for every library added. The plan adds one row (SDL2, zlib). The existing devkitA64 GCC row
names libgcc and the crt files, not libstdc++.

Also, `LibProgram` keeps every library input section except code, `.rodata`, `.eh_frame` and
`.gcc_except_table`. That covers `.data`, `.data.rel.ro`, `.got`, `.init_array`, `.tdata`, and the merged
`.rodata.str*` and `.rodata.cst*`. The probe's generated C is 3.1 MB for a `main` of 168 words: almost all of it is
SDL, Mesa and newlib data bytes.

**Failing scenario:** `make pkg` for `apps/sdlrender` compiles those bytes into the PS3 package. The row's statement
that "none of its code is translated, committed or shipped" is then false for SDL's and Mesa's data. There are also
no rows for Mesa or libdrm_nouveau. A code review against AGENTS.md's invariant would block on this.

**Change:**
- Add rows for devkitPro's Mesa (EGL, glapi) and libdrm_nouveau portlibs, with versions read from the image's
  package database. Name libstdc++ under the GCC row.
- Word the SDL row accurately: linked into the Switch ELF at test-build time. Its data sections are carried into the
  generated C and the test package, but not its code. Neither is committed.
- Optional, as a scope change: a backlog item to drop library `.data` that the program never references.

### M4 (major): the "move to engine/ps3" option breaks eight apps, and checks.sh would not notice
**Location:** 01-plan.md, "switch-ps3-emulator lane" and "Files in scope" (`engine/ps3/`); checks.sh section 7
(scope regex allows `engine/ps3/.+`).

`apps/breakout/source/frame.c` includes `sprite_fpo.h` and `sprite_vpo.h`, which are generated from
`apps/sprites/shaders`, and `engine/sprite.h`. Eight other apps add `engine/ps3` to `SOURCES` with a `*.c` wildcard:
`nxhello`, `hello`, `basics3d`, `input`, `split`, `kart`, `sprites` and `triangle`.

**Failing scenario:** the implementer moves `frame.c` and `rgba.c` to `engine/ps3`. Then `apps/kart` (no sprite
shaders) fails to compile `frame.c`, or links an unused RSX frame path into every engine app. checks.sh builds only
`apps/sdlrender`, and the lanes it runs do not include `ps3-emulator`, so this passes all checks.

Sharing "through the Makefile" has its own trap: adding `apps/breakout/source` as a `SOURCES` directory pulls in
Breakout's `main.c` and `guest.c` (a second `main`, and `breakout.c`).

**Change:**
- Remove the `engine/ps3` option from the plan and from the scope regex.
- Share by explicit file list (`frame.c`, `rgba.c`) with vpath in `apps/sdlrender/Makefile`, with no edit to
  `apps/breakout`.
- If `apps/breakout` must change, checks.sh should also run `make pkg` for `apps/breakout`.

Breakout's hashes are safe either way: they are taken from the guest's RGBA bytes in `rt_nx_host_framebuffer`,
before `frame_convert`.

### m1 (minor): renderer defaults and the Clear and FillRect(NULL) rules are missing
**Location:** 01-plan.md, "Renderer rules".

SDL 2.28 behaves as follows:
- `SDL_RenderClear` ignores the blend mode and the clip rect, and always writes RGBA.
- `SDL_RenderFillRect(NULL)` covers the whole target and *does* use the draw blend mode.
- A new texture's blend mode is `NONE` (verified in `libSDL2.a`, above), with alpha mod 255.
- The renderer's draw blend mode starts as `NONE`.

The plan also does not say whether the alpha mod applies under `NONE` (SDL: yes, `dstA = srcA * mod / 255`).

**Failing scenario:** the implementer makes Clear honour `BLEND`, or defaults new ARGB/ABGR textures to `BLEND`
(a common belief, true only for `SDL_CreateTextureFromSurface`). The hashes encode that choice, and both lanes agree
on it.

**Change:** write these five rules and add a unit-test line for each default.

### m2 (minor): copy clipping, UpdateTexture pitch and the "as SDL does" claims
**Location:** 01-plan.md, "Renderer rules" (RenderCopy) and "Edge cases" (Clipping).

- **RenderCopy:** SDL 2.28 intersects `srcrect` with the texture and then stretches that clipped rect over the
  *unchanged* `dstrect`. Say so, and say that `src` in the sampling formula is the clipped source.
  - The formula `(x - dst.x) * src.w` overflows `int` for wide destination rects (for example `dst.w` = 1,000,000
    and `src.w` = 4096). Compute it in `int64_t`.
- **UpdateTexture:** source rows are at `pixels + row * pitch`, with the caller's pitch, not `w * 4`. A rect is
  clipped to the texture, and `pitch == 0` or `pixels == NULL` returns -1.
- **Negative sizes:** "zero or negative width or height (draw nothing ...), as SDL does" holds for SDL's software
  renderer only. The Switch backend (GLES2) draws a negative-width FillRect mirrored. Call it this project's rule, not
  SDL's.

**Failing scenario:** a sprite sheet uploaded with `pitch = sheet_w * 4` and a sub-rect is read with `rect.w * 4`,
which shears the sprites.

### m3 (minor): a destroyed handle's guest block can be reused, and destroy order is unspecified
**Location:** 01-plan.md, "Wrappers", handles.

If `SDL_DestroyTexture` frees its zeroed guest block, the next `c_alloc` of the same size can return the same
address, and a stale handle becomes a valid handle to a different texture.

**Failing scenario:** destroy A, create B (same address), then copy with A: B is silently drawn, with no exit 3. The
listed unit test (use straight after destroy) passes anyway.

**Change:**
- Never free the handle blocks (they are tiny), or keep destroyed addresses in the table as tombstones.
- State what `SDL_DestroyRenderer` does with live textures (SDL destroys them) and what `SDL_DestroyWindow` does with
  a live renderer.

### m4 (minor): the link line in the plan fails as written
**Location:** 01-plan.md, "Test program" (`sdl2.pc: SDL2, EGL, glapi, drm_nouveau, nx`).

**Failing scenario:** linking with `sdl2.pc`'s `Libs` (which also hold `-lstdc++ -lpthread`) fails with
`undefined reference to exp2f` and `log2f` from Mesa's nv50 codegen.

**Change:** the Makefile adds `-lm` after the pkg-config libs. Write the full list in the plan.

### m5 (minor): checks.sh's `unsupported: 0` grep is a substring match
**Location:** checks.sh:37.

`grep -q 'unsupported: 0'` also matches `unsupported: 05`.

**Failing scenario:** a build with 5 unsupported words passes this check (the switch-host lane would then also fail
at generate.sh, but this check is meant to stand on its own).

**Change:** `tail -n 1 "$L/stats.txt" | grep -qx 'unsupported: 0'`, as `xlat_breakout/generate.sh` does.

### m6 (minor): checks.sh assumes an ELF and map layout the plan does not fix
**Location:** checks.sh:33.

checks.sh looks for the ELF with `find -maxdepth 2` and the map with `-maxdepth 3`.

**Failing scenario:** generate.sh builds in `<out>/sdlrender/` with `BUILD := build`, so the map lands at
`<out>/sdlrender/build/sdlrender.map` (depth 3, found). If it builds in `<out>/src/sdlrender/`, as a copy of the
folder tree would, the ELF is at depth 3 and the check fails with "left no ELF and map" though nothing is wrong.

**Change:** fix the paths in the plan (`<out>/src/sdlrender.elf`, `<out>/src/build/sdlrender.map`, like
xlat_breakout) and use those exact paths in checks.sh.

### n1 (nit): the empty `SDL_GetError` line is a weak assertion
**Location:** 01-plan.md, "Test program".

An empty line in both expected files says little. Print `sdl error: [%s]`, which also keeps it a `printf` call
rather than `puts`.

### n2 (nit): `--sdl-list` has no docs block or check
**Location:** 01-plan.md, "Translator"; checks.sh:26.

024 pinned the nx list in docs between `<!-- nx-list -->` markers. Do the same with `<!-- sdl-list -->`, and have
checks.sh compare the two lists rather than grep for one name.

### n3 (nit): "a wrong handle stops" differs from SDL
**Location:** 01-plan.md, "Wrappers".

SDL returns -1 or NULL and sets "Invalid renderer" or "Invalid texture". Stopping is a fine project rule, but
`docs/translator.md` should list it as a deviation.

## Answers to the brief

- **Link and translate:** yes, with `-lm` added (m4). No RELA, no `PT_TLS` segment, no `SDL_main`, no inline header
  calls. EGL and Mesa are linked but not translated; their data comes along (M3).
- **SDL 2.28 semantics:**
  - The blend formulas match the `SDL_BlendMode` documentation.
  - The `ABGR8888` and `ARGB8888` little-endian byte orders in the plan are right: R,G,B,A and B,G,R,A.
  - Gaps: Clear and FillRect(NULL) (m1), clipping (m2), UpdateTexture pitch (m2), LockTexture pitch and rect (M2),
    and register widths (M1).
- **Handle table:** sound if blocks are never reused (m3). The handles are opaque in SDL's headers, so the guest never
  reads them. The guest structs that need explicit little-endian access are `SDL_Rect` and the rect array of
  `FillRects` (with a sign cast), and the `void **pixels` (64-bit) and `int *pitch` (32-bit) outputs of
  `LockTexture`.
- **Breakout's hashes:** unaffected by the frame upload, since they are taken before conversion. The `engine/ps3`
  route breaks other apps (M4).
- **Licence:** zlib for SDL is right, but Mesa and libdrm_nouveau rows are missing, and the "not shipped" wording is
  wrong (M3).
- **checks.sh:** m5, m6 and n2; M4's missing build check.

## Verdict
PLAN_CHANGES: 4 majors (M1 argument widths and clamping, M2 lock rect and pitch, M3 licence rows and shipped data,
M4 the engine/ps3 move), 6 minors, 3 nits.
The route is feasible: the probe links (with `-lm`), carries RELR only and no PT_TLS, and translates to 3.1 MB of C.
Fold M1 to M4 into the plan and checks.sh, then the owner can approve.
