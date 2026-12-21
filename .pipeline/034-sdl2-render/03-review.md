---
verdict: APPROVE
round: 1
---
# Code review

Reviewed `git diff 1d4205e -- . ':(exclude).pipeline/034-sdl2-render'` (5 tracked files) and the 15 untracked files.

## Lanes run again
One run of `.pipeline/034-sdl2-render/checks.sh` in the lanes container (ps3dev-opt, devkitPro's volume,
`PRIVATE_WORDS` set), after the implementer's docs fix:
- all lanes and checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/034-sdl2-render/checks.sh` -
  **ALL CHECKS PASSED** (exit 0). This covers: files; identical expected files; `--sdl-list`; no expected or generated
  file changed and `regenerate.sh` reproducible; `--lib-calls` names all listed and in the docs; `unsupported: 0`;
  the full host lane (with `sdl_wrappers_test`); the full switch-host lane (with `xlat_sdlrender`); switch-ps3-emulator
  `sdlrender_frames` and `breakout_frames` (RPCS3 headless, 2 passed); `engine/` unchanged; `apps/sdlrender` `make pkg`
  with nothing written in the repo; personal-data and email scans; no build outputs; scope.
- After the run, `git status` shows only the ticket's files. The run left nothing in the repo.

## Plan conformance
- Acceptance criteria: all met.
  - **Masking.** Every wrapper masks its arguments. `Uint8` (draw colour, alpha mod) uses `(uint8_t)`. `int` and
    enums (window w/h, renderer index, access, w/h, pitch, count, blend modes) use `(int32_t)(uint32_t)`. `Uint32`
    (flags, format) uses `(uint32_t)`. Pointers use the whole register.
  - **Renderer rules.** They match the plan exactly (`sdl.c:229-246`, `:600-635`):
    - blend uses `+127` rounding and an integer `dstA`;
    - alpha mod is `a*mod/255`, also under `NONE`;
    - `RenderClear` forces `NONE`, and `FillRect(NULL)` uses the blend mode in force;
    - the source is clipped with the destination left as it is, then 64-bit nearest sampling, then the destination
      is clipped to the screen;
    - `<= 0` sizes draw nothing and return 0.
  - **Overflow.** `x - d.x` is always in `[0, d.w)` with `d.w <= INT32_MAX`, so the 32-bit subtraction cannot
    overflow. The product is taken in 64 bits, and `sx < s.x + s.w`, so sampling stays inside the texture. Clip
    ends are 64-bit. I found no overflow on huge rects or scales.
  - **UpdateTexture.** It reads rows from `pixels` with the caller's pitch and does not offset by a clipped rect,
    which is what SDL 2.28 does.
  - **Lock.** It writes `*pixels` at the rect offset with `g_st64` and `*pitch = w*4` with `g_st32`. Unlock
    converts only the locked rect.
  - **Byte order.** ABGR8888 is a `memcpy` of the R,G,B,A bytes and ARGB8888 is a B,G,R,A swap, on bytes only.
    Both are correct on a big-endian host, and the RPCS3 lane confirms it with hashes identical to x86-64.
  - **Format constants.** The values (0x16762004, 0x16362004), the blend modes, the access values, the init flags
    and the renderer flags match SDL 2.28's headers.
  - **Handles.** Handle blocks are never released. Destroyed entries stay in the table as tombstones, `sdl_get`
    stops on a dead or wrong-kind handle (exit 3), and destroying a window or renderer destroys what belongs to it.
  - **recomp.py.** SDL is added to `lib_set` only for `--nx-map` programs, and `wrapper_c` routes only names in
    `SDL_SET`. Nothing else changes, and C library programs are unaffected. Breakout's expected and generated
    outputs are unchanged, both in checks.sh section 2 and in the `breakout_frames` RPCS3 run.
  - **Licences.** `docs/third-party.md` has rows for SDL2 (zlib), Mesa EGL/glapi (MIT), libdrm_nouveau (MIT) and
    libstdc++ (GPL-3.0+ with the runtime exception). They state that the libraries' data ends up in the locally built
    generated C and package, which are never committed. `docs/translator.md` "Library data" states the same, along
    with the backlog item.
- Out-of-scope changes: none. `engine/` and `apps/breakout/` are untouched, and Breakout's files are shared by name
  through `vpath`.
- Owner's checks: none required. The optional RPCS3 look is not done, and it does not block.

## Deviations (decisions)
1. **Wrapper names `rt_sdl_SDL_*`:** accepted. This is the literal reading of `rt_sdl_<name>`, and it is consistent
   between `recomp.py`, `guest.h` and `sdl.c`.
2. **Failure paths stop instead of returning -1:** accepted. This is the plan's triage n1 and its rule of "never a
   silent wrong picture", and it is documented.
3. **UpdateTexture does not write the lock buffer:** accepted. It matches the GLES2 backend: there `pixel_data` is a
   separate buffer from `calloc`, `UpdateTexture` only does a `TexSubImage`, and `Unlock` uploads only the locked
   rect. It is documented and unit-tested.
4. **Extra `frames 120` line:** accepted. It makes the test stronger, because a run that stops early can no longer
   pass, and the two expected files are still byte-identical.
5. **`frames.h` under `tests/switch-host/xlat_sdlrender/`:** accepted. It is inside the allowed folder and follows
   the precedent of `xlat_breakout/input.h`.
6. **Window title, position and flags ignored:** accepted. None of them changes the picture, and this is documented.
7. **SDL2 row says zlib although the package metadata says LGPL:** accepted. SDL 2.x is zlib, and the row records
   the discrepancy.

## Findings
### [minor] Destroying a texture whose guest buffer the guest freed corrupts host memory instead of stopping
- Where: `translator/runtime/sdl.c:157`
- Failing scenario:
  1. A guest locks a streaming texture with a NULL rect, so `*pixels == t->buf`.
  2. The guest wrongly calls `free(pixels)`. `rt_c_free` accepts it.
  3. Later the guest calls `SDL_DestroyTexture`, or `SDL_Quit` or a destroy cascade runs.
  4. `c_block(t->buf)` returns 0, and `c_release(t->buf, 0, at)` writes `c_free_head[-1]`. That is an
     out-of-bounds host write, a silent corruption rather than a stop.

  `rt_c_free` and `rt_c_realloc` both check `cls == 0` and stop. This path skips that check. It needs a guest bug to
  trigger, so it is minor.
- Suggested fix: `unsigned cls = c_block(t->buf); if (!cls) { fprintf(stderr, "recomp: SDL_DestroyTexture: the
  texture's buffer 0x... was freed by the guest ...\n"); rt_fatal(); } c_release(t->buf, cls, at);`

### [nit] The unit test does not put garbage in the upper bits of a few `int` arguments
- Where: `tests/host/sdl_wrappers_test.c:194` (`FillRects` count 3), `:223`/`:277`/`:292` (`UpdateTexture` pitch),
  and the `CreateTexture` w/h calls
- Failing scenario: if `(int32_t)(uint32_t)` were later dropped from the pitch, the count or the texture w/h, no test
  would fail. Those calls pass clean registers, and GCC's w-register writes in the Switch program zero bits 32-63.
  The code masks them correctly today.
- Suggested fix: pass `GARBAGE | 16` as a pitch and `GARBAGE | 3` as a count.

### [nit] The test program does not itself check that the area outside the partial lock is unchanged
- Where: `tests/switch/sdlrender/source/main.c` (the lock loop)
- The plan says that both the test program and the unit test check this. The program only feeds the result into
  hashes that this same implementation produced, so on that side the check is a cross-lane agreement, not an
  independent one. The unit test checks it properly (`UnlockTexture leaves the rest...`). Acceptable as it is.

### [nit] Unverified claims in the docs
- Where: `docs/translator.md:1346` ("the Switch's GLES2 backend draws a negative-width rect mirrored") and
  `docs/sdlrender.md:65,78` ("2 seconds")
- Neither claim has evidence. The 2 seconds assumes 60 Hz flips, which RPCS3 and a real console should give but
  which nobody measured.
- Suggested fix: write "may draw it mirrored" and "about 2 seconds at 60 Hz".

### [nit] The docs' docker command has no `--pull=never`
- Where: `docs/sdlrender.md:39`
- Failing scenario: none in practice, because the lanes image is local. Other repo docs pin the image the same way,
  so this is only for consistency.
