---
status: awaiting-owner
round: 1
---
# Implementation report

The RSX now scales a small picture to the screen for translated SDL games, and no frame's pixels are converted by the PPU any more. The
pictures are the same, by every test there is. Everything automatic passes. **Nothing the RSX draws was seen**: the colours, the
scaling and the two buffers in turn are the owner's check.

Two agents worked on this ticket. The first one was stopped partway; the second kept its code, finished the rest and ran everything.

## Done (map to acceptance criteria)
- [x] **Existing expected outputs** are unchanged; `checks.sh` compares them all with the base.
- [x] **`picture_test`**, on x86-64 and big-endian with the same expected file. Two forked children play the same seeded calls, one with
      noting off; the hash and the virtual clock of each presented frame are equal. Of 344 frames, 120 came through the picture hook, 79 had a
      picture drawn late and 143 never had one noted. It takes about 2 s on x86-64 and 10 s in QEMU, alone.
- [x] **By hand** in the same test: every cell of the state table, with drawing into a texture in each state; factors 1, 2, 16, 17, unequal and
      not whole; each edge of the screen and one pixel over it; views, formats and mods; and what the program changes after the
      copy. Each frame is compared, all 1280x720 pixels with alpha, with a picture the test draws itself, and must come through the
      right hook.
- [x] **Planted faults**: the table below. All were found.
- [x] **`picture.h`** on both CPUs: background word, pitch, corners, and the remap word through a small model with the header's own example.
      `docs/breakout.md` says that only a screen confirms the remap.
- [x] **`tests/switch/sdlcolours`** runs in `xlat_sdlcolours` (all in software) and `sdlcolours_frames` (220 of 400 frames through the hook) with
      one expected file.
- [x] **Starfall**: `starfall_frames` fails unless all 780 frames took the hook. The three packages build.
- [x] **Before and after**: below, and in `docs/starfall.md` and `docs/assessment.md`, "After 042" in both.
- [x] **Docs**: `docs/translator.md`, `docs/sdlrender.md`, `docs/starfall.md`, `docs/breakout.md`, `docs/assessment.md`.

### Planted faults
On scratch copies, one at a time. The first seven groups are the plan's.

| Fault | Found by |
|---|---|
| no late drawing before a fill; before a copy; before `SDL_RenderCopyEx` | `picture_test`: by hand and random |
| the live colour in place of the kept one | `picture_test`: by hand and random |
| the live view in place of the kept one | `picture_test`: by hand and random |
| the late drawing into the current target | `picture_test`: by hand and random |
| the picture not dropped at a clear | `picture_test`: by hand and random |
| the X format's alpha | `picture_test`: by hand only (both children have the fault) |
| a second present that shows the old buffer | `picture_test`: by hand and random |
| red and blue swapped in the background word | `picture_test`: the unit check |
| factor 17 allowed; the box not compared with the clipped one | `picture_test`: by hand and random |
| a copy noted without a clear; a clear noted with a texture as the target | `picture_test`: by hand and random |
| part of a texture noted | `picture_test`: by hand only |
| a present with a picture does not move the clock | `picture_test`: random only |
| the identity remap | `picture_test` and `nx_framebuffer_test` |
| the pitch not rounded up; width and height swapped in the quad | `picture_test` |
| the row copy writes the padding | `nx_framebuffer_test` |
| the hook left out of the app | `sdlcolours_frames`: the hashes stay equal, and the error line `the RSX scaled 0 frames, not 220` fails the test |

### Before and after
Counts are exact. Instructions are read in `ppu-objdump`'s output. The estimates use 040's and 027's assumptions; no PS3 was timed.

| | Before | After |
|---|---|---|
| **Part A**, a full 1280x720 frame: PPU instructions a pixel | 4.75 | 1.4 (`memcpy`: 11 for 8 pixels) |
| pixels and bytes sent to the RSX | 921,600 and 3,686,400 | the same |
| estimate, low, middle, high | 2, 4, 9 ms | 1, 2, 5 ms |
| **Part B**, a Starfall frame: screen pixels the PPU clears and copies | 921,600 and 691,200 | 0 and 0 |
| pixels noted | 0 | 19,200, 1.4 instructions a pixel |
| pixels and bytes sent to the RSX | 921,600 and 3,686,400 | 19,200 and 76,800 |
| **Both**, estimate for a boss frame, low, middle, high | 5, 10, 19 ms | 1, 2, 3 ms |
| **Starfall in headless RPCS3**, 240 s, emulator time: mean work a frame | 8.8 ms | 1.8 ms |
| frames over 16.7 ms | 322 of 6,000 (5.4%) | 20 of 10,800 (0.2%) |

- For Starfall, Part A adds almost nothing to Part B: without it, converting 19,200 pixels would cost under 0.1 ms.
- Which of conversion and copying dominates 027's 2, 4 and 9 ms is **unknown**. If it is the copying, Part A gains little.
- Both RPCS3 runs were on the title screen, without sound, in the lanes container on the owner's Mac. One run each. The null renderer
  draws nothing, so the RSX's own time for the scaling is not in them.
- The first agent's "before" run had ended after 70 s without a single time line (its script hid that), so it was run again for 240 s.

## Deviations from plan (and why)
- `picture.c` also holds the row copy (`picture_copy`) and the picture in plain C (`picture_compose`), so that both are tested on the host.
  `apps/breakout` builds that file by name, as `apps/sdlrender` builds `frame.c`.
- Breakout's profiling line keeps the word `convert`, though it now times only the copy: the owner's instructions name it.
- `picture_test` runs the random part first, so that the children start from a new renderer.
- Breakout's timing mode (`xlat_breakout_count` with `BREAKOUT_TIMING=1`), which no lane runs, was built and run by hand: it times the
  copy now, median 0.36 to 0.40 ms a frame on the emulated x86-64.
- `checks.sh` runs `xlat_cthreads`, `xlat_cthreads_lse` and `saves_disk` of the `ps3-emulator` lane. No test there uses `frame.c`.

## Lanes run
In the lanes container with 5 processors, all by `PRIVATE_WORDS=<word list> bash .pipeline/042-faster-drawing/checks.sh`, on the final code:
`ALL CHECKS PASSED`. After it only the text of this report changed.
- host: `bash tools/host-lane.sh` - 53 passed, 0 failed
- switch-host: `HOST_TIMEOUT=60 HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 13 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` - 38 passed, 0 failed
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` with `xlat_cthreads`, `xlat_cthreads_lse` and `saves_disk` - 3 passed, 0 failed
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`, its 11 tests in three groups -
  3, 3 and 5 passed, 0 failed

Earlier runs of the whole script stopped on mistakes in the script itself, not in the code: a path pattern, a `cd` that leaked into the next
lane, and an email check that also read vendored files this ticket does not touch (now 041's rule again).

## After the review
The two accepted fixes of `04-triage.md`, in tests and docs only. No runtime or app code changed, so the owner's packages are still good.
- **A height that is not a whole multiple**: `picture_test` has the case "2 and 2.5" (8x6 copied to 16x15), and both expected files
  gained its line. With `h % t->h ||` taken out of `sdl_note_copy` on a scratch copy, `picture_test` fails on x86-64 and on big-endian:
  the case comes through the picture hook, and the check that every picture follows `guest.h` fails too.
- **What the hook costs other programs** is now in `docs/translator.md`, "The picture hook (042)".

The whole `checks.sh` on the final files: `ALL CHECKS PASSED` in the second of two runs. host 53, switch-host 13, big-endian 38,
ps3-emulator 3 and switch-ps3-emulator 11 (3, 3 and 5) passed, 0 failed. After it only the text of this report changed.

**The first of the two runs failed**, on the same files: host 52 passed, 1 failed. `xlat_cthreads_lse` printed `recursive 27` in place of
`recursive 28`. This is an old mistake in that test (ticket 031), not in 042 or the runtime:
- `recurse` in `tests/translator/libsrc/cthreads.c:177` does `rec_count++` under the mutex it is given, and the threads give it two
  different ones. Two threads can then add at the same moment, and one count is lost.
- It also happens on the base code without 042: `xlat_cthreads`, the same source, printed 27 in 2 of 219 runs. In 221 runs with 042 and
  in 428 runs of `xlat_cthreads_lse` it did not come up.

It can fail any later run of the lanes by chance. The fix is an atomic add there, with the generated files made again. That is outside
042's scope, so it was not done.

## Known gaps / doubts
- **No screen was looked at.** The lanes show the noting, the late drawing, the hashes and `picture.h`. They do not show the remap, the
  sampling, the pitch, the vertices or the two buffers in turn. The remap word comes from a header's comment.
- Even right colours in RPCS3 do not prove a real PS3's. Nothing ran on a PS3, and speed there is only estimated.
- On a video mode that is not 1280x720 the picture's edges can fall between pixels. The RSX then picks the nearest texel, as it did for whole
  frames before. Not tested.
- A game that clears, copies one scaled picture and then draws more on top gets one extra copy of that picture, at most 0.9 MB a frame,
  and no gain from Part B.
- A texture in main memory that the RSX reads by itself could save the PPU's copy of whole frames. Not tried; later work.
- The scripts that made the numbers and the faults are in the session's scratch folder, not in the repo.
- `docs/plan.md` has no row for 042 yet, and 029 has to be marked as done there: the main session does it at close.

## Owner's checklist and results
1. In RPCS3, install `sdlcolours.pkg` ("SDL2 colour test"). A grey panel with five squares, one below the other, moves over a coloured
   background. Beside each square is its name in white:

   | Name | Square |
   |---|---|
   | RED | pure red |
   | GREEN | pure bright green |
   | BLUE | pure blue |
   | WHITE | white |
   | BLACK | black |

   The background starts amber (orange-yellow), turns slowly to raspberry (dark pink-red) and back. It is never blue or green. The two ways
   of drawing take turns every 3 seconds:
   - **no white square in the bottom left corner**: the RSX scales the picture (the first 3 seconds);
   - **a small white square in the bottom left corner**: the software renderer draws the whole frame.

   When the white square comes or goes, nothing else may change: no colour, no jump, no letter one pixel wider or narrower. The panel
   moves smoothly, without tearing or a flash of an older place. If a colour is wrong only without the white square, say so: that tells
   which part is at fault. If all colours are wrong in both, it is the remap. Close it from the XMB.
   Result:
   Log or screenshot:
2. `starfall.pkg` ("Starfall"): the picture looks as before, with a black bar on each side, and is smooth, also when the screen shakes.
   Play a few games; the time lines are read from the log afterwards.
   Result:
   Log or screenshot:
3. `breakout.pkg` ("Switch Breakout"): the colours look as before.
   Result:
   Log or screenshot:
