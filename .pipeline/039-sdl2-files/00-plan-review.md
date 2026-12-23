---
verdict: PLAN_CHANGES
round: 1
---
# Plan review: 039-sdl2-files

Checked against the disassembly of devkitPro's `libSDL2.a` 2.28.5, `libnx.a` (`romfs_dev.o`), its newlib (`flags.o`) and
libsysbase (`iosupport.o`), the runtime, the Makefile rules and `checks.sh`. Offsets are hexadecimal, inside the named
function. RPCS3 was run on two small probes. No lane was run.

The plan is sound in shape. Three majors: one rule makes ordinary music files disappear silently, and two path rules
differ from the Switch. The rest is small and mostly wording.

## Findings

### Major

**M1. A sound or file that does not fit the guest heap becomes a silent NULL.** "Whole files" (`A full heap gives NULL`),
"Edge cases" (`a sound that does not gives NULL`).
- Why: the guest heap is 32 MiB in blocks of a power of two (`docs/translator.md`, 036 "Create and free";
  `c_alloc` in `translator/runtime/libc.c`). A request over 16 MiB needs a 32 MiB block, which never fits because the
  heap already holds other blocks. 16 MiB is 95 seconds of 44,100 Hz stereo 16-bit sound. A game with a longer music WAV
  plays it on a Switch and runs mute here, with `SDL_GetError` empty. 24-bit files reach the limit sooner, at 4/3 of
  their data. This also contradicts the plan's own "Errors" rule: "What SDL can do and this runtime cannot stops with a
  message", and 036's and 038's, which stop.
- Replace in "Whole files": "`A full heap gives NULL.`" with "**A full heap stops, with the number of bytes in the
  message** (deviation: SDL gives NULL)."
- Replace in "Edge cases": "A picture or a sound that fits no heap block stops, with the number of bytes in the message, as
  036's surfaces do. The size asked for comes from the bytes that are in the file, never from a length the file claims,
  so a damaged file cannot cause this stop. `SDL_malloc`, `SDL_calloc` and `SDL_realloc` give NULL, as 023's do."
- Add to the unit test: a `SDL_LoadWAV_RW` and a `SDL_LoadFile` over 16 MiB, each stopping in a child process.

**M2. Mode `rw` opens a romfs file on a Switch; the plan gives NULL.** "Paths", second bullet: "any mode with `w`, `a` or `+`
gives NULL".
- Evidence: newlib `__sflags`: the first character picks the access (8 to 18, a8 to b4). After it only `b` (48), `x` (50) and
  `+` (58 to 74) mean anything; any other character is skipped. So `rw` and `ra` are plain read-only.
  `romfs_open` refuses only when `flags & 3` is not 0 (1c to 20).
- Failing case: `SDL_RWFromFile("romfs:/level.dat", "rw")`, a common slip, loads on a Switch and gives NULL here.
- Replace with: "A path that starts with `romfs:` while it is mounted: a mode that starts with `w` or `a`, or has a `+`
  anywhere, gives NULL (romfs is read-only). Other characters after the first are ignored, as newlib does: `rw` reads."
- Add `rw`, `r+b` and `rb+` to the unit test's paths.

**M3. Path splitting is more forgiving than libnx, and the test would lock that in.** "Paths": "empty parts and `.` are dropped".
- Evidence, `navigateToDir`: one slash after the colon is skipped (54 to 74). Then a `/` found at the start of what is left
  fails (84 to 8c, to 19c, error 0x8a). So `romfs://a.bmp` and `romfs:/img//a.bmp` do **not** open. `.` and `..` are special only
  in folder parts, those with a `/` after them (c4 to 104, 138 to 17c). `romfs_open` looks the last part up as a file name as
  it is (54 to 78), so `a.bmp/`, `a.bmp/.` and `img/..` fail too. With the plan's rule `a.bmp/` and `a.bmp/.` open.
- Failing case: a path built as `base + "/" + name` with a base that ends in `/` is NULL on a Switch and opens here. The
  acceptance criterion "doubled slashes" would then test a wrong result.
- Replace "The rest is split at `/`; ... `..` drops the part before it, if any." with: "After the first colon, one `/` is
  skipped if there is one (without it the path is the same: `chdir` is not supported). The rest is split at `/`. **An
  empty part gives NULL**, so a doubled slash or one at the end does. The last part is the file's name, and `.` or `..` there
  gives NULL. In the parts before it, `.` is dropped and `..` drops the part before it, or nothing at the root.
  **Deviation:** a folder that is only named and left again by `..` is not checked, so `none/../a.bmp` opens; on a Switch it
  is NULL."
- The runtime has to do this itself: RPCS3's `fopen` accepts `/app_home/romfs//a.txt` (probe).

### Minor

**m1. `SDL_SetColorKey` on an INDEX8 surface can fail.** "Two more surface formats".
- Evidence: `SDL_SetColorKey` 18 to 2c, b4 to cc: with a palette, a key at or above `ncolors` returns -1 and changes nothing,
  even with flag 0. The plan does not mention it, and 036's rule returns 0 and turns the key on.
- Replace the "Colour key" bullet with: "Colour key: BGR24 compares the pixel's 24 bits with the whole key. INDEX8 compares the
  index; `SDL_SetColorKey` with a key at or above `ncolors` returns -1 and changes nothing, whatever the flag."

**m2. Pixels at or above `ncolors` in an INDEX8 surface are not defined.** Same section.
- Why: `SDL_LoadBMP_RW` refuses them, but `SDL_FillRect`, a direct write or a lowered `ncolors` (all allowed) can make them.
  `SDL_MapSurface` fills a zeroed 256-entry table only up to `ncolors` (170 to 214), so a plain copy gives 0, 0, 0, 0. An
  implementer who reads `colors` past `ncolors` would give white, or read outside the block.
- Add: "A pixel whose index is at or above `ncolors` stops `SDL_UpperBlit`, `SDL_CreateTextureFromSurface` and the
  conversions."

**m3. "Its A bytes are ignored" hides a difference that shows.** Same section.
- Evidence: `SDL_DetectPalette` calls a palette opaque only if every A is 255 or every A is 0. Otherwise
  `SDL_CreateTextureFromSurface` picks a format with alpha (48 to 60) and `SDL_ConvertSurface` sets `BLEND` (434 to 450, 510,
  344 to 364). `SDL_FindColor` compares the entries' A (44, 58 to 60).
- Failing case: `pal->colors[3] = (SDL_Color){255, 0, 0};` leaves A at 0. On a Switch that colour is then transparent in a
  texture. Here it is opaque, with no message.
- Replace with: "Every call that reads the palette stops if an entry below `ncolors` has an A other than 255 (`the palette's
  alpha`)." If ignoring is kept, mark it "**deviation**" and say what is lost.

**m4. A WAV block size of 0 counts as 1.** `fmt ` rule.
- Evidence: `SDL_LoadWAV_RW` a30 to a3c store 1 for a block size of 0. The only test after it is
  `channels * bits % (block * 8) == 0` (a88 to a9c). So mono 8-bit with 0 loads normally. The plan gives NULL.
- Replace the last sentence of the bullet with: "A block size of 0 counts as 1. It must then be `channels * bits / 8`; another
  stops if it divides that, and gives NULL otherwise."

**m5. The file that starts with `WAVE` has no length after it.** `SDL_LoadWAV_RW`, first bullet.
- Evidence: 314 to 338 set the position to 4 and the length to 0. The next chunk header is read at byte 4 of the stream
  (508, 54c to 57c), right after the four letters, counted from the stream's start and not from where it stood.
  A file made as the plan says (`WAVE`, length, chunks) would have its length read as a chunk's name.
- Replace with: "Also a file that starts with `WAVE` and no `RIFF`: its first chunk is at byte 4 of the stream, right after
  those letters, even if the stream did not start at 0. Its length is unknown."

**m6. "The search ends at the RIFF length" is not exact enough to test.** Second bullet.
- Evidence: the end is `start + 8 + length`. A chunk is read while it is greater than the end of the last chunk with its
  padding byte (470 to 488, 4e0 to 4f4). The chunk may then run past the end and is used whole (`very strict` only, 5cc). With an
  unknown length the end is `start + 8 + 0xffffffff` (364 to 370). The 10,001st try fails before it reads (4f8 to 500).
- Replace with: "The RIFF end is `start + 8 + length`. Another chunk is read only while the end of the last one, padding byte
  included, is below it (the first one at `start + 12`). A chunk that starts below it is used even if it goes past it. The search also
  ends at the file's end, or once `fmt ` and `data` are found. It uses the first of each. ... So does a 10,001st try."

**m7. The order of NULL and stop is open in both loaders.** The tests promise "cut at every byte: never a stop", which depends
on it, and an SDL failure must win over our stop.
- WAV, SDL's order: missing chunks (6bc to 6dc); `fmt ` too short (8e0 to 8f4, 978 to 9cc); channels, then rate (9d0 to 9f0); bits of 0
  for a known tag (a28 to a2c); only then the tag (a4c on). Add: "The checks come in this order: chunks, `fmt ` size, channels,
  rate, bits of 0, then the tag. The first that fails decides; a stop is only reached when all before it pass. On NULL,
  `spec` is not written."
- BMP. Add: "The checks come in this order: `BM`, header size, a header that ends early, width and height, then bits,
  compression and masks, then the 16384 limit." A side of -2^31 must be taken in 64 bits (SDL negates it in 32, 240 to 244).

**m8. Mounting twice does change something.** "Paths", third bullet.
- Evidence: `romfsMountSelf` always takes a new slot and `AddDevice` replaces the device of the same name.
  `romfsUnmount` removes the device but only one slot. After two mounts, the first unmount ends all access, and a second
  unmount still gives 0. **The "not found" result is 0x1359 (4953):** `romfsUnmount` 9c.
- Also, open streams do not stay usable on a Switch: `romfsUnmount` closes the file behind them (7c to 98).
- Replace with: "`romfsMountSelf(name)`: `romfs` only; another name stops. Gives 0, and adds 1 to a count. `romfsUnmount("romfs")`
  gives 0x1359 (libnx's `NotFound`) if the count is 0. Else it takes 1 off, gives 0, and `romfs:` is not mounted until the next
  `romfsMountSelf`, whatever the count. **Deviations:** open streams stay usable, a program with no files still gets 0
  (0x1559 on a Switch), and there is no limit of 32 mounts."

**m9. `SDL_ConvertSurface` stops are missing for a foreign format pointer.** The plan says "another stops" for the format only.
- Add: "`format` must be the `format` of a live surface, as for `SDL_MapRGB`. The same for `SDL_GetRGB` and `SDL_GetRGBA`. An
  INDEX8 format whose surface was freed stops." INDEX8's block is per surface and is reused, so a stale pointer must be
  looked up among live surfaces, not in the four-entry table `sdl_map` walks today.

**m10. How the lane tests find the files is not said.** "On the PS3", second bullet; "Files in scope".
- Why: `tools/host-lane.sh` runs `$W/prog` from the caller's folder and gives the test only `-I $W/gen`. `main.c` cannot know that
  temporary path, so `romfs_load` has no root. The folder is also removed after each test.
- Add: "`generate.sh` also writes `<out>/romfs_root.h`, with `#define ROMFS_ROOT "<out>/romfs"` (absolute). Only
  `xlat_sdlfiles/main.c` includes it."

**m11. `PKGFILES` is one folder, copied into the package's root.** The Makefile bullet.
- Evidence: `ppu_rules` line 70: `cp -rf $(PKGFILES)/* $(BUILDDIR)/pkg/`. `$(CURDIR)/romfs` cannot be given to it as it is: the
  files would land beside `USRDIR`, and `checks.sh` 5 would fail.
- Replace with: "The Makefile copies them to `$(CURDIR)/romfs`, next to the `.self`, and to `$(CURDIR)/build/pkgfiles/USRDIR/romfs`,
  with `PKGFILES` set to `$(CURDIR)/build/pkgfiles` for this program only. `assets.py` is a prerequisite of the generated C.
  `make clean` removes `$(CURDIR)/romfs`." In `.gitignore` anchor it (`/apps/sdlrender/romfs/`), so that no other `romfs` folder
  is hidden.

**m12. No fallback when `argv[0]` has no folder.** `main.c` bullet. `main` takes no arguments today.
- Why: only RPCS3's `/app_home/<name>.self` was tried. A loader on a real PS3 may pass no argument or a bare name. Then the
  root would be empty, and every file silently missing.
- Add: "If there is no `argv[0]` or it has no `/`, the root is `/dev_hdd0/game/<APPID>/USRDIR/romfs`, and the normal build prints
  that it was assumed." The owner's check should say to read that line.

**m13. `checks.sh` does not check the two libnx calls, nor that the emulator meets the hard file cases.** Section 3 checks only
SDL names in `--lib-calls`, though the plan says the program calls all 33.
- Add after the `new.txt` loop: `for nm in romfsMountSelf romfsUnmount; do grep -qw "$nm" "$L/libcalls.txt" || bad "the test program does not call $nm"; done`
- Add to the program's criterion: "Among the missing files are a folder, a file used as a folder and a wrong letter case, so
  that `romfs_load`'s `errno` rules run on RPCS3 too." The probe shows they can pass: 21, 20 and 2 (`EISDIR`, `ENOTDIR`, `ENOENT`).

**m14. A path outside `romfs:` that cannot be read is a silent NULL.** "Paths", third bullet.
- Why: a game that keeps its data beside its NRO reads relative or `sdmc:/` paths, and works on a Switch. By the "Errors"
  rule it should stop, or be named as an exception. A stop would break the usual "is there a save file?" test, so NULL is right.
- Add: "**Deviation:** such a file is reported as missing even if the program's author ships it there; `docs/translator.md`
  says to move it to `romfs:/`." The same for a path over 255 bytes: it should **stop** (`a path over 255 bytes`), not give NULL.

### Nits

- **n1.** `SDL_LoadBMP_RW`, on success with `freesrc` 0: say where the stream stays, "after the last row read, with its
  padding" (67c to 6b4). And: "For 8, 24 and 32 bits a row's padding bytes are copied into the surface's" (580 to 59c), which
  decides the pixel hashes if they cover `pitch`. Say that the program's hashes cover `w * bytes` of each row.
- **n2.** "A header that ends early" gives NULL here by our own check. SDL reads the missing fields as 0 (a file's end sets no
  error) and fails later on the first row. The result differs only if the pixel offset points into the header. One line as
  a deviation is enough.
- **n3.** Bits of 9 to 14 or 17 to 23: SDL passes them to `SDL_CreateRGBSurface` (6b8 to 6d8, 668), and 12 gives an RGB444 surface. NULL is
  fine; call it a deviation. A 64-byte header reads no masks (1ec to 1f0), so with compression 3 SDL makes it XRGB8888.
- **n4.** `SDL_LoadWAV_RW` with a `data` length far over the file (streamed files say 0xffffffff): SDL asks for that many bytes
  (ec4 to ee8) and fails if the heap cannot give them. Ours loads what is there. A good deviation, but list it.
- **n5.** Docs to correct with the ticket, not only to extend: 034 "No supported call but the audio ones (038) fails" and "four
  pixel formats", 036 "Formats. Four", `pitch` is `w * 4`, `palette` 0, "Not supported: `SDL_LoadBMP` and `SDL_RWops`,
  `SDL_ConvertSurface`", and 034 "files come in a later ticket". Add them to step 5.
- **n6.** `sdl_formats[]` is searched by `SDL_CreateTexture` and `SDL_CreateRGBSurfaceWithFormat`. If the two new formats go in
  that table, both calls would start to accept them. Add to the unit test: both still stop for `0x17401803` and `0x13000801`.

## Verified correct
- **Streams** (`SDL_rwops.o`): block of 72 bytes, `type` at 40, values 2, 4, 5; NULL rules of the three constructors; `mem_read`'s
  overflow and partial items; `mem_write`, with `n` for a `size` of 0; const write 0; memory seek limits; -1 for another
  `whence`; file seeks past the end are kept (`romfs_seek` 28 to 4c) and read 0 (`romfs_read` 14 to 20); below 0 is -1.
- **Numbers:** all seven zero their variable first and ignore the read's result, so missing bytes are 0 and a value cut short
  keeps the bytes it got. For the big-endian ones the swap comes after. Results are zero-extended.
- **`SDL_LoadFile(_RW)`:** NULL source, 0 byte at the end, length, close, `rb`. **Memory:** the zero sizes of the four.
  **Paths:** both functions give NULL.
- **Structs:** BGR24 masks, shifts, `Aloss` 8; INDEX8 losses 8, shifts and masks 0; its format is never shared, `refcount` 1;
  palette 24 bytes, `version` 1, `refcount` 1 (2, then `SDL_FreePalette`), 256 entries of 255; pitch rounded up to 4.
- **`SDL_MapRGB(A)`** (first smallest distance, A included) and **`SDL_GetRGB(A)`**, with 0 at or above `ncolors`.
- **`SDL_CreateTextureFromSurface`:** the first of the renderer's formats (`GLES2_RenderDriver`: ARGB, ABGR,
  XRGB, XBGR) whose alpha matches the need, so XRGB8888, or ARGB8888 with a key;
  `BLEND` with a key, else the surface's mode; matching by index for INDEX8, by R, G, B for BGR24; colours kept.
- **`SDL_ConvertSurface`:** pixels, mods, key dropped with alpha 0 or converted, and all the blend mode cases. (SDL also keeps
  `ADD`, `MOD` and `MUL`, mask 0xffff8eef at 1e0, and copies `clip_rect` at 338. 036 stops for both, so neither can show here.)
- **BMP:** signature, header sizes, 12-byte header, height sign, bit counts, 24-bit is BGR24, all-zero alpha (compression 0
  only), palette place, count and clamp to 256, `ncolors`, padding rules, bit order, index check, the seek back on failure,
  and the close.
- **WAV:** early NULL without a close; `fact` ignored by default; `fmt ` after `data`; extensible sizes and GUIDs; bit counts;
  24-bit into the top 3 bytes; whole blocks only; NULL and 0 with success for no block; every `spec` field; final position with
  `freesrc` 0 (the RIFF end without padding, else the end of `data`).
- **Host side:** RPCS3 gives `argv[0]` as stated; `fopen` below it works, with sizes; letter case counts there.
- **`checks.sh`:** the plan names 31 functions; the lists have 109 and 13 names today; test names, lane counts, the package
  path and the scope pattern fit the scripts. Nothing in it looks unable to pass once m11 is done.
