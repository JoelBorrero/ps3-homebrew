---
verdict: APPROVE
round: 1
---
# Code review

## Lanes run again
One full run of `PRIVATE_WORDS=<word list> bash .pipeline/039-sdl2-files/checks.sh` in the lanes container: `ALL CHECKS PASSED`, exit 0.
- host: `bash tools/host-lane.sh` - 48 passed, 0 failed (553 s)
- big-endian: `bash tools/big-endian-lane.sh` - 34 passed, 0 failed (585 s)
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 9 passed, 0 failed (263 s)
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh <3 tests>`, twice - 3 passed, 0 failed
  (649 s) and 3 passed, 0 failed (648 s). As in the report, only the six SDL programs ran, not the lane's other tests.
- package: `make pkg SDLRENDER_PROGRAM=sdlfiles` - exit 0 (166 s)

## Extra checks, on copies outside the repo
- **Fuzzing BMP and WAV.** 110,000 made and damaged files (seeds 39, 1, 2, 3), each from a disk stream and from guest memory, some
  from the middle of a stream. A second reader, written in Python from the plan's rules, gave the same answer for every file: NULL,
  a stop, or the size, format, palette, pixels or samples, and the final position.
- **Overruns inside guest memory.** For those runs every guest heap block was guarded to its exact size with an address
  checker (a planted overrun of the palette block was caught). No error in the loaders, and none in the conversion, blits (also onto itself)
  and fill run on each loaded picture under 100 a side.
- **Byte order.** 20,000 more files (seed 77) gave the same answers on x86-64 and on 64-bit big-endian PowerPC under QEMU.
- **Machine code.** `SDL_ConvertSurface`'s key and blend rules, and the order of `SDL_LoadBMP_RW`'s checks, its colour count and its
  masks, were compared with the disassembly. They match the plan.
- **Mutations.** 700 of 1,214 one-line changes to `sdl.c`, `nx.c` and `romfs.h`, picked with a fixed seed, against `sdl_files_test` and
  `sdl_surface_test` (or `romfs_test`): 624 killed, 74 survived, 2 did not compile. All 68 for `nx.c` and `romfs.h`: 67 killed, 1 survivor that
  changes nothing. Most survivors change nothing visible. Those that matter are in the first finding; a dozen were also run against `xlat_sdlfiles`'s lines.

## Plan conformance
- Acceptance criteria met / missed: all met. Both lanes read their files from disk through `romfs.h`. No rule was found that the code breaks.
- The seven choices where the plan is silent: none gives a silent wrong result. The fifth (a `fmt ` chunk cut short) cannot be reached
  in practice, because a `data` chunk must follow it. The others stop, give the NULL SDL also gives, or concern only the TTY and the build.
- Out-of-scope changes: none. No personal data, login names in paths, build outputs, `.bmp` or `.wav` files. No new third-party file.
- Owner's checks: optional, still empty. That does not block the verdict.

## Findings
### [minor] Some written rules can be broken without any test failing
- Where: `tests/host/sdl_files_test.c:358`, `:503`, `:512`, `:760`, `:1067`, `:1421`
- Failing scenario: the code is right today, but each of these changes to `translator/runtime/sdl.c` passes `sdl_files_test` and
  `xlat_sdlfiles`:
  - `:4027`, the 0 byte after `SDL_LoadFile`'s data removed. The tests' blocks hold a 0 there already. In a game that reuses a freed block, the
    text would run on into old bytes.
  - `:3746`, `free(rw->data)` removed: each file opened leaks all its bytes on the PS3. `:4444`, `SDL_FreeWAV` that frees nothing: each
    sound leaks guest heap. The 5,000 loads watch only the guest heap, and no test looks at a block after `SDL_FreeWAV`.
  - `:4199`, an 8-bit picture whose last padding is missing loads instead of giving NULL.
  - `:3250`, the index check looks only at the first row: every INDEX8 source in those tests is one row high. An index without a colour in
    row 2 would then draw uninitialised memory.
  - `:3383`, `SDL_MapRGB` on INDEX8 with the wrong green distance: the near-colour cases differ almost only in red.
  - `:3651`, a conversion that writes one row too many, over the next guest block.
  - `:3920`, `SDL_RWread` without the 64-bit check: the one case tried wraps to exactly 0.
- Suggested fix: fill and free a block before `SDL_LoadFile`; check `is_block_free` after `SDL_FreeWAV`; count the hook's blocks or watch
  memory over the loads; add an 8-bit file without its last padding, a two-row INDEX8 source with the bad index below, a colour that differs in green, a two-row
  conversion followed by a check of the next block, and a product that wraps to a small number.

### [nit] A large file holds up to twice its size, and running out of memory is reported as an unreadable file
- Where: `apps/sdlrender/source/romfs.h:50`, `:55`
- Failing scenario: a 33 MiB file keeps a 64 MiB block until its stream is closed, and needs 96 MiB for a moment while the block grows.
  `docs/translator.md` says the cost is the file's size, up to 64 MiB. If `realloc` fails on the PS3, the message is "cannot be read, or is over 64 MiB".
- Suggested fix: shrink the block with `realloc` before returning it, and say "or does not fit in memory" in the message.

### [nit] The test program relies on the order in which arguments are evaluated
- Where: `tests/switch/sdlfiles/source/main.c:170`, `:178`
- Failing scenario: C leaves the order open. A compiler that evaluates from the right closes the stream before `SDL_RWwrite` uses it, so the program
  stops with "the rwops ... was destroyed", and `SDL_RWtell` on line 178 prints 8, not 13. Today's pinned compiler goes from the left.
- Suggested fix: put each result in a variable first, as the `SDL_Read*` lines above do with separate `printf` calls.

### [nit] Two sentences of 036 are no longer exact
- Where: `docs/translator.md:1611`, `:1641`
- Failing scenario: a reader of 036 alone learns that functions returning an `int` return 0 and that there is one block per format, never
  freed. Since 039 `SDL_SetColorKey` can return -1, and each INDEX8 surface has its own format block, freed with it.
- Suggested fix: add "but for 039's INDEX8" to both.
