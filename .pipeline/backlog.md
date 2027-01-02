# Backlog

Findings deferred at ticket close, and questions for later tickets. Add the ticket id to each entry.

## Deferred findings
- 002: harden `tools/ps3dev-setup.sh` before a fresh image needs it. Map `libcrypto.so.3`, `libelf.so.1` and
  `libncursesw.so.6` to packages, or scan only the tools the recipe uses, and make an unmapped soname a stop only
  for those. Do not let `find` under `pipefail` abort silently when an SDK folder is missing. Test the `apt-get`
  branch once with a fake `ldd` and `apt-get`. Nits: `tar --no-same-owner`, a dangling symlink at the install path,
  a stage folder left after `kill -9`, and spaces or colons in paths (unsupported; say so).
- 002: `docs/third-party.md`'s SDK row leaves out the bundled `portlibs`, each with its own licence (mbedtls is
  Apache-2.0 or GPL-2.0-or-later). Fix before a ticket links a portlib.
- 004: `docs/cross-toolchains.md` should say that the big-endian lane compares stderr too.
- 004: `long double` is 16 bytes in the lane but 8 on the PS3. The lane only documents "avoid it"; make it fail a
  test that uses it, or build with `-mlong-double-64`, before lane tests do floating point (022).
- 001: `.gitignore` ignores `*.elf` and `*.nro`, which would also hide built test fixtures. Add an exception for
  the fixtures folder when 020 adds the first one.

## From 011
- A Mac recipe in the repo: the Dockerfile and volume setup that run the agent lanes on the owner's Mac (x86-64
  Ubuntu 24.04 under OrbStack, SDK host tools wrapped with `qemu-x86_64 -cpu max`), and a way to read a frame back
  from RPCS3 (its "Write Color Buffers" setting plus a TTY pixel dump) so agents can check pictures without a screen.

## From 012
- `apps/sprites/source/scene.c` and `tools/sprites-reference.py` both describe the scene; generate both from one
  description (014's asset converter is a natural place) or compare them in a check.
- `tools/sprites-reference.py check` samples block centres, so a picture shifted by one pixel passes; add samples
  next to sprite and glyph edges when a ticket needs exact placement.
- The owner's Mac lanes image now also installs the cross compilers (`tools/cross-setup.sh`'s packages); include that
  in the Mac recipe item from 011.
- Real-PS3 check for Sprites and Text (`docs/sprites-and-text.md`, item 7) once HEN is answered.
- RPCS3 on the owner's Mac ran Sprites and Text at about 40 frames per second (25 ms a frame) with 50 us of CPU
  work; look at where the time goes when a ticket needs 60 fps there.

## From 014
- `tools/assetc.py`: PNG unfiltering is a per-byte Python loop (about 28 s for 4096x4096 RGBA); speed it up when real art arrives.
- `engine/src/asset.c`: reject a NaN, infinite or inverted bounding box. It changes nearly every package, and today nothing but `pack.c`, which checks it
  again, reads one: take it up with the first program that does (055).

## From 015
- `apps/basics3d`: the aspect is frame width / height, so the 960x1080 mode and 480/576 on a 16:9 TV look stretched;
  take display aspect from the video module when 016 adds viewports.
- `tools/basics3d-reference.py`: an unlit pyramid face is within the tolerance of the background; `make` should
  assert every sampled face differs from the background by more than the tolerance when the scene changes.
- Real-PS3 check of 3D Basics waits for HEN.

## From 020
- `write` error numbers (closed stdout, zero-length write) simplified; match Linux when 023 brings the C library.
- The generated test C is large (about 2.2 MB) because the print macros expand inline; 021's calls let them shrink.
- Words the decoder rejects are never compared with QEMU; FEAT_CSSC and FEAT_FlagM encodings are unsupported.

## From 021
- A one-entry dispatch cache is not tried yet; the cost of dispatch is under "From 028". The cost of the FP and vector helpers on a Cell is not measured.
- `checks.sh`'s jump-table check finds a `br` anywhere in `cswitch`; check the interpreter function itself.

## From 022
- Wider vector coverage (16- and 64-bit integer and double vectors, widening and narrowing, `LD1`-style structure
  loads) when a test or game program needs it; each new entry gets its own test as in 022.
- The vector list was measured with GCC 13.3; another GCC version may vectorise `cvec` differently.

## From 023
- glibc programs that call `putchar` at `-O2` stop at a missing `putc`; only libnx programs have it (041).
- `qsort` takes its buffer from the guest heap even for small sorts (glibc uses a stack buffer under 1 KB).
- `printf("%*d", INT_MIN, 1)` writes 2 GiB of spaces; glibc fails with `EOVERFLOW`.
- The PS3's newlib `printf` digits for `%f`, `%e` and `%g` were not compared with glibc's; check in 025.

## From 016
- RPCS3's keyboard pad sometimes misses key taps shorter than a frame (held presses always register); if later
  checks drive the D-pad by keyboard, hold each key about 0.3 s.
- The real-PS3 30 fps check with 4 viewports (68 draws and two program switches per frame) waits for HEN.

## From 005
- Two of 005's checks (file owner, no pull of an unknown digest) cannot fail under OrbStack; the script's `--user`
  and `--pull=never` are grepped instead.

## From 024
- Overlapping RELR locations are not refused (unaligned ones are).
- The generated C differs between build folders in two `guest_bytes` lines (the build-id note); harmless while it is
  never committed, but 025 should not depend on those bytes.

## From 025
- `apps/nxhello`: the first 600-frame average includes start-up; skip the first window or reset at the first frame.
- `tools/nxhello-reference.py check` would pass a picture shifted by one virtual pixel (as 012's), and is only
  approximate at video modes other than 720p.
- Real PS3 check of Switch Hello waits for the HEN question.

## From 013
- Four-controller check of Input and Sound (each panel reacts only to its own pad, `input: pads <n>` as pads come
  and go): the owner has no controllers yet; do it with 017, which needs four players.
- Stalls (shader compiling, switching desktops) drop logic ticks (`dropped` 110 in a 14-minute run) and can cause
  sound underruns at start-up; the drop is by design (more than 5 steps behind), but count how often it happens in 017.
- Sound latency is about 75 ms (lead of 14 blocks of 256 samples at 48 kHz); lower it if the kart racer feels late.

## From 017
- Owner's checks still open: a 4-player race with four controllers (also 013's four-pad check), and a 4-player race
  on a real PS3 (HEN): 30 fps, laps right, no kart stuck.
- `dropped` reached 230 in the first minute of a 1-view race (start-up and shader compiling), during the countdown;
  consider resetting the fixed step when the countdown starts.
- Driving numbers were tuned for the autopilot; tune them with the owner's play. The hairpin is wide because segments
  that share no point must stay more than 16 units apart.
- One view takes 23 to 25 ms a frame in RPCS3 on the Mac and four views 19 to 29 ms; measure on a real PS3.

## From 018
- A pad that disconnects on the driver select before confirming blocks the race start until it reconnects; drop it
  or count it as ready.
- A pack that fails partway through its RSX upload keeps the RSX memory it took; return it.
- Pack normals and UVs are not checked for NaN or zero length (shading only).
- Owner's checks still open: the select screen and a race with the example pack on a real PS3 (HEN), and whether the
  XMB shows a pack under Game Data Utility; a 4-player select.

## From 019
- The owner's eye on the drivers: Bolt's key bow can read like goggles from straight behind; Basalt's crystals are dark
  from behind (the light comes from the front); Vera's pennant counts towards her antenna's visible pixels.
- `engine/ps3/video.c` now flushes before `gcmSetFlip`; confirm on a real PS3 (HEN) with a 4-player race.
- RPCS3 on the Mac sometimes stalls or crashes at boot when relaunched seconds after closing; wait about 10 s.
- Owner's checks still open: four players with the new drivers; a real PS3.

## From 027
- Owner's check: run `breakout-profile.pkg` (BREAKOUT_PROFILE=1) on a real PS3 and send the profile lines; the USB
  file route (`/dev_usb000/breakout-profile.txt`) has never run on any target. The verdict flips to "go, conditional"
  if C + G/4.0 > 33,300 us.
- 028 must measure whether memory writes, not instructions, cap the 4.0x (3.7 MB frame vs 512 KB L2), and re-measure
  the per-label counts (the 027 experiment lives only in the report's description).
- The `--count` run of `xlat_breakout_count` takes about 5 s against the lane's 10 s timeout on the owner's Mac.
- Rounding in `docs/assessment.md`: 47.96 M (not 47.8 M) and 98.7% (not 98.6%); no range changes.

## From 028
- Dispatch cost rose from about 22 to about 63 PPU instructions per chunk entry and exit (locals loaded and written
  back); measure a call-heavy program (031, SDL2 tickets) and consider loading only the locals a chunk uses, or
  larger chunks.
- Entry analysis misses code pointers in `LDR (literal)` pools in `.text` (stops loudly); add the rule when a program
  needs it.
- `xlat_entry`'s "symbol" case does not discriminate (function symbols already start chunks).
- Owner's check: `breakout-profile.pkg` rebuilt after 028, on a real PS3: compare G + C with 33,300 us.
- 027's memory-write risk (3.7 MB frame vs 512 KB L2) is still unmeasured; it needs a PS3.

## From 030
- `simd2.S`'s `umov xzr` case cannot fail (it prints a register UMOV never writes); make it observable.
- `tests/translator/fpgen.py` does not generate the four 030 forms.
- Only the element sizes Breakout uses are supported (INS `.S`, UMOV `.D`, ZIP1 `.4S`, LD1 `.S` lane without
  writeback); other sizes and post-index LD1 stay unsupported until a program needs them.

## From 031
- libnx's thread calls (`threadCreate`, `svc*`, `__aarch64_read_tp`/TLS) for SDL2; `TPIDR_EL0` is refused for
  `--nx-map` programs until then.
- No test proves the loop barrier is needed (GCC 13 at -O2 did not hoist the test's spin load); no test covers
  `pthread_exit` inside a `pthread_once` routine.
- `pthread_exit` from a `qsort` comparator leaks qsort's temporary heap block.
- Limits documented: exclusive-monitor ABA; host objects keyed by guest address go stale if memory is reused without
  `destroy`; error-checking mutexes and `pthread_exit` from main stop the program; `pthread_cond_timedwait` absent.

## From 033
- Owner, when a PS3 is at hand: install the store-buffering package. It is built by `make pkg CTHREADS_SB_REPORT=1`
  in a copy of `tests/ps3-emulator/xlat_cthreads`, with `tests/translator/sb-build.sh`. Read
  `/dev_hdd0/tmp/xlat_cthreads.txt`; the forbidden-outcome count must be 0. A non-zero count means seq_cst is not
  enough on Cell.
- PS3 limits (documented): rebinding a condition variable while woken waiters still count stops the program, although
  POSIX allows it. The 32-entry pending mutex list fills if a program destroys mutexes and never destroys or reuses
  their condition variables.
- Threads on the PS3 are untested beyond the two lane programs: no frame-based or long-running threaded program yet.

## From 032
- Keep FP values in FPRs (host `float`/`double` locals) across guest instructions. On the PPU each inline FP
  instruction still moves its values through memory 1 to 3 times (load-hit-store stalls on a real Cell, which QEMU
  does not count). The owner decides whether to make this a ticket, ideally after a PS3 timing run.
- Inline forms for FNMUL, FMADD and its family, and FCCMP. GNU C mode games contract `a*b+c` into FMADD.
- `tools/fpcost.sh:82`: a failed start-up count does not stop the script. The count is informational only.

## From 034
- Library data in the generated C: the translator copies the ELF's whole data segments, so SDL2's, Mesa's and
  libstdc++'s tables end up in the generated C and the package (3 MB of C for `sdlrender`). Drop data that the
  program's own code never references.
- `sdl_wrappers_test`: put garbage in the upper bits of the `UpdateTexture` pitch, the `FillRects` count and the
  `CreateTexture` width and height.

## From 035
- `SDL_RenderDrawRect(NULL)` at a scale of 0.5 or less can lose its right or bottom side, as thin rects do there.
- Run the normal `sdlview` package once in RPCS3.

## From 036
- Blit speed: a 1280x720 `BLEND` blit takes about 9.3 ms and a `NONE` one 5.2 ms on x86-64 in the container on the
  owner's Mac. Skip mods of 255, copy opaque rows, avoid the divisions. `RenderCopy` shares the formula. Measure on a PS3.
- Build `tests/switch/sdlsurface` without `-fno-tree-vectorize`: 051 added the `ADD` and `SHL` forms (`2S`) it needs. 7 Makefiles in `tests/switch` still say in a
  comment that they are missing.
- SDL calls from two threads are not locked against each other.
- Test the reuse of renderer handles past 1,024 destroys. Run the normal `sdlsurface` package once in RPCS3.

## From 037
- Run the normal `sdlinput` package with a real pad, in RPCS3 or on a PS3: the pad, clock and delay hooks have only been
  compiled and linked. Also see whether a button held while the PS button menu opens stays held.
- Window events (shown, focus gained), which SDL queues at `SDL_CreateWindow`: a program that waits for one waits forever.
- `SDL_AddTimer`, rumble, `SDL_JoystickGetHat`, controller mappings and GUIDs, `SDL_PeepEvents` and event filters, when a
  game needs them.

## From 038
- Listen to `sdlaudio.pkg` in RPCS3 with the firmware, or on a PS3: three tones in turn, no crackle, and `audio closed after
  0 gaps` three times on the TTY. The real port has only been compiled, linked and tested with a simulated reader.
- A second host thread that feeds the port, so that a stall is silent instead of repeating the last 85 ms (D25).
- `SDL_Delay` with a device open lasts longer than asked by the time its services take. Measure on a PS3; take it off then.
- Measure mixing, conversion and the services in `SDL_GetTicks` loops on a PS3.
- `SDL_AudioCVT`, `SDL_AudioStream`, more than 2 channels, `SDL_GetAudioDeviceSpec` and `SDL_mixer`, when a game needs them.

## From 039
- Install `sdlfiles.pkg` in RPCS3 with the firmware, or on a PS3: the pictures show, one sound plays, and the TTY names the
  package's own `romfs` folder. Agents have only tested the folder next to a `.self`.
- `SDL_image` and PNG; RLE and 16-bit BMP; ADPCM WAV; `SDL_AudioCVT`; streams a program builds with `SDL_AllocRW`.
- `translator/runtime/sdl.c` grew by over 1,000 lines; move files and images to a file of their own.

## From 040
- Played by the owner in RPCS3 with a keyboard, 2026-12-23: passed (040's summary has the times). Still open: a real controller, the
  boss, and a real PS3.
- `recomp.py`: say so when a program reads library tables that the translation zeroes (only newlib's `_ctype_` is kept).
- `xlat_starfall_boss/generate.sh` can pass the lane's 120 s limit when other compilers use the same processors.
- Integer-to-float conversions are tested only in round to nearest: the translator supports only the default FPCR.

## From 041
- The owner's check of the saved high score passed in RPCS3, 2026-12-23.
- Not supported yet, and translation stops with the name: `mkdir`, `stat`, `rename`, `opendir`, `fscanf`, `ungetc`, `errno` and others
  (`docs/translator.md`, "Files (041)").
- A save cut off between its two renames, then a save into a folder of the same name, hides the old file (`saves_folders` in
  `apps/sdlrender/source/saves.h`).
- The PS3's save-data utility, with an icon in the XMB.
- `xlat_starfall_boss` takes 4.5 s of the lane's 10; when lanes run side by side, set `HOST_TIMEOUT=60`.

## From 042
- The owner's three checks in RPCS3 passed, 2026-12-24. Still open: a real PS3.
- No test fails when the renderer does not free the picture's memory (`translator/runtime/sdl.c`).
- The code around the RSX (pitch argument, vertices, textures in turn) has no automatic check: headless RPCS3 draws nothing.
- A texture in main memory that the RSX reads by itself could save the PPU's copy of whole frames.

## From 043
- `xlat_cthreads` and `xlat_cthreads_lse` take over a minute in RPCS3, so the ps3-emulator lane needs `PS3_TIMEOUT=300`; its default is 60 s. `tools/checks.sh` sets it.

## From 044
- The owner's checks in RPCS3 are open: Starfall, the kart racer, Hello PS3 and Sprites (044's summary says what to look for), then a real PS3.
- Read a file at its real size. The block doubles while it is read, so from 32 MiB on nearly all the memory is in use, and a file of 64 MiB does not load.
- The limit of 512 waiting blocks: a game that frees and takes again more small blocks than that pays about 1,000 instructions a pair in place of 264.
- `realloc` never grows into the free block before it.

## From 045
- The owner's check is open: Starfall 01.01 over 01.00 in RPCS3 (045's summary).
- `tests/switch-host/xlat_breakout/generate.sh` copies all of `third_party/switch-breakout`, also an old `build/`. Remove it after the copy.
- `tests/tools/package_test.sh` takes about 8 minutes of processor time, and the tools' tests are the slowest job of a complete run.
- `tools/package.sh` started in a container from the main checkout does not notice that the other worktrees are missing.

## From 046
- `--again`, a run of only the failed jobs: it can hide a chance failure, so only a whole green run may count.
- A compile cache between runs is the largest saving of time left, but a wrong hit lets a lane pass.
- `tools/checks.sh` does not see a file that git ignores but a build needs, nor `git update-index --assume-unchanged`. It does not report a file in
  `tests/tools` that is neither `run.sh` nor `*_test.sh`. In `ticket_after`, a command that fails needs `|| bad`.
- The cases of `tools/lanes-container.sh` are run by hand; "older than 90 minutes" was tried only with a stand-in for docker.

## From 047
- The owner's checks 3 to 7 are open (047's summary). 058 changed the level table after the first race; a modelled beginner with many slips is still last on easy in 9 of 10 races.
- No lane compiles the select and the main loop of the normal build (`apps/kart/source/main.c`). The reviews of 047 and 058 ran them natively with simulated pads; a test of that kind could stay.
  Of eight faults that 058's review planted there, six still pass every check.
- A sign turned round where the rivals' line is read (`line_at` in `bot.c`) fails only by the recorded output.
- A stick that trembles exactly at the edge of the centre can still press more than once in the select.

## From 048
- The owner's checks are open (048's summary): the stretch, the filter and the black bars, which no lane sees.
- Speed at 1920x1080 on a real PS3 is not known. How a Switch shows a 4:3 window was read in libnx's source, never seen.
- `ports/starfall/starfall.patch`: a comment says that 1280x720 is the only size the runtime takes. Correct it when the patch is next edited.
- 050, pad buttons as keys, is planned and parked: the plan and a working prototype are on the branch `JoelBorrero/050-pad-keys`. Of the five games in
  the probe only Biniax-2 needs the table as it is. Take it up with the first port that does.

## From 049
- The owner's checks are open (049's summary): the pictures, the colours, the feel of COPPER QUARRY, the frame time.
- The race ends 60 s after the first finisher. On the longer lap that cuts off a modelled beginner with many slips in 29 of 60 races on hard
  (HAYFIELD: 12), and before 058 in 20 on normal. On easy nearly nobody is cut off.
- If `main.c` drew HAYFIELD while the race runs on COPPER QUARRY, no lane would see it.

## From 051
- **Before a package with translated maths code is shared with others:** newlib's notices (`COPYING.NEWLIB`) must go with it. The text is not on this machine.
- A program built with `-flto` translates and prints empty lines, without a message. It did so before 051 too.
- `sscanf`, `vsnprintf`, `time`, `setvbuf` and other small C calls: each with the port that needs it. `cos`, `tan`, `sincos` and `ldexp` need 5 more vector forms.
- The first port that calls `tanhf` or `expf` for each sound sample must measure its sound code.
- `fopen` with `x` on a file that exists sets no `errno`.
- A real PS3's bits with subnormal numbers are assumed, not measured. `maths_frames` as a package would show them.

## From 052
- The owner's checks are open (052's summary). Check 5 is the only test of the audio thread with a real port.
- No lane compiles the select, the pause and the lock of the normal build in `main.c`; the ticket's checks compared their text.
- At 720x480 with 3 or 4 views, lines of the select lie over each other. It was so before; the docs ask for 720p.

## From 054
- The owner's checks are open (054's summary): the picture on an RSX, shimmer, and the frame time.
- `docs/kart.md`, "A third track": the vertices for the objects are about 90 % used, and the far plane limits the size of the world.
- What only a picture shows has no test: colours, sizes, the direction of landmarks, the palette and the depth test in `main.c`.

## From 053
- The owner's checks are open (053's summary). They decide the strength of the computer players and the volume of the effects.
- `ports/starfall`'s `generate.sh`: with an output folder inside a Git repo `git apply` changes nothing and says nothing; 053's stops with a message.
- No test: another pad gets a pulled-out place first, a pad pulled out on the winner's screen, old textures not freed at a stage change, the attack downwards one row off.
- The speed reserve in `translator/runtime/sdl.c` (rows copied whole, clear pixels skipped): its own ticket, after the owner's time lines from a PS3.
- The Pillow stand-in was never compared with real Pillow.

## From 055
- The switch-ps3-emulator lane tests nothing of `tools/rpcs3-run.sh` that the ps3-emulator lane does not: one of its tests is enough for a ticket that changes only that script.
- No real screenshot with 3 viewports exists, so the grey quadrant was checked only on made pictures.

## From 056
- The owner's checks are open (056's summary).
- `xlat_capture` and `xlat_capture_match` translate and compile the same program. One build for both saves at most 37 s of a run with all lanes.
- A console whose disk needs over 45 ms for a file could have a gap in the music at a stage change. The mixer's limit has no test.
- The names P4 to P8 are in no checked picture.
- Four people cannot choose P1 and P4 against P2 and P3 in TEAMS; they must join in another order. Take it up if the owner misses it.

## From 057
- Put a package that takes long, such as `capture`, first in `PACKAGES` of a ticket's `checks.sh`: it saved 76 s in a simulation of 057's run. The template could say so.
- `starfall_frames` beside two packages built with `-j3` was not measured: look at its time in the next ticket that runs the lane switch-ps3-emulator.
- A setting like `PS3_TESTS` for that lane, for tickets that need only one of its tests.
- No run with the tools' tests ends before `package_test.sh`, 620 s beside other jobs.

## From 058
- The owner's checks are open (058's summary). They decide whether the easy table stays; another table may need new limits in the two levels tests.
- The log of the owner's test shows 17 to 20 ms a picture for most of a race in RPCS3, on a loaded Mac that shared its screen. Measure on an idle one before anything is changed.

## From 059
- The owner's checks are open (059's summary). They decide the table of EASY and NORMAL, one line each in `bot.c`'s patch.
- An even match can last 20 minutes and more. If the owner finds it long: fewer rounds for a win, which changes upstream's rules.
- Two computers can block each other for minutes (1 of about 500 matches, on every level); a remedy changes upstream's code.
- No test has two computers on one side on EASY or NORMAL; `xlat_capture_match` has them on HARD.
- `capture_frames` alone takes 52 to 59 s of the lane's own 60 s on 2 processors. The complete run gives it 300 s.
- The sound's log line could say at which picture a gap came; the owner's log of 01.02 has one.

## From 060
- Next for the game: two or three more tunes in `score.h`'s form. The owner kept the tune, the beat and EASY of 01.01.
- `ports/libdragon/`: controllers, sound and files move there when a second game of the collection needs them (Mallard, Land Grab, DamN64).

## From 061
- The owner played 01.02: it is clear who leads and who won, and 3 rounds are right. Open (061's summary): the marks from the sofa, the wait between rounds, the fade by ear, two controllers in the other order.
- `hydra_frames` takes 186 to 272 s of its 300. Its script should not grow; a new case goes into `hydra_match`.
- Two controllers that come back in the other order may get each other's number on the PS3, and then each other's head. Check 4 looks at it.

## From 062
- The owner's checks 4 to 9 are open (062's summary), nearly all on a real PS3.
- Four views are close to the limit: 16.1 ms for the slowest picture, by estimate. Measure on a PS3 before anything is added to a race.
- The records' file is written when a player finishes, while others still drive. If check 5 shows a jerk, write it at the result.
- NORMAL's average player wins 69 %, and the test's target ends at 70 %: a small change of the rules can move it over.
- With four views two names can lie over each other. Check 6 looks at it.

## From 063
- The owner's checks are open (063's summary). Nothing new starts until the owner says so (2027-01-01).
- `hydra_frames` once had its whole output and had not ended at 300 s (063's first complete run). The cause is unknown: a last line in the final seconds, or a rare hang at the end. It ended in the 11 runs since. If it happens again, the time of its last line decides, so log that time beside the run.
- Such a job also keeps the script from giving second tries to the others.
- For the game, after the owner's play: a slapped duck is knocked back, snowmen that hop or throw, a golden one in the last ten seconds, a second park, another tune.
- Hydra and Mallard could share one copy of `sound.c`, `text.c`, `pads.c` and `match.c`.

## From 064
- `tools/rpcs3-run.sh`: one of 423 runs in a loop ended only at its limit of 2000 s after a TERM right after the start. The cause is unknown, and about 2,600 more runs did not show it.
- `tools/lanes-container.sh`: a signal right after the start can find the copy of bash that starts the container, which then runs `clean` and can remove the run's folder. Seen by reading only. The Mac's bash 3.2 has no `$BASHPID`.
- The first real second try: check its line and the folder `checks/first/`.

## Decided
- 001 (decided at 003's close): the owner gives check results in the chat; the main session writes them into the
  ticket's report on its branch (the pull request stays open, so the ticket stays In review), and the close copies
  them into the summary's "Owner's checks and results", which stays on `main`.

## From 010
- Real-PS3 check for Hello PS3 (`docs/hello-ps3.md`, checklist item 5) once the target PS3's HEN question is
  answered: install `hello.pkg` from USB, check the picture, START and PS button > Quit Game.

## From 026
- The time of a frame on a real PS3 is not measured (see "From 027" and "From 028").
- The first frame-time line covers 119 intervals but divides by 120; pacing assumes 59.94 Hz (a 50 Hz mode plays
  slower).
- Owner's check still open: Switch Breakout on a real PS3 (HEN).
