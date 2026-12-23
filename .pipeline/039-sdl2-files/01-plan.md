---
status: approved
ticket: 039
base_sha: bb63900
lanes: host, big-endian, switch-host, switch-ps3-emulator
round: 1
---
# 039: SDL2 by symbol, files and images

## Goal
Translated SDL2 programs load their own pictures (BMP), sounds (WAV) and data files with SDL's functions, from the
program's `romfs:/`. On the PS3 that is a folder in the installed package. x86-64 and RPCS3 give the same bytes.

## Non-goals
- Writing files, `sdmc:/`, saved games; the C library's `fopen` family; `chdir`.
- `SDL_AllocRW` and streams the program makes itself, `SDL_RWFromFP`, the `SDL_Write*` helpers, `SDL_SaveBMP`.
- SDL_image, SDL_ttf, SDL_mixer. `SDL_AudioCVT`. Palette functions, making 24- or 8-bit surfaces by hand.
- RLE and 16-bit BMP files; ADPCM, A-law and mu-law WAV files. They stop with a message.

## New functions (31, added to `--sdl-list`; 140 in all)
- Streams: `SDL_RWFromFile`, `SDL_RWFromMem`, `SDL_RWFromConstMem`, `SDL_RWsize`, `SDL_RWseek`, `SDL_RWtell`, `SDL_RWread`,
  `SDL_RWwrite`, `SDL_RWclose`.
- Numbers: `SDL_ReadU8`, `SDL_ReadLE16`, `SDL_ReadLE32`, `SDL_ReadLE64`, `SDL_ReadBE16`, `SDL_ReadBE32`, `SDL_ReadBE64`.
- Whole files: `SDL_LoadFile`, `SDL_LoadFile_RW`.
- Memory: `SDL_malloc`, `SDL_calloc`, `SDL_realloc`, `SDL_free`.
- Paths: `SDL_GetBasePath`, `SDL_GetPrefPath`.
- Pictures: `SDL_LoadBMP_RW`, `SDL_ConvertSurface`, `SDL_ConvertSurfaceFormat`, `SDL_GetRGB`, `SDL_GetRGBA`.
- Sounds: `SDL_LoadWAV_RW`, `SDL_FreeWAV`.

## New libnx functions (2, added to `--nx-list`; 15 in all)
`romfsMountSelf` and `romfsUnmount`, which libnx's inline `romfsInit` and `romfsExit` call.

## Decision for the log (D26)
**A program's `romfs:/` is a folder named `romfs` next to the PS3 program**, inside the package's `USRDIR`. The files are not in
the ELF (on a Switch they are appended to the NRO), so whoever builds the package supplies the folder. A file is read whole
into host memory when it is opened, so every seek and read after that is the same code on every lane. The cost is
memory: a file may have at most 64 MiB, and it is held until its stream is closed.

## Rules (written in `docs/translator.md`, implemented exactly)
034 to 038's rules stay. The behaviour was read from devkitPro's `libSDL2.a` 2.28.5 (`SDL_rwops.o`, `SDL_bmp.o`,
`SDL_wave.o`, `SDL_surface.o`, `SDL_pixels.o`, `SDL_malloc.o`) and `libnx.a` (`romfs_dev.o`).

**Errors.** A missing or damaged file is normal, so these calls fail as SDL's do (NULL, 0 or -1). `SDL_GetError` stays
empty. What SDL can do and this runtime cannot stops with a message.

**Paths, `SDL_RWFromFile(file, mode)`.**
- NULL if either is NULL or empty, or if the mode does not start with `r`, `w` or `a`.
- A path that starts with `romfs:` while it is mounted: a mode that starts with `w` or `a`, or has a `+` anywhere, gives NULL
  (romfs is read-only). Other characters after the first are ignored, as newlib does: `rw` reads. After the first colon one `/`
  is skipped if there is one. The rest is split at `/`. An empty part gives NULL, so a doubled slash or one at the end does. The
  last part is the file's name; `.` or `..` there gives NULL. In the parts before it `.` is dropped and `..` drops the part
  before it, or nothing at the root. The host is asked for the parts joined with `/`; a folder or a missing file gives NULL; a
  joined path over 255 bytes stops. Letter case counts on the Switch and on the PS3's disk. **Deviation:** a folder that is
  named and left again by `..` is not checked: `none/../a.bmp` opens.
- `romfs:` while not mounted, and every other path, is a file that is not there: NULL for a mode starting with `r`; a mode
  starting with `w` or `a` on another path stops (`writing files`); on `romfs:` it is NULL. **Deviation:** a file the author ships
  outside `romfs:` is reported as missing; the docs say to move it there.
- `romfsMountSelf(name)`: `romfs` only, another name stops. Gives 0, and adds 1 to a count. `romfsUnmount("romfs")` gives `0x1359`
  (libnx's "not found") if the count is 0. Else it takes 1 off, gives 0, and `romfs:` is not mounted until the next
  `romfsMountSelf`, whatever the count. Another name gives `0x1359`. **Deviations:** open streams stay usable, a program with no files still gets 0, and there
  is no limit of 32 mounts.

**Streams.** A stream is a handle like 034's (a new kind, `rwops`), with a 72-byte guest block: `type` at 40 is 2 for a file, 4 for
`SDL_RWFromMem`, 5 for `SDL_RWFromConstMem`; all else is 0 (**deviation:** its function pointers cannot be called). A NULL,
closed or wrong handle stops. `SDL_Quit` leaves streams alone.
- `SDL_RWFromMem(mem, size)` and `SDL_RWFromConstMem`: NULL if `mem` is NULL or `size` (an `int`) is 0 or less. The bytes stay
  the program's: reads see its later changes.
- `SDL_RWread(rw, ptr, size, n)`, in 64 bits: 0 if `size` or `n` is 0, or if `size * n` does not fit. Copies
  `min(size * n, bytes left)` bytes, moves on by as many, and returns the whole items among them.
- `SDL_RWwrite`: 0 for a file and for const memory. For memory: `n` items, or as many whole ones as fit; copies them, moves
  on, returns the number; a `size` of 0 returns `n`.
- `SDL_RWseek(rw, offset, whence)`: 0 set, 1 current, 2 end; another gives -1. Memory: the position is limited to 0 and the
  size. File: a position below 0 gives -1 and moves nothing; one past the end is kept, and reads there give 0. Returns the position.
- `SDL_RWtell` is `SDL_RWseek(rw, 0, 1)`. `SDL_RWsize` is the size. `SDL_RWclose` ends the handle and returns 0.
- `SDL_ReadU8` to `SDL_ReadBE64`: that many bytes with one read; bytes that are missing count as 0. The result is in the
  whole of w0 (x0 for 64 bits), zero-extended.

**`SDL_LoadFile_RW(src, datasize, freesrc)`:** NULL if `src` is NULL. Else reads from the position to the end into a block of the
program's heap, puts a 0 byte after it, stores the length (a `size_t`) if `datasize` is not NULL, and closes `src` if `freesrc` is not 0.
`SDL_LoadFile(file, datasize)` opens with `rb` and closes. **A full heap stops, with the number of bytes in the message**
(deviation: SDL gives NULL): the largest block is 16 MiB, and a game would silently lose its music.

**Memory.** The four are 023's `malloc`, `calloc`, `realloc` and `free`, with SDL's sizes: `SDL_malloc(0)` asks for 1;
`SDL_calloc` with either 0 asks for 1 by 1; `SDL_realloc(NULL, 0)` asks for 1. Blocks from any of these, `SDL_LoadFile` and
`SDL_LoadWAV_RW` may be freed by any of them, or by `free`. `SDL_FreeWAV` is `SDL_free`.
`SDL_GetBasePath` and `SDL_GetPrefPath` give NULL, as on a Switch.

**Two more surface formats,** made only by `SDL_LoadBMP_RW`:

| Format | Value | Bytes a pixel | Struct |
|---|---|---|---|
| `SDL_PIXELFORMAT_BGR24` | `0x17401803` | 3: B, G, R | bits 24, bytes 3, masks and shifts as XRGB8888, `Aloss` 8; one block for the format, as 036 |
| `SDL_PIXELFORMAT_INDEX8` | `0x13000801` | 1: a palette index | bits 8, bytes 1, masks and shifts 0, losses 8; its own block for each surface, `refcount` 1 |

- `pitch` is `w * bytes` rounded up to 4. Everything 036 says about surfaces holds with this pitch.
- An `INDEX8` surface's format has a `palette` (offset 8): `SDL_Palette`, 24 bytes: `ncolors` 0, `colors` 8, `version` 16
  (1), `refcount` 20 (1). `colors` is a block of 256 `SDL_Color` (R, G, B, A bytes), all 255 at first. The runtime reads the
  palette from guest memory at each call, so what the program writes there counts. Every call that reads it stops if an entry
  below `ncolors` has an A other than 255 (`the palette's alpha`): SDL may make such colours transparent. The
  palette, its colours and the format block are the runtime's, freed with the surface. Every call on the surface stops if
  the program changed `palette`, `colors` or set `ncolors` outside 1 to 256.
- A pixel whose index is at or above `ncolors` stops `SDL_UpperBlit`, `SDL_CreateTextureFromSurface` and the conversions.
- Neither format has alpha: pixels read as alpha 255, and the blend mode starts as `NONE`.
- `SDL_FillRect` writes the low 3 bytes, or the low byte, of the colour.
- `SDL_MapRGB` and `SDL_MapRGBA`: BGR24 as XRGB8888. INDEX8: the first entry with the smallest sum of squared differences in
  R, G, B and A, where every entry's A is 255.
- Colour key: BGR24 compares the pixel's 24 bits with the whole key; INDEX8 compares the
  index. `SDL_SetColorKey` with an INDEX8 key at or above `ncolors` returns -1 and changes nothing, whatever the flag.
- `SDL_UpperBlit`: both may be a source, for any destination but INDEX8. BGR24 may be a destination: its alpha reads as 255
  and is not written. An INDEX8 destination stops.
- `SDL_CreateTextureFromSurface`: the texture is `XRGB8888`, or `ARGB8888` with a colour key; pixels that match the key
  get alpha 0 and keep their colour. The rest as 036.
- `SDL_GetRGB(pixel, format, &r, &g, &b)` and `SDL_GetRGBA`, for all six formats: the bytes at the shifts; alpha 255
  without one. INDEX8: the entry, with alpha 255; 0, 0, 0 (and 0) for an index at or above `ncolors`.

**`SDL_ConvertSurface(src, format, flags)`** and **`SDL_ConvertSurfaceFormat(src, format, flags)`** make a new surface of the same size in one
of the four 32-bit formats; another stops. The flags are ignored. NULL for a NULL `src` or format.
- A format pointer, here and in `SDL_GetRGB(A)`, must be the `format` of a live surface or one of the shared blocks; an INDEX8
  format whose surface was freed stops, so it is looked up among live surfaces.
- Pixels are copied without mods, key or blending; without a source alpha it is 255; an X byte is 0. A locked source is
  accepted. The mods are copied. `userdata` is 0.
- With a key, to a format with alpha: matching pixels get alpha 0 and keep their colour, and the new surface has no key.
  Matching is by index for INDEX8, by R, G and B otherwise.
- With a key, to an X format: the new surface has a key, the converted colour.
- The blend mode is `BLEND` if the new format has alpha and either the source has it or there was a key; also if the alpha
  mod is not 255; else `NONE`.

**`SDL_LoadBMP_RW(src, freesrc)`.** The file starts at the stream's position. NULL for a NULL `src`, a file that does not start with
`BM`, a header that ends early, a header size below 40 other than 12, a width of 0 or less, or a height of 0.
- Header size 12: 16-bit width, height and bits. Else 32-bit width and height (below 0: rows from the top down), bits,
  compression and number of colours used. Rows otherwise go from the bottom up. 1 plane or not is ignored.
- Compression 0: 1, 2, 4 and 8 bits give INDEX8; 24 BGR24; 32 `ARGB8888`, and if every pixel's alpha is 0 all become 255;
  15 and 16 stop; any other count gives NULL.
- Compression 3 with 32 bits: the red, green, blue masks after a 40-byte header, or in a header of 52 or more, and alpha
  in one of 56 or more (else 0), must be one of the four 32-bit formats'; pixels are kept as they are. Any other mask or
  compression stops.
- Colours, for INDEX8, right after the header: B, G, R and one ignored byte (no such byte with header size 12). The number is the
  header's; 0 or over 256 is 256 (also for fewer bits, as SDL does). It becomes `ncolors`. Colours past the file's end stay 255.
- Pixels, at the offset the file header gives, in rows padded to 4 bytes; 1, 2 and 4 bits are taken from the top of each byte.
  A row that ends early gives NULL; for 1, 2 and 4 bits the padding may be missing. An index at or above the number of
  colours gives NULL.
- The checks come in this order: `BM`, header size, a header that ends early, width and height (taken in 64 bits), then bits,
  compression and masks, then the 16384 limit. The first that fails decides.
- For 8, 24 and 32 bits the padding bytes are copied into the surface's. On success the stream stays after the last row read, with its
  padding. **Deviations:** NULL for a header that ends early even if the pixel offset points into it, and for 12-bit files; a
  64-byte header with compression 3 stops.
- On failure the stream goes back to where it was. In every case it is closed if `freesrc` is not 0.

**`SDL_LoadWAV_RW(src, freesrc, spec, audio_buf, audio_len)`.** Returns `spec`, or NULL. NULL without closing `src` if any pointer is NULL. First
`*audio_buf` is NULL and `*audio_len` 0.
- `RIFF`, a length, `WAVE`, then chunks; a chunk of odd length has a padding byte. Also a file that starts with `WAVE` and no
  `RIFF`: its first chunk is at byte 4 of the stream, right after those letters, even if the stream did not start at 0; its
  length is unknown. A RIFF length of 0 also means unknown.
- The RIFF end is `start + 8 + length`; unknown, `start + 8 + 0xffffffff`. Another chunk is read only while the end of the last one,
  padding byte included, is below it (the first is at `start + 12`). A chunk that starts below it is used even if it goes past it.
  The search also ends at the file's end, or once `fmt ` and `data` are found; it uses the first of each. `fmt ` after `data`, or
  a missing one, gives NULL. So does a 10,001st try.
- The checks come in this order: chunks, `fmt ` size, channels, rate, bits of 0 (for a known tag), then the tag, then bits and
  block size. The first that fails decides; a stop is only reached when all before it pass. On NULL, `spec` is not written.
- `fmt `, at least 16 bytes: tag, channels (1 to 255), rate (1 to 2^31 - 1), byte rate (ignored), block size, bits. Tag 0xFFFE
  (at least 40 bytes, extra size 22 or more) takes the tag from its GUID, `<tag> 0000 0010 8000 00AA00389B71`.
- Tag 1 with 8, 16, 24 or 32 bits, or tag 3 with 32. Tags 2, 6, 7 and 17 stop. Any other tag or bits gives NULL. A block size
  of 0 counts as 1. It must then be `channels * bits / 8`; another stops if it divides that, and gives NULL otherwise.
- The sound is the data chunk's bytes that are in the file, whole blocks only, in a block of the program's heap: 24 bits
  become 32, with 0 in the low byte. With no whole block it is NULL and 0, and the call still succeeds.
  The size asked for comes from the bytes in the file, never from a length it claims (**deviation**: SDL asks for the claimed
  length, and can fail). A full heap stops, as for `SDL_LoadFile`.
- `spec`, 32 bytes, all 0 but freq, format (`AUDIO_U8`, `AUDIO_S16LSB`, `AUDIO_S32LSB`, `AUDIO_F32LSB`), channels, silence
  (0x80 for `AUDIO_U8`) and samples (4096). `size` stays 0, as in SDL.
- `src` is closed if `freesrc` is not 0. If not, it is left at the end the RIFF length gives, or after the data chunk if that is
  unknown; after a failure its position is not defined (**deviation**).

**Host hook** (`guest.h`), one define, `RT_SDL_HOST_FILES`:
`int rt_sdl_host_file(const char *path, uint8_t **data, uint32_t *size)`: `path` as joined above, such as `img/a.bmp`. 1: `*data` is a
`malloc`ed block (never NULL) of `*size` bytes, which the runtime frees. 0: no such file. -1: it is there but cannot be read, or is over
64 MiB: the runtime stops with the path in the message. Default: 0.

**On the PS3 (`apps/sdlrender`).** `source/romfs.h`, plain C with no PS3 calls, has
`static int romfs_load(const char *root, const char *path, uint8_t **data, uint32_t *size)` with `fopen` and `fread` in a loop: 0 when `errno` says the
file or a folder on the way is not there, or that it is a folder; -1 for other errors. Both lanes' hosts use it.
- `main.c`: the root is the folder of `argv[0]` plus `/romfs` (RPCS3 gives `/app_home/<name>.self`: tried, `fopen` there works
  headless). If there is no `argv[0]` or it has no `/`, the root is `/dev_hdd0/game/<APPID>/USRDIR/romfs`. The normal build prints
  the root once on the TTY, and that it was assumed if it was.
- `generate.sh` writes the program's files to `<out>/romfs/` with `assets.py`, and `<out>/romfs_root.h` with `#define ROMFS_ROOT "<out>/romfs"`
  (absolute), which only `xlat_sdlfiles/main.c` includes.
- The Makefile copies them to `$(CURDIR)/romfs`, next to the `.self`, and to `$(CURDIR)/build/pkgfiles/USRDIR/romfs`, with `PKGFILES` set to
  `$(CURDIR)/build/pkgfiles`, for this program only: the other five packages do not change. `assets.py` is a prerequisite of
  the generated C. `make clean` removes `$(CURDIR)/romfs`; `.gitignore` gets `/apps/sdlrender/romfs/`.

## Acceptance criteria (testable)
- [ ] The 31 and 2 functions are on their lists, documented by name in `docs/translator.md`, and follow the rules above.
- [ ] `tests/switch/sdlfiles` is a new Switch program written for this project. It calls all 33 (through `romfsInit` and SDL's
      `SDL_LoadBMP` and `SDL_LoadWAV` macros where they exist). It draws loaded pictures of 1, 4, 8, 24 and 32 bits
      (one with a key, one converted, one blitted to a surface) for 120 frames, queues a loaded sound,
      prints each picture's size, format and an FNV-1a hash of its pixels (`w * bytes` of each row), each sound's spec, length and hash, a text file's
      contents, and what missing and damaged files give (among them a folder, a file used as a
      folder and a wrong letter case, so that `romfs_load`'s `errno` rules run in RPCS3). `_Static_assert`s check the offsets of `SDL_RWops.type`, `SDL_Palette`
      and `SDL_AudioSpec`.
- [ ] Its files come from `tests/switch/sdlfiles/assets.py <folder>`, original and the same bytes every run (no time, no random).
      No `.bmp` or `.wav` file is committed.
- [ ] `xlat_sdlfiles` and `sdlfiles_frames` print the same lines and frame hashes (034's checkpoints, `frames 120`, one `audio` line).
      The two expected files are byte-identical. RPCS3 reads the files from disk, through `romfs.h`.
- [ ] `apps/sdlrender` builds it with `SDLRENDER_PROGRAM=sdlfiles` (`APPID` `HSDL00039`), and its package holds `USRDIR/romfs/` with every file.
- [ ] Host unit test `tests/host/sdl_files_test.c`, with files made by hand in the test (never from SDL under QEMU):
  - paths: each way to NULL, `rw`, `r+b`, `rb+`, `.` and `..` in and at the end, doubled slashes, mounting and unmounting twice, the bytes the hook is asked for, -1 stopping;
  - streams: every rule above, at both ends, items cut in half, `size * n` over 64 bits, a stream past its end, all seven readers and
    a value cut short;
  - `SDL_LoadFile` from the middle of a stream; the memory functions' zero sizes; freeing one's block with another;
    a `SDL_LoadFile` and a `SDL_LoadWAV_RW` over 16 MiB, each stopping in a child process;
  - BMP: each bit count, header sizes 12, 40, 56 and 108, top-down, odd widths, an offset inside a stream, colours 0 and over 256, alpha
    all 0 and not, each way to NULL (file cut at every byte of a small one: NULL or the right picture, never a stop), each stop;
  - structs of both new formats byte by byte, the palette freed with its surface, 5,000 loads and frees in bounded heap;
  - BGR24 and INDEX8 in every surface call, `SDL_CreateTexture` and `SDL_CreateRGBSurfaceWithFormat` still refusing both; the ways a program may change the struct; `SDL_GetRGB(A)` for six formats;
  - conversions: each source format to each of the four, with and without a key, an alpha mod;
  - WAV: each format, 24 bits at both ends, the extensible header, odd chunks, unknown chunks, wrong and zero lengths, cut at every
    byte (never a stop), `spec` byte by byte, the final position, each stop in a child process.
- [ ] `tests/host/romfs_test.c` checks `romfs.h` on real files in a temporary folder: empty, 1 byte, over one read's size, missing, a folder,
      a file used as a folder, a file over the limit (sparse, or the limit lowered by a define).
- [ ] `sdl_files_test` also passes in the big-endian lane, with the same expected file.
- [ ] Every existing expected output is unchanged.

## Plan review triage
Round 1 (`00-plan-review.md`, PLAN_CHANGES: 3 majors, 14 minors, 6 nits). All accepted and folded in above: a full heap stops
(M1), newlib's mode letters (M2), libnx's path rules (M3); exact rules for keys, indexes, palette alpha, block size 0, bare `WAVE`
files, the RIFF end, the order of checks, unmounting and format pointers (m1 to m9); the lanes' root, `PKGFILES`, a root without
`argv[0]`, `checks.sh` (m10 to m13); deviations named and docs to correct (m14, nits).

## Files in scope
- `translator/recomp.py` (the two lists only), `translator/runtime/sdl.c`, `nx.c`, `guest.h`; `libc.c` only if a helper must be shared.
- `tests/switch/sdlfiles/`, `tests/switch-host/xlat_sdlfiles/`, `tests/switch-ps3-emulator/sdlfiles_frames/`,
  `tests/host/` and `tests/big-endian/` `sdl_files_test.c`, `tests/host/romfs_test.c`, each with its `.expected`.
- `apps/sdlrender/`, `docs/translator.md`, `docs/sdlrender.md`; `.gitignore` if a build in place leaves `romfs/`.
- At close, the main session: `.pipeline/backlog.md`, the summary, `docs/plan.md`.

## Steps
1. Lists, hook, romfs, streams and memory, with the unit test growing alongside.
2. The two formats through every surface call; conversion; BMP. 036's test must stay green.
3. WAV.
4. The program, its files, its two lane tests; the app's sixth program and its package.
5. Docs, also correcting what 034 and 036 say that is no longer true (four formats, `pitch` is `w * 4`, `palette` 0, only audio
   calls fail, files come later, "Not supported"), then `checks.sh` once.

## Edge cases
- Byte order: files and guest memory are little-endian bytes; read both byte by byte, never as host integers.
- Sizes from files are untrusted: every product in 64 bits, checked before allocating. A picture side over 16384 stops, as 036.
- A picture that fits no heap block stops, as 036's surfaces do; so does a sound (the message gives the bytes). `SDL_malloc` and its like give
  NULL, as 023's do.
- `freesrc` and a stop: nothing to undo. `src` in guest memory may overlap nothing the runtime writes before it has read it.

## Lanes and checks
`checks.sh` runs once in the lanes container and must end with "ALL CHECKS PASSED": files; unchanged outputs and
`regenerate.sh`; the program's library calls; the host, switch-host and big-endian lanes; RPCS3 headless for all six
SDL programs; the normal package and the files in it; personal-data and scope scans.

## Checks for the owner
Optional: install `sdlfiles.pkg` in RPCS3 or on a PS3. The pictures show and one sound plays: the package's own `romfs`
folder was found (the TTY names the folder used). Agents can only test the folder next to a `.self`.
