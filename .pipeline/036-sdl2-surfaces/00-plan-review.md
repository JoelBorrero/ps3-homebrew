---
verdict: PLAN_CHANGES
round: 1
---
# Plan review: 036, SDL2 surfaces

## How this was checked
- **Run:** a small program in the lanes container's `/tmp`, linked with the portlib's own surface, pixel, fill and blit
  members of `libSDL2.a` (2.28.5) and run with `qemu-aarch64`. Allocator, errors, CPU detection and the format list
  hooks were stubs. It blitted 5 pixels for each of the 4 x 4 formats, `NONE` and `BLEND`, key on and off, alpha mod
  and colour mod on and off (256 cases), tried 10 clipping cases, and
  compared keys that differ only in the top byte. With NEON reported on or off, the output was the
  same.
- **Disassembly:** `SDL_CreateTextureFromSurface`, `SDL_UpperBlit`, `SDL_LowerBlit`, `SDL_FreeSurface`, lock and unlock,
  `SDL_SetColorKey`, `SDL_AllocFormat`, `SDL_MapRGB`, and the format list in `GLES2_RenderDriver`.
- **Timing:** a stand-in built on today's `sdl.c` (finding 2).
- **From knowledge only:** where marked. No lane, repo build or RPCS3 was run.

## Findings

### 1. Major: a keyed XBGR8888 surface gives ABGR8888, not ARGB8888
`01-plan.md`, "CreateTextureFromSurface": "an X surface with a colour key gives ARGB8888".
- **Evidence (disassembly):** for a keyed `0x16161804` surface SDL looks for `0x16362004` in the renderer's formats; for
  a keyed `0x16561804` it looks for `0x16762004`. The GLES2 list holds ARGB8888, ABGR8888, XRGB8888, XBGR8888, so both
  are found.
- **Scenario:** a game makes a texture from a keyed XBGR8888 surface, then calls `SDL_UpdateTexture` on it with
  R, G, B, A bytes. On a Switch the colours are right. Under the plan's rule red and blue swap, silently, and
  `QueryTexture` reports the wrong format. The unit test would lock the mistake in.
- **Change:** XRGB with a key gives ARGB8888; XBGR with a key gives ABGR8888. Test both, with an `UpdateTexture` after.

### 2. Major: the 100,000-pair test passes with no reuse at all
`01-plan.md`, acceptance criteria: "100,000 surface and texture pairs made and destroyed without filling the heap".
- **Scenario:** an implementation never reuses a handle block. Each pair then costs 128 bytes (a 96-byte surface) plus
  16 (a texture), so 100,000 pairs use 14.4 MB of the 32 MiB heap. The test passes, and the main point of the handle
  work is untested. The stand-in, which reuses no handle blocks, grew the heap by 16.0 MB of 33.5 MB and finished.
- **Change:** make 2,000 pairs, note `c_heap_top` and the table's entry count, make the rest, and require both to be
  unchanged (the test includes `runtime.c`, so it can read them). Also test the reuse itself: the first destroyed
  handle comes back after exactly the promised number of destroys, with a zeroed block and the new object's values.
- **Cost is fine:** the stand-in's 100,000 pairs took 0.03 s on x86-64 and 0.25 s under `qemu-ppc64` at 4x4, and 0.16 s
  and 1.06 s at 32x32. The limits are 10 s and 60 s. Keep the surfaces small. A linear search would time out, so the
  count does test the lookup.

### 3. Major: blits from an X surface compare the X byte with the key
`01-plan.md`, "SetColorKey": "alpha and X bits are ignored".
- **Evidence (run):** with source pixels `ff00ff00` and `0000ff00`:

| Source format | Key | Blit, both blend modes | Texture conversion |
|---|---|---|---|
| ARGB, ABGR | either value | both skipped | both keyed |
| XRGB, XBGR | `0000ff00` | only `0000ff00` skipped | both keyed |
| XRGB, XBGR | `ff00ff00` | only `ff00ff00` skipped | both keyed |

- **Scenario:** a game writes an XRGB8888 picture with 255 in the X byte and sets the key with `SDL_MapRGB(0, 0, 0)`,
  which has 0 there. On a Switch its black pixels are drawn by `SDL_BlitSurface`. Under the plan they vanish, silently.
- **Change:** in `UpperBlit`, compare R, G and B for alpha formats and all 32 bits for X formats. In
  `CreateTextureFromSurface`, compare R, G and B for all four. Test both X values against both keys. If the plan keeps
  its simpler rule, list it as a deviation that changes the picture.

### 4. Minor: the "never a corrupted heap" claim is false
`01-plan.md`, "Edge cases", last bullet.
- The surface struct, its pixels and the format blocks are ordinary live heap blocks, so `rt_c_free` accepts them.
  The checked release only sees that some live block starts at that address, not whose it is.
- **Scenario A:** the guest calls `free(surface->pixels)`, then `malloc` of the same size class and gets that block.
  `SDL_FreeSurface` finds a live block and releases it, so the next `malloc` returns memory already in use.
- **Scenario B:** the guest calls `free(surface)` after `SDL_FreeSurface`. The block goes back to the heap, a `malloc`
  takes it, and the delayed reuse later zeroes the guest's data.
- Both are bugs in the guest, and the runtime's host memory stays safe. The gap is the claim and its missing stop.
- **Change:** either bring `translator/runtime/libc.c` into scope (also in `checks.sh`'s `allowed`) and mark blocks the
  runtime owns, so that `free` and `realloc` of one stop; or state the limit, and check the block's class before every
  release and every reuse. The mark is better: a class needs 5 bits of the byte in `c_heap_cls`.

### 5. Minor: X-format textures need a rule for alpha that does not come from pixels
`01-plan.md`, "Formats": "`CreateTexture` accepts the two X formats too, by the same reading rule".
- The host copy is R, G, B, A and starts as zero bytes; drawing into a target texture stores alpha in it.
- **Scenario:** an XRGB8888 target texture is cleared with (0, 0, 0, 0), then copied with `BLEND`. If only
  `UpdateTexture` and `UnlockTexture` set alpha 255, the copy is invisible. An opaque black box is expected (from
  knowledge: the GLES2 shader for X formats sets alpha to 1). A new X texture never updated has the same problem.
- **Change:** say that an X texture's alpha is 255 whenever it is sampled, whatever was stored. Test a new one and a
  target one with `BLEND`. Also, `sdl_convert` treats every format except ABGR8888 as B, G, R: XBGR8888 needs its own
  case.

### 6. Minor: blitting a surface to itself works in SDL
`01-plan.md`, "UpperBlit", last bullet.
- **Evidence (run):** copying pixels 0 to 2 of `1 2 3 4` to x = 1 on one surface returned 0 and left `1 1 2 3`, a
  correct overlapping copy.
- **Scenario:** a text console or a scrolling background moves its own surface up by one line. It works on a Switch and
  stops here.
- **Change:** allow it by reading the clipped source into a temporary buffer first. That is one rule for every mode.
  If the stop stays, list it as a deviation.

### 7. Minor: the heap is the real size limit, not 16384
`01-plan.md`, "Create and free": "Sides from 0 to 16384".
- The guest heap is 32 MiB in power-of-two blocks, and the largest block is 16 MiB. A 1280x720 surface takes 4 MiB, so
  7 fit; a 1920x1080 one takes 8 MiB, so 3 fit. Nothing above 16 MiB of pixels (2048x2048) can ever be made.
- **Scenario:** a game that keeps 8 full-screen backgrounds as surfaces runs on a Switch and stops here.
- **Change:** write these numbers in `docs/translator.md`, make the stop's message give the size asked for, and put a
  larger heap in the backlog.

### 8. Minor: `flags` is 8 on a Switch, not 0
`01-plan.md`, "The structs".
- **Evidence (disassembly and run):** SDL sets `SDL_SIMD_ALIGNED` (8) when it allocates pixels. A surface with a side
  of 0 has flags 0.
- **Scenario:** the test program prints every public field, so its expected output would record a value no Switch gives.
  A normal game only tests bit 1 through `SDL_MUSTLOCK`.
- **Change:** use 8 with pixels and 0 without.

### 9. Minor: the X byte after a blit is not always 0 in SDL
`01-plan.md`, "Formats": "Blits write it as 0".
- **Evidence (run):** a plain `NONE` blit between equal X formats copies the source's X byte. ARGB to XBGR leaves the
  destination's. ARGB to XRGB with `BLEND` leaves 255 for an opaque pixel. Most other cases give 0.
- **Scenario:** a program that compares whole 32-bit pixels of an X surface after a blit can see another value. The
  picture is the same, unless that surface is then blitted with a key (finding 3).
- **Change:** keep the rule (it makes `MapRGB` comparisons work) and list it as a deviation. Say that skipped pixels
  keep their X byte, and decide whether a `BLEND` pixel with alpha 0 does.

### 10. Minor: the table must hand out indexes, not pointers
`01-plan.md`, "Handles": "a host hash table from address to entry".
- **Scenario:** the hash table stores `sdl_handle *`. The 17th handle makes `realloc` move the array, and every stored
  pointer dangles.
- **Change:** store indexes in the hash table and in the reuse queue. Keep `sdl_find` returning an entry with `dead`:
  `sdl_view_test.c` uses it and is outside the scope.

### 11. Nits
- `CreateRGBSurface` with only an alpha mask (`0, 0, 0, 0xff000000`) gives XRGB8888 in SDL (run). The plan stops.
- `FreeSurface` of a locked surface and `FillRect` on a locked surface both work in SDL. The plan accepts them only by
  saying nothing; say it and test it.
- `next` in a format block, and `map` in a surface, are not 0 in SDL (run). List them as deviations.
- After reuse, a stale handle can reach a live object without a stop. Add this to the docs, whose text now says a later
  handle never reuses an address. The test message at `tests/host/sdl_wrappers_test.c:266` says the same.
- Add a clipping test with one rect used as both `srcrect` and `dstrect`, which games do.
- Do the `refcount` subtraction unsigned: a guest value of `INT32_MIN` overflows otherwise.

## Rules confirmed
- **Clipping:** the order and the written-back rect are right (disassembly). All 10 cases run agree with the rule,
  negative and fully clipped ones included.
- **Defaults:** `BLEND` for alpha formats, `NONE` for X formats, alpha mod 255.
- **Format fields:** masks, shifts, losses (`Aloss` 8 for X), 32 bits and 4 bytes are right for all four formats.
  `format->refcount` was 1, then 2 with a second surface, then 1 after its free.
- **`MapRGB` and `MapRGBA`:** right for all four, X byte 0.
- **Colour key:** alpha is ignored for the alpha formats (for X formats, see finding 3). Flag 0 turns it off.
- **`NONE` with an alpha mod:** alpha is multiplied and stored; an X source stores the mod itself.
- **Texture from a surface:** without a key the format is the surface's. An alpha format with a key keeps its format and
  is converted, so keyed pixels get alpha 0 and keep their colour. Mods are copied, not applied. The blend mode is
  `BLEND` with a key, otherwise the surface's.
- **`FreeSurface`, lock counts, sides of 0:** as the plan says.

## Are the stops too strict?
- **Locked surface in a blit:** no. SDL returns -1 and draws nothing, so the program is already broken.
- **NULL surface:** no. SDL returns an error or crashes. A loud stop fits 034's rule.
- **Changed `clip_rect`:** acceptable. `SDL_SetClipRect` is not on the list, so only a direct write reaches this.
- **Self-blit:** yes, see finding 6.

## Is handle reuse sound?
Yes, with findings 2, 4 and 10 fixed.
- A texture never outlives its renderer, so its `renderer` cannot name a reused entry. Destroying a target texture
  clears `target`. Destroying a renderer clears its window's `renderer`, and destroying a window destroys its renderer.
- Queues are per kind, so a block always has the right size.
- `sdl_get` returns the host object, not the entry, so a table realloc does not hurt callers.
- Handle memory is bounded by the most live objects of a kind plus the queue. Pixels are released at once.

## Size
One round is reasonable: 035 had 15 functions and took two. No split is needed. If one is wanted, cut after step 1: the
handle table, reuse, `SDL_Quit` by kind and the X-format textures form one ticket, and need no new program. Surfaces
and `SDL_CreateTextureFromSurface` form the next.

## `checks.sh`
No bug found by reading that would pass a broken ticket or fail a good one; it was not run. Nits:
- Section 5 records `before` after the lanes have run, and section 6 lists only files git does not ignore. An ignored
  build output that a lane leaves in the repo is never reported. Record `before` at the start.
- An empty word list passes the personal-data scan silently. Use `test -s` instead of `test -f`.
- Nothing checks `HSDL00036`. Grep for it in `apps/sdlrender/Makefile`.
- If `libc.c` comes into scope (finding 4), add it to `allowed`.

## Verdict
`PLAN_CHANGES`: 0 blockers, 3 majors, 7 minors, plus nits. All three majors are small edits to the plan.
