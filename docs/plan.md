> **Public copy** of the project plan. The original is a Claude Doc that needs the owner's account: https://claude.ai/artifact/ByDhQi7gtK4ugJXEtyXbg3
> It is refreshed at every ticket close and leaves out personal details. If it differs from the doc, trust the doc; if the doc and the repo disagree about a ticket, the repo wins.
> Diagrams show here only as their captions.

# PS3 engine and Switch translator: project plan

## Start here

Read this doc at the start of every session. Before the session ends, update "Where we are", the status board and the decision log. Each ticket's own files (its plan, reviews and reports) live in the repo's `.pipeline/` folder, not here.

To start a new session, paste this prompt:

```text
We're continuing my PS3 homebrew project.
Plan doc: https://claude.ai/artifact/ByDhQi7gtK4ugJXEtyXbg3 ("PS3 engine and Switch translator: project plan"). Read it with the Claude Docs connector.
Project repo: https://github.com/JoelBorrero/ps3-homebrew
Then:
1. Attach the project repo and read its AGENTS.md and .pipeline/README.md. If you can't open the plan doc, use the repo's docs/plan.md, a copy refreshed at every ticket close.
2. Take the ticket marked Next on the status board. If the doc and the repo disagree about a ticket, the repo wins.
3. Follow "How we work": write the plan, run the adversary on it, and ask me to approve it before any code.
4. Implement with the implementer agent, review with the adversary, triage, and close the ticket with a pull request for me to merge.
5. Before you finish, update "Where we are", the status board and the decision log in the doc.
```

Rules for changing this doc:

- Change only what moved: a ticket's status, "Where we are", new decisions, new blockers.
- Every fact needs a source: a test result, a link, or a decision I made.
- A guess goes under "What's missing" as an open question, not into the plan as a fact.
- If this doc and the repo disagree about a ticket, the repo wins: a summary in `.pipeline/summaries/` on the default branch means Done, and an open pull request means In review. Fix the doc to match.
- The repo's `docs/plan.md` is public, so its copy of this doc leaves out personal details (D13).

## Where we are

Tickets 001 to 005, 010 to 019 and 020 to 028, 030 to 049 and 051 to 061 are done. 002 gave the project its PS3 toolchain: each new session in the “PS3 homebrew” environment installs the PS3 SDK, the Cg Toolkit, the cross compilers and RPCS3 at start. 004 gave the cross compilers, QEMU and the big-endian lane, and devkitA64 and libnx moved to ticket 005 (D15). 003 found that RPCS3 runs PS3 programs without a screen in the cloud, with no Sony firmware, using its own versions of the system libraries, so agents now run the PS3 emulator lane (D16). 010 is the first program of our own, Hello PS3: you checked it in RPCS3 on your Mac with the PS3 firmware installed there, and it showed the counting digits, exited on START and installed as a package. Its check on the real PS3 waits for the HEN question. 011, First triangle, draws a smoothly shaded triangle with Cg shaders compiled at build time; on your Mac it installed as a package, RPCS3's own screenshot matched the reference image at all 9 sample points, and START exited cleanly. It was the first ticket run entirely on your Mac: the agent lanes ran in an x86-64 Linux container there. 012, Sprites and text, draws textured tiles and text in an 8x8 font drawn for this project, with alpha blending and a frame-time counter, and moves the RSX setup into one shared module that Hello PS3 and First Triangle now use; on your Mac its screenshot matched the reference at all 8644 sample points, and it ran at about 40 frames per second in RPCS3 there. 014, Asset converter, adds `tools/assetc.py`, which turns PNG images and glTF meshes into small big-endian files the PS3 uses in its own byte order, and a portable reader for them; round-trip tests pass in the host and big-endian lanes. 015, 3D basics, draws a lit cube and pyramid made for this project, converted by `tools/assetc.py`, with a perspective camera and a depth buffer; the pyramid is drawn first and stays in front only through the depth test. On your Mac RPCS3's screenshot matched the reference at all 3502 sample points and it ran at about 55 frames per second. 020, Recompiler skeleton, starts the translator: `translator/recomp.py` turns small ARM64 Linux programs written for this project, made of integer and branch instructions, into C; built for the host and for the big-endian lane, the C prints exactly what the originals print under QEMU, only `write` and `exit` are handled, and the C also compiles with the PS3's `ppu-gcc`. Two independent random tests, about 6,000 instructions against QEMU, found no difference. 021, Memory and calls, adds loads and stores, the stack, calls, function pointers and jump tables: the translated code is split into chunks with a dispatch loop that stops on an address with no code, and small C programs written for this project now translate and print what they print under QEMU. The dispatch costs speed (about 2.5 times slower on the big-endian lane in a tight loop), recorded for later work before 025. 022, Floating point and vectors, adds single- and double-precision floating point and a fixed list of 20 vector instructions measured from GCC's output for our test loops; results match QEMU bit for bit, NaNs included, and millions of random operations found no difference. Floating point costs speed on the big-endian lane too, also recorded for before 025. 023, C library by symbol, translates only a program's own code: in statically linked test programs, calls into the C library are found by symbol and go to 34 small wrappers in the runtime (`printf` and friends, memory allocation, strings, `qsort`), and the programs print exactly what they print under QEMU. 016, Split-screen, draws 1 to 4 views of a ring of objects, each with its own camera, with grey dividers and a frame-time counter; the D-pad changes the number of views. The plan review found that PSL1GHT's viewport clip ignores position, which would have hidden players 2 to 4 on a real PS3, so only the viewport and scissor change per player. On your Mac RPCS3's screenshots matched the reference at all 2942 sample points with 4 views and all 3172 with 2. 005, Switch homebrew toolchain, builds a libnx hello world written for this project with devkitA64, through devkitPro's Docker image, which you allowed me to pull on your Mac, pinned by its digest; two builds give the same bytes. The ELF is position-independent with its own start-up code, which 024 has to handle, and devkitPro's prebuilt C library carries a developer's login name in its file paths, so no Switch binary is ever committed: 024 will build its test programs in the lanes from a copy of the toolchain. 024, Switch homebrew loader, translates that hello world: the translator places the position-independent program at a fixed address, applies its relocations, starts it at `main` without libnx's start-up code, and sends its 7 libnx calls (console, pad, applet) to small wrappers, with a scripted pad that presses + on the fourth frame; the output matches what the program prints. It runs in a new lane, switch-host, in the lanes container with the toolchain copied into a Docker volume on your Mac, so the ordinary host lane still needs no devkitPro; nothing built from a libnx program is ever committed. 025, Switch hello world on PS3, is where the two tracks meet: that translated hello world runs as a PS3 program, Switch Hello, drawing its console text with the engine's 8x8 font, with START standing in for the Switch's + button. On your Mac RPCS3's screenshot matched the reference at all 13600 sample points, the counter counted, START exited, and it ran at about 20 ms a frame. Its check on the real PS3 waits for the HEN question. 013, Input, sound, timing, adds controller input for up to 4 pads, a small sound mixer with sound effects made for this project, and a fixed-step game loop at 60 ticks per second, shown by the Input and Sound program: on your Mac you heard the blips, saw the pressed buttons' names and exited with SELECT and START; the TTY showed no sound underruns and about 60 ticks a second. The four-controller check waits until you have controllers, and moves to 017. 017, Kart racer v0.1, is the first playable version of the game: one original track, 3-lap races with a countdown, a timer and positions for 1 to 4 players in split-screen, with sounds. The race logic uses whole numbers only, so a recorded 4-player race ends in exactly the same state on the host, in the big-endian lane and in RPCS3; laps count only after four checkpoints in order, so shortcuts and driving back and forth over the line earn nothing. On your Mac you played a race (laps counted, sounds worked, SELECT and START quit) and the recorded race showed all four views at about 19 to 29 ms a frame. The four-controller race and the real PS3 wait for controllers and HEN. 018, Asset packs, lets anyone make drivers and karts for the game: a pack is one checked file built from your own PNG and glTF files with `tools/make-pack.py`, installed as its own PS3 package; a pre-race screen lets each player pick a driver from any installed pack. Packs change only looks, never driving, and a damaged pack is skipped, never a crash. On your Mac the game found the installed example pack and a race with its driver Blaze showed its kart and portrait. 019, Original drivers, replaces the placeholder karts with four characters designed for this project from briefs you approved: Bolt, a windup tin robot; Dulce, a capybara in a bathtub kart; Vera Post, a mail courier; and Basalt, a boulder with violet crystals (renamed from Gravel, and Bolt reshaped, to stay clear of existing characters). A script builds them, so every byte is ours. It also fixed an engine bug that could hang the graphics chip at a frame flip. On your Mac each driver was raced in RPCS3. 026, Framebuffer game, runs switch-breakout, an open-source (MIT) Breakout clone for the Switch, on the PS3: the unmodified upstream source plus a small port patch is built with devkitA64, translated, and its frames shown through the RSX; a scripted game gives the same screens on x86-64 and in RPCS3. On your Mac it played and ended correctly, but slowly, at about 46 ms a frame, about a third of the original speed. 027, Assessment, measured Breakout's translated code (about 4.2 million Switch instructions per frame, almost all in two fill loops) and estimated 22 to 75 ms per frame on a real PS3, 7 to 25 ms after a translator speed ticket; its verdict is go, provisional until your profiling run on a PS3, and it sizes running SDL2 games at 11 to 14 tickets (docs/assessment.md). 028, Translator speed, cut the translated code's cost from 11.4 to 3.67 PPU instructions per Switch instruction on Breakout (its two hot loops about 5x faster), with every test output unchanged; the estimate for a real PS3 is now 8.5 to 30 ms per frame, inside 30 fps, still to confirm with your profiling run. 030, SIMD forms, added the four vector instructions GCC's vectoriser uses in switch-breakout, each checked against QEMU, so the game now builds with its original flags and draws the same frames on x86-64 and in RPCS3. 031, Threads, lets translated C programs start threads and use locks, condition variables, semaphores, atomics and per-thread variables, matching QEMU on x86-64 and big-endian PowerPC; ARM's strict memory ordering is kept, and the PS3 thread backend comes next. 033, PS3 thread backend, runs those threaded programs on the PS3 itself, on the console's own thread calls: in RPCS3 they print exactly QEMU's output, and a package for your real PS3 checks the memory ordering when you have one at hand. 032, Floating-point speed, makes ordinary floating point cheap in translated code and stays exact against QEMU: a floating-point test program written for this project runs 2.78 times fewer PowerPC instructions, and moving values between the PPU's integer and FP registers is the next cost, which waits for your decision. 034, SDL2 video and render (part 1), starts the SDL2 work: a Switch program written for this project draws with SDL2's 2D renderer (fills, blending, texture copies) and runs translated with exactly the same frames on x86-64 and in RPCS3; its SDL calls go to wrappers with a small software renderer of our own, and SDL2's code is never translated. 035, SDL2 render part 2, adds the rest of the everyday 2D drawing calls: rotated and flipped copies, colour tinting, lines and outlines, scaling and letterboxing, clipping, and drawing to a texture; a second test program draws the same frames on x86-64 and in RPCS3. 036, SDL2 surfaces, adds the images that SDL games build in memory: direct pixel access, fills, copies with a transparent colour, tinting and blending, and textures made from them; checked against SDL's own code with 20,000 random cases, with the same frames on x86-64 and in RPCS3. 037, SDL2 events, controllers and timers, lets SDL2 programs react to the player: they poll and wait for events, read up to 8 controllers, tell the time and pause, by rules read from SDL's own Switch code; a scripted test gives the same events and frames on x86-64 and in RPCS3, and real PS3 controllers are connected but not tried yet. 038, SDL2 audio, adds 22 more SDL2 functions: translated programs play sound from a callback or a queue, and `SDL_INIT_EVERYTHING` works. A new test program, `sdlaudio`, gives the same samples and frames on x86-64 and in headless RPCS3, with a simulated sound device; the real audio port is only compiled and linked, and its block arithmetic tested, so nobody has heard it yet. 039, SDL2 files and images, adds 31 more SDL2 functions and 2 libnx ones: translated programs read their own files, load BMP pictures and WAV sounds, and convert pixel formats. A new test program, `sdlfiles`, gives the same results on x86-64 and in headless RPCS3, which reads the files from disk; the files inside an installed package have not been tried yet. 040, Starfall, is the first SDL2 game not written for this project to run translated: an open-source space shooter with a boss, music and controller play, built as a PS3 package. Scripted games play it from the title to the boss and the game over; the main script gives the same pictures and sound on x86-64 and in headless RPCS3. Nobody has heard it or played it with a real controller yet, and its speed on a real PS3 is an estimate: about 5 to 19 ms for a boss frame, against the 16.7 ms that 60 frames a second allow. 041, Saving files, lets translated programs save files with the C library's functions or SDL2's and read them back the next time they start. A test program, `sdlsave`, finds its files again on its second start in headless RPCS3, and Starfall now keeps its high score, checked on x86-64. Stopping the program in the middle of a save leaves the whole old file or the whole new one; a power cut on a real PS3 has not been tried. 042, Faster drawing, lets the graphics chip put the colour bytes in order and scale a game's small picture to the screen, which the main processor did before; this takes in 029. In headless RPCS3 Starfall's title screen went from 8.8 to 1.8 ms of work a frame, and the estimate for a boss frame on a real PS3 from 5 to 19 ms to 1 to 3 ms. Every test gives the same pictures as before, and on your Mac the three packages looked right in RPCS3. 043, Threads test, repairs a test of 031 that failed by chance because two threads could change one count under different locks; it now also notices a lock that does not work. 047, Computer rivals, puts 4 karts in every race of the kart racer: the computer drives those without a player, on easy, normal or hard, and a controller that joins the countdown takes one over. Tests and simulated controllers found no race that breaks; nobody has played against the rivals yet. 048, SDL2 windows, lets a translated game open a window of any size up to 1920x1080, resize it and go to fullscreen; the PS3 stretches it to the screen, or keeps its shape with black bars if a port asks for that. Hundreds of random call sequences match SDL's own code; nobody has seen the stretched picture yet. 049, A second track, adds Copper Quarry to the kart racer, with its own shape and colours and a small map in the driver select, where Triangle changes the track; the rivals race on both, and the first track, now named Hayfield, is as before. 051, Maths functions, translates the C library's maths functions along with a game, so x86-64, big-endian PowerPC and RPCS3 all give exactly the Switch's numbers, and adds 14 instruction forms that the next games need. 052, Kart sound, gives the kart racer engines that rise with the speed, grass, sand and contact, and an original tune for each track, which Square turns off; you listened to the prototype and approved it, and the sound of the finished game is still for you to hear. 054, Kart scenery, puts trees, rocks, lamps, landmarks and arrow boards beside both tracks; they are only seen, so the race did not change, and how they look in RPCS3 is for you to judge. 053, Capture the Flag, is the third translated game and the first for several players: seven stages, computer players, teams and controllers that join in the middle of a match; the original's 33 recorded matches end the same in RPCS3, and your play is still open. 055, Small fixes, mends eight faults in the project's own tools, each with a test, and clears old lines from the backlog. 056, Music for Capture the Flag, adds a tune for the menus and a faster one for a match, and a choice to turn the music off; you keep both tunes, and your play is still open. 057, Faster complete runs, ends the checks of small tickets some minutes sooner and builds the packages they check as yours are built. 058, Easier rivals, answers your first test of the kart racer: it starts on easy, easy and normal are slower, and the level is always in sight; your next race is still open. 059, The computer's strength, lets you choose EASY, NORMAL or HARD in Capture the Flag, keeps your choice, and starts on EASY; HARD is the opponent you played. 060, Hydra Harmonics, is the fourth translated game: one to four players are the heads of a hydra and eat the notes of a tune that gets faster; the tune and the sounds are our own, and you kept the tune and EASY. 061, a match in Hydra Harmonics, adds matches of 1, 3 or 5 rounds with a winner, and a mark for each head, so that nobody needs the colours; your first match is still open. You asked me to approve plans and merge myself, and to tell you when a version is ready to test. You said to go on, which I took as your approval of this plan and of ticket 001's plan.

- **Done:** the research and decisions behind this plan (see Decisions), this plan and its adversary review (see Plan review), the repo, and ticket 001, closed after three code rounds, and tickets 002 and 004, closed after one round each, 003, closed after two, 010 to 012, closed after one each and checks in RPCS3 on your Mac, 017, closed after two rounds with your race in RPCS3 on your Mac, 018, closed after one round with a pack race in RPCS3 on your Mac, 019, closed after one round with each driver raced in RPCS3 on your Mac, 026, closed after one round with a game played in RPCS3 on your Mac, 027, closed after one round in a light mode (no PS3, no RPCS3), 028, closed after one round with the PS3 side checked headless in the container, 030, closed after one round, 031, closed after two rounds (the second fixed the memory ordering), 033, closed after two rounds (the second kept a compiler warning on), 032, closed after one round, 034, closed after one round, 035, closed after two rounds (the second fixed an outline that lost its edge at some sizes), 036, closed after one round, 037, closed after one round, 038, closed after one round, 039, closed after one round, 040, closed after one round, 041, closed after one round, 042, closed after one round with checks in RPCS3 on your Mac, 043, closed after two rounds (the second made the test notice a broken lock), 046, closed after two rounds, 044, closed after two rounds, 045, closed after two rounds, 047, closed after one round, 048, closed after one round, 049, closed after one round, 051, closed after one round, 052, closed after one round, 053, closed after one round, 054, closed after one round, 055, closed after one round, 056, closed after one round, 057, closed after one round, 058, closed after one round, 059, closed after one round, 060, closed after one round, 061, closed after one round, 013, closed after one round with checks in RPCS3 on your Mac (you listened and pressed the buttons), 014 and 015, closed after one each, 015 with checks in RPCS3 on your Mac, 016, closed after one round with checks in RPCS3 on your Mac, 005, closed after one round, 020 to 025, closed after one each, 025 with checks in RPCS3 on your Mac (their summaries are in the repo's `.pipeline/summaries/`).
- **In progress:** 062 (Fjordrally, a translated kart racer for one to four players), on its own branch. 050 (pad buttons as keys for SDL2 games) is planned and waits for a game that needs it. Recipes for new sessions are in the repo: the Toolchain section of AGENTS.md, docs/toolchain.md, docs/cross-toolchains.md, docs/rpcs3.md, docs/hello-ps3.md, docs/input.md, docs/first-triangle.md, docs/sprites-and-text.md, docs/asset-converter.md, docs/basics3d.md, docs/split.md, docs/switch-toolchain.md and docs/translator.md.
- **Next:** your look at six packages in RPCS3 (Hydra Harmonics 01.02, Capture the Flag 01.03 with its music and the computer's strengths, the kart racer 01.06 with its easier rivals, Starfall 01.02, Hello PS3 and Sprites 01.01) and at the SDL2 window test, and your profiling run of Switch Breakout on a PS3.
- **Repo:** [JoelBorrero/ps3-homebrew](https://github.com/JoelBorrero/ps3-homebrew), public. 001 went straight to `main` at your request (D12); from 002 on, each ticket has its own branch and pull request (D11).
- **Waiting on you:** the open questions under "What's missing", above all whether the target PS3 can run HEN, and a licence for the repo. Once HEN is settled, the real-PS3 checks of Hello PS3, First Triangle and Sprites and Text (docs/hello-ps3.md and docs/first-triangle.md item 5, docs/sprites-and-text.md item 7).

## Goal and scope

The goal is an original PS3 homebrew engine and a first game to play together on a PS3. As a research track, a translator will run small Switch homebrew programs on the PS3 through that engine.

- **Track A, engine:** a C engine on PSL1GHT, the open-source PS3 SDK. It draws with the PS3's graphics chip (RSX), reads up to 4 controllers and plays sound.
- **First game:** an original kart racer with 4-player split-screen. Characters, tracks and art are our own.
- **Track B, translator:** a static recompiler. It turns the ARM64 code of Switch homebrew we compile ourselves into C, which GCC compiles for the PS3's main processor core. The engine answers the homebrew's requests for the screen, controllers and files.
- **Not in scope:**
  - Running commercial Switch games such as Mario Kart 8 Deluxe on the PS3 (see Decisions).
  - Game dumps, console keys, or anything copied from commercial games.
  - Copying existing games' characters, tracks, art or music.

## Roadmap and status board

The project has 55 tickets in three groups. 001 to 005 set up the repo and tools, 010 to 019 build the engine and the first game (018 and 019 were added after 017, at your request), and 020 to 027 build the translator; 028, 030 to 049 and 051 to 061 were added after 027's go, at your request (029 was done as part of 042). The engine track can start after 002 and 003 and the translator track after 002 and 004; they meet at 025. 005, the Switch homebrew toolchain, is needed only by 024.

| ID | Ticket | Status | Depends on | Done when |
| --- | --- | --- | --- | --- |
| 001 | Repo and pipeline | Done | A GitHub repo | The repo has AGENTS.md, `docs/plan.md` (a copy of this doc), a `.pipeline/` folder (README, templates, backlog) and `adversary` and `implementer` agents adapted from Kupo. Nothing Kupo-specific is left (ClickUp, Flutter, Django, wallet), the plan template lists lanes, and the start prompt names the repo |
| 002 | PS3 toolchain spike | Done | 001 | A cloud session builds a PSL1GHT sample into a .pkg, trying the prebuilt ps3dev SDK before a source build. Recorded: the hosts the environment must allow (added with your OK), build time, how our shaders get compiled given the Cg Toolkit, and the compiler's pointer and `long` sizes. The recipe is saved where new sessions get it |
| 003 | Emulator lane spike | Done | 002 | One of two answers, with evidence: RPCS3 runs a PSL1GHT test program without a screen in a cloud session (exit code and a TTY log line), or the blocker in one sentence plus a checklist for RPCS3 on your Mac, noting whether a session attached to your Mac can run it |
| 004 | Cross toolchains and the big-endian lane | Done | 001 | A cloud session has the ARM64 and big-endian 64-bit PowerPC cross compilers and QEMU user mode, and the big-endian lane builds C tests for the Cell CPU and runs them under QEMU. Recorded: the hosts needed and the compilers’ pointer and `long` sizes; the recipe is saved like 002's |
| 005 | Switch homebrew toolchain | Done | 001 | A session builds a libnx hello world with devkitA64, by a route devkitPro allows: their package servers refuse cloud machines, so for example their Docker image pulled with your Docker Hub account, or a session on your Mac. Recorded: the route, versions and what a cloud agent can do alone. Needed only by 024 |
| 010 | Hello PS3 | Done | 002, 003 | Clears the screen each frame and prints a frame count; exits on a button, or after 300 frames in a test build. Checked in RPCS3 the way 003 decided |
| 011 | First triangle | Done | 010 | Draws a shaded triangle through the RSX, with shaders compiled at build time; your RPCS3 screenshot matches the plan's reference image |
| 012 | Sprites and text | Done | 011 | Draws textured sprites and bitmap-font text; a frame-time counter prints its average over 600 frames, recorded but not a gate |
| 013 | Input, sound, timing | Done | 010 | Reads 4 controllers, plays a sound effect and runs a fixed-step game loop. The loop's timing has host-lane tests; you check pads and sound in RPCS3 |
| 014 | Asset converter | Done | 012 | A host tool turns PNG and glTF files into PS3-ready files; round-trip tests pass in the big-endian lane |
| 015 | 3D basics | Done | 011, 014 | Renders lit 3D models with a camera and a depth buffer; your RPCS3 screenshot matches the plan's reference image |
| 016 | Split-screen | Done | 015 | Draws 1 to 4 viewports, each with its own camera, at 720p. With 4 viewports the test scene holds 30 fps on a real PS3, by the frame-time counter |
| 017 | Kart racer v0.1 | Done | 013, 016 | One original track, kart physics, laps and a timer for 4 players. Host-lane tests: a recorded input replay ends in the same state every run, and a lap counts once per finish-line crossing. You play a 4-player race on a real PS3 and fill in the plan's checklist |
| 018 | Asset packs | Done | 017, 014 | The kart racer loads driver and kart packs: a checked single-file pack format, a tool that builds a pack and its PS3 package from PNG and glTF files, a default pack built into the game, and a pre-race screen where each player picks a driver. Packs are cosmetic only. Host and big-endian tests: a pack round-trips and every damaged pack is refused |
| 019 | Original drivers | Done | 018 | Four original drivers and karts, designed for this project from briefs you approve, as low-poly models and sprites, shipped as the default pack |
| 020 | Recompiler skeleton | Done | 002, 004 | Integer and branch instructions of small ARM64 Linux test programs, translated to C, print the same output as the originals in the host and big-endian lanes. Only the Linux `write` and `exit` system calls are handled; any other stops with its number. The C also compiles with the PS3 toolchain's GCC |
| 021 | Memory and calls | Done | 020 | Loads and stores of every size, the stack, calls, function pointers and jump tables pass the same tests. Indirect branches go through a table from guest address to function, and a missing entry stops with an error |
| 022 | Floating point and vectors | Done | 021 | Scalar floating point, and each vector instruction on a committed list taken from the test programs, pass per-instruction tests against QEMU. The plan records how 128-bit registers are stored |
| 023 | C library by symbol | Done | 022 | Statically linked test programs that use printf, malloc and string functions match. Calls to those functions, found by symbol, go to the platform's own C library through small wrappers; none of the library's code is translated |
| 024 | Switch homebrew loader | Done | 023, 005 | A libnx hello-world ELF loads (segments and relocations), starts at main without libnx's startup code, and matches its output in the host lane. libnx functions such as consoleInit, padUpdate and appletMainLoop are replaced by symbol |
| 025 | Switch hello world on PS3 | Done | 024, 012 | The translated hello world shows its text on the PS3 through the engine and exits on a button |
| 026 | Framebuffer game | Done | 025, 013 | A small open-source 2D homebrew game, chosen in the plan with its licence recorded, runs on the PS3 with controller input; its frame rate is recorded |
| 027 | Assessment | Done | 026 | A report on speed, limits and the cost of a next step, ending in go or no-go for more translator work |
| 028 | Translator speed | Done | 027 | Translated code runs at most 4.2 PPU instructions per guest instruction on Breakout (027 measured 11.4), with the same guest counts and 026's frame hashes unchanged on x86-64 and the PS3 |
| 030 | SIMD forms | Done | 028 | The Advanced SIMD forms GCC's vectoriser emits for switch-breakout and the libnx programs are translated, each checked against QEMU; Breakout builds with upstream's flags and its frame hashes are unchanged on x86-64 and the PS3 |
| 031 | Threads | Done | 028 | Translated C library programs can start threads, use mutexes, condition variables, semaphores, atomics and thread-local variables; a threaded test program matches QEMU on x86-64 and big-endian PowerPC (the PS3 thread backend and libnx's thread calls come later) |
| 032 | Floating-point speed | Done | 028 | Ordinary floating point is cheap in translated code and exact against QEMU: a float test program runs 2.78 times fewer PowerPC instructions; keeping FP values in FP registers is the next step, your decision |
| 033 | PS3 thread backend | Done | 031 | Translated threaded programs run on the PS3 on LV2 thread, mutex and condition-variable calls; the threaded test programs print QEMU's output in RPCS3 (the real-PS3 memory-ordering check waits for a PS3) |
| 034 | SDL2 video and render (part 1) | Done | 033, 032 | A Switch SDL2 program written for this project draws fills, blends and texture copies with the same frames on x86-64 and in RPCS3; SDL2 calls go by symbol to wrappers with this project's own software renderer |
| 035 | SDL2 render part 2 | Done | 034 | Rotated and flipped copies, lines and outlines, scale, logical size, viewport, clipping, render targets and colour mod follow written rules, with the same frames on x86-64 and in RPCS3 |
| 036 | SDL2 surfaces | Done | 035 | Programs create, read, write, fill and blit 32-bit surfaces and make textures from them, by written rules checked against SDL's own code, with the same frames on x86-64 and in RPCS3 |
| 037 | SDL2 events, controllers and timers | Done | 036 | Programs poll and wait for events, read controllers, tell the time and pause, by rules read from SDL's own Switch code, with the same events and frames on x86-64 and in RPCS3 |
| 038 | SDL2 audio | Done | 037 | Programs play sound from a callback or a queue and mix samples, by rules read from SDL's own Switch code, with the same samples and frames on x86-64 and in RPCS3; on the PS3 the sound goes to a real audio port |
| 039 | SDL2 files and images | Done | 038 | Programs read files from `romfs:/` or memory, load BMP pictures and WAV sounds and convert pixel formats, by rules read from SDL's own Switch code, with the same results on x86-64 and in RPCS3 |
| 040 | Starfall, a first SDL2 game | Done | 039 | An open-source SDL2 space shooter, translated, installs as a PS3 package, and a scripted game gives the same pictures and sound on x86-64 and in RPCS3 |
| 041 | Saving files | Done | 040 | Translated programs save files with `fopen` or SDL2 and find them again when they start next; Starfall keeps its high score |
| 042 | Faster drawing | Done | 041 | The RSX puts the colour bytes in order and scales a game's small picture, with every expected picture unchanged; checked in RPCS3 on your Mac |
| 043 | Threads test | Done | 031 | The threads test no longer fails by chance, and it fails when a recursive lock does not work |
| 044 | A larger guest heap | Done | 042 | Translated games have 96 MiB, freed memory is joined and used again, and 27 full-screen pictures fit where 7 did; your look at four packages in RPCS3 is still open |
| 045 | Package versions | Done | 044 | Each package you get to test keeps its name and has a higher version than the one before; your install of Starfall 01.01 in RPCS3 is still open |
| 046 | Shared checks | Done | 043 | One script runs every ticket's lanes and checks from any worktree, and a fault in a tool or a missing test never passes |
| 047 | Computer rivals in the kart racer | Done | 017, 019 | Every race has 4 karts: the computer drives those without a player, on three levels; your first races in RPCS3 are still open |
| 048 | SDL2 windows | Done | 044 | Translated games open windows of any size up to 1920x1080, and the PS3 fills the screen with them; your look at the test program in RPCS3 is still open |
| 049 | A second track | Done | 047 | The kart racer has two tracks and a choice before the race, and the rivals drive on both; your first race on it in RPCS3 is still open |
| 051 | Maths functions | Done | 041 | Translated games get the Switch C library's maths functions with exactly its numbers, and 14 more instruction forms |
| 052 | Kart sound | Done | 049 | Engines, grass, contact and a tune for each track are heard in the kart racer, and Square turns the music off; your listening in RPCS3 is still open |
| 053 | Capture the Flag | Done | 048 | An open-source game for 1 to 4 players installs as a package, and its recorded matches end the same in RPCS3; your play is still open |
| 054 | Kart scenery | Done | 049 | Both tracks have objects beside the road, arrow boards before sharp bends and landmarks in the distance, and the race's recorded results stay the same; your look in RPCS3 is still open |
| 055 | Small fixes in the tools | Done | 046 | Eight faults in the tools are mended, each with a test that failed before |
| 056 | Music for Capture the Flag | Done | 053 | Menus and matches have music that can be turned off, and the names go by controller; your play is still open |
| 057 | Faster complete runs | Done | 055 | A small ticket's complete run ends some minutes sooner, a test that gets lost fails it, and its packages are built as yours are |
| 058 | Easier rivals | Done | 054 | The kart racer starts on easy, a modelled beginner wins two of three races there, and the level is shown before and after the race; your race is still open |
| 059 | The computer's strength | Done | 056 | Capture the Flag starts on EASY; the modelled player that never won a round on HARD wins most of them there, and HARD plays exactly as before; your match is still open |
| 060 | Hydra Harmonics | Done | 053 | A game of the N64brew Game Jam 2024 for one to four players runs translated, with our own tune, sounds and computer players; the same scripted game gives the same pictures and sound in RPCS3; you kept the tune and EASY |
| 061 | Hydra Harmonics, matches | Done | 060 | A match has 1, 3 or 5 rounds and a winner, each head has a mark on its notes, and a pulled controller loses no points; the same scripted game gives the same pictures and sound in RPCS3; your first match is still open |

A Blocked ticket gets a one-line reason in "Where we are". A ticket waiting for your check or your merge stays In review.

## How we work

Every ticket goes through the pipeline you use in Kupo, which ticket 001 adapts for this repo. The main session plans, triages and closes. The `implementer` and `adversary` agents run one at a time and talk only through files in the ticket's `.pipeline/<NNN-slug>/` folder.

*Diagram: The adversary reviews every plan and every change before it closes (ticket pipeline · 7 steps, 1 decision, at most 3 code rounds)*

The adversary attacks the plan before any code exists, then the code after every round. Only an accepted blocker or major finding sends the work back.

**Rules**

- **One round of plan review.** The main session folds the accepted findings into `01-plan.md`, then asks you to approve it. No code before your OK.
- **At most 3 code rounds.** If it's still blocked after round 3, the work stops and comes back to you: the plan was probably wrong.
- **Only blocker and major findings block.** Minor findings and nits never start another round.
- **Every finding needs `file:line` and a concrete failing scenario,** or it's downgraded to a nit.
- **The adversary never edits code, and the implementer never commits or goes beyond the plan.** Deviations go in `02-impl-report.md`.
- **The checks are the test lanes.** Each plan names the lanes its ticket must pass (see Test strategy). The implementer runs the agent lanes and the adversary runs them again; checks only you can do come to you as a checklist.
- **One branch and one pull request per ticket.** The plan records `base_sha`, the default-branch commit the branch starts from, and the code review reads `git diff <base_sha>`. Commit and push the ticket's `.pipeline/` files after each step, because a cloud session's files are lost when it ends.
- **Closing** writes `summaries/<NNN-slug>.md`, deletes the ticket folder, adds deferred findings to `backlog.md`, updates this doc, then refreshes `docs/plan.md` from it and makes one Conventional Commit. The ticket shows In review until you merge its pull request; the next session marks it Done.
- **Models:** both agents run on Sonnet. Use a stronger model for risky work, such as the recompiler's core or RSX code.
- **Trivial changes skip the pipeline:** typos and one-line fixes.

## Architecture

Both tracks end as PS3 programs built on the same engine. The translator does its work at build time. On the PS3, the runtime answers the translated code's Switch requests with engine calls.

*Diagram: The kart racer and translated homebrew share one engine (architecture · the translator build and the PS3 layer stack)*

- **Build time:** devkitA64 builds the homebrew, the recompiler turns its ARM64 code into C, and the PS3 toolchain's GCC compiles that C together with the runtime and the engine (D5, D7).
- **On the PS3:** the kart racer and each translated program are separate programs. Both link the same engine, which reaches the hardware through PSL1GHT (D4, D6).

## Test strategy

Most tests run in a cloud session without a PS3. Each ticket proves itself in the cheapest lane that can show its behavior, and the PS3 lanes confirm the milestones. Agents run the host and big-endian lanes; you run the RPCS3 and real-PS3 checks, unless 003 finds a way to automate RPCS3 (D9).

| Lane | Who runs it, where | What it proves | Tickets |
| --- | --- | --- | --- |
| Host | Agents, in a cloud session (Linux x86-64) or on the Mac | Engine logic, asset tools, and translated C behaving like the original | All |
| Big-endian | Agents: 64-bit PowerPC GCC and QEMU user mode, in the same container | Byte order handled the way the PS3 needs it | 014, 020 to 024 |
| PS3 emulator | Agents, in RPCS3 without a screen, with its own system libraries (D16); you, in RPCS3 on your Mac, for anything you need to see or hear | PSL1GHT programs start, draw and read input | 010 to 017, 025, 026 |
| Real PS3 | You, on a PS3 running HEN | What emulators miss, such as timing and graphics-chip quirks | 010, 016, 017, 026 |

- **Translator tests compare outputs.** The same ARM64 test program runs under QEMU for the expected output. Its translation then runs in the host and big-endian lanes, and the outputs must match byte for byte.
- **From 020 on, the translated C also compiles with the PS3 toolchain's GCC,** so compiler differences show up long before 025.
- **In RPCS3, PS3 programs report through their console output (TTY),** which RPCS3 saves to a log; checks read those lines. A real PS3 has no such log, so results there show on screen.
- **Screens, sound and controllers need a person.** The ticket's plan gives you a short checklist and, for drawing, a reference image. You paste the result, the TTY log or a screenshot into the ticket's report.
- **A ticket that needs your check stays In review until your result is in its report.** The agents finish everything else first.
- **Every implementation report and review lists the lanes it ran and their results.**

## What's missing

What only you can provide, plus the risks the first tickets must settle.

**Needed from you**

- [x] Approve this plan, or say what to change.
- [x] Create the GitHub repo for the project. A session can open the form for you.
- [ ] Choose a licence for the repo. It's public, and without a licence nobody else may reuse its code.
- [ ] Say how much C or C++ you've written, so plans can add teaching notes where they help.
- [ ] Find out the target PS3's model and system software version, and get its owners' OK to enable HEN on it.
- [ ] Decide whether to buy a used PS3 for development, so hardware checks don't wait for visits.
- [ ] Install RPCS3 on your Mac. It needs the official PS3 system software file from PlayStation's website.
- [ ] Have one controller per player for split-screen tests.
- [ ] When 002 and 004 ask, allow the extra hosts the cloud environment needs.
- [ ] Before 010, the first ticket with checks for you: say how you'll hand back your results, pasted into the ticket's report on its branch or given to the next session. Closing a ticket deletes its report.

**Risks**

| Risk | What it would break | Plan |
| --- | --- | --- |
| PSL1GHT's shader compiler needs NVIDIA's Cg Toolkit, discontinued in 2012 and built only for x86 (PSL1GHT's README) | Shaders, so all drawing beyond the basics | 002 settles it. PSL1GHT's own CI publishes compiled shaders for machines without Cg; fallback: compile ours in an x86-64 container and commit them |
| The cloud network blocks the hosts the toolchains download from: sourceware.org, the GNU mirrors, NVIDIA's download server and devkitPro's package server (found by the plan review) | Building anything in a cloud session | 002 and 004 list the hosts and ask you to allow them; try the prebuilt ps3dev SDK first |
| The PS3 toolchain may not build natively on an Apple silicon Mac | Building on the Mac | Build in cloud sessions or a Docker container; 002 records which works |
| RPCS3 may need the PS3 system software, which a cloud session can't download, and may not run without a screen | Automatic PS3-lane tests | You run RPCS3 checks on your Mac from each ticket's checklist (D9); 003 looks for a way to automate them |
| The target PS3 may not run HEN: PS3HEN's README lists official system software 4.80 to 4.82, and later versions only through its own hybrid firmware (HFW) | Playing our games on that PS3 | Check the model and version first (see Needed from you), then decide with its owners whether HFW and HEN are OK |
| Rare access to a real PS3 | Bugs only real hardware shows, found late | Check at milestones; consider a used PS3 |
| Translated code may be too slow on the Cell's one general-purpose core | Translated programs at playable speed | Measure speed from 020 on; 027 makes the call |
| The big-endian lane runs on 64-bit Linux, not on the PS3's own system and memory layout | Bugs that only show on the PS3 | Compare the compilers' type sizes in 002 and 004, compile translated C with the PS3's GCC from 020 on, and run it on the PS3 from 025 on |
| An engine plus a recompiler is a lot of work for one person | Momentum | Small tickets, one at a time; if time runs short, the game track goes first |

## Decisions

Twenty-eight decisions so far. D9 to D11 came from the plan review, D12 and D13 from ticket 001, D14 from ticket 002, D15 from ticket 004, D16 from ticket 003, D17 from your request after 017, D18 from ticket 026, D19 from your go after 027, D20 from your choice after 028, D21 from your go after 030, D22 from your yes after 031, D23 from your choice after 033, D24 from your choice of SDL2 after 032, D25 from ticket 038, D26 from ticket 039, D27 from your answers before ticket 040, and D28 from ticket 041. New decisions go at the top with the next ID.

| ID | Date | Decision | Why |
| --- | --- | --- | --- |
| D18 | 2026-12-19 | 026's game is switch-breakout (MIT, a 2D Breakout clone on libnx's framebuffer), kept unmodified in `third_party/switch-breakout/` at a pinned commit. Licence and author notices that a third-party licence requires stay verbatim in `third_party/`, an exception to the no-names and no-email rules there only. Commercial games and dumps stay out, even ones you own | Your choice of option 1; MIT requires keeping the copyright notice; the no-dumps rule is the project's first invariant |
| D19 | 2026-12-20 | After 027's provisional go, add 028 (Translator speed) and start it; 029 to 033+ stay proposals in the backlog until you decide. Work stays light on your Mac (lanes one at a time, no RPCS3 on your screen) | You said yes to 028; the Mac is running slow and no PS3 is at hand |
| D20 | 2026-12-20 | After 028, add 030 (SIMD forms) and start it before 029, which waits for the PS3 profiling run; work stays light (D19) | You chose 030; it needs no PS3 |
| D21 | 2026-12-20 | After 030, add 031 (Threads) and start it. 027 sized threads and TLS at two tickets; 031 is the first: guest threads, atomics, TLS and the pthread and semaphore wrappers, on the host and big-endian lanes. The PS3 thread backend and libnx's thread calls are a later ticket; work stays light (D19) | You said go; one ticket per round keeps reviews meaningful |
| D22 | 2026-12-20 | After 031, add 033 (PS3 thread backend) and start it: PSL1GHT's own LV2 calls, not its LGPL pthread library. The SDL2 proposals move to 034+; 029 and 032 stay proposals | You said yes to the PS3 backend; 029 and 032 were already numbered |
| D23 | 2026-12-21 | After 033, add 032 (Floating-point speed) and start it; its gate is fewer PowerPC instructions than before, with 1.3x as a reported goal, because the old cost was never measured | You chose 032; the plan review showed the old cost was unknown |
| D24 | 2026-12-21 | SDL2 by symbol draws with this project's own small software renderer into 026's framebuffer, not with PSL1GHT's SDL 2.0.13: the frames are the same on every lane and the rules are documented; pixels need not match real SDL bit for bit | You chose to start SDL2; hash-checked frames on every lane, as in 026 |
| D25 | 2026-12-22 | A translated SDL2 program's audio callback runs on the program's own thread, inside common SDL calls, not on a second thread: the samples are the same on every lane. The costs: a stall of more than about 75 ms repeats the last 85 ms of sound on the PS3, a program that waits for its callback without calling SDL waits forever, and one that guards its sound with a lock of its own may hang | You said to continue; SDL2 audio was the proposed next step |
| D26 | 2026-12-22 | A translated program's `romfs:/` is a folder named `romfs` next to the PS3 program, in the package's `USRDIR`. Each file is read whole into the host's memory when it is opened, up to 64 MiB; saving files is not supported yet | You chose files and images as the next ticket |
| D27 | 2026-12-23 | The first SDL2 game is Starfall, an open-source (MIT) space shooter, at a pinned commit. Its title tune, an arrangement under CC BY-SA 4.0, is left out and the title plays the boss theme; the high score lasts until the program quits | You accepted both suggestions: the project keeps to simple licences, and saving files is not supported yet |
| D28 | 2026-12-23 | What a translated program saves goes to a folder named `save` next to the PS3 program, in the package's `USRDIR`, so deleting the game deletes it. A save keeps the whole old file until the new one is in place. The PS3's own save-data utility is not used | You asked to go on after 040, and saving files was the suggested next ticket |
| D17 | 2026-12-18 | Add 018 (asset packs, so anyone can make their own drivers and karts) and 019 (original drivers) before 026. The project ships only its own art and no tool or guide for importing other games' assets; characters are original, not look-alikes | Your request; copied or look-alike characters would break the repo's no-copied-assets rule and D1 |
| D16 | 2026-12-16 | Agents run the PS3 emulator lane: RPCS3 without a screen, with every firmware library replaced by RPCS3’s own version, and a test passes when its printed output matches an expected file | Ticket 003 found that this needs no Sony firmware and runs in the cloud. It draws nothing and differs from the real firmware, so anything you need to see or hear stays with you, in RPCS3 on your Mac and then on the PS3 |
| D15 | 2026-12-16 | Ticket 004 covers the cross compilers, QEMU and the big-endian lane; devkitA64 and libnx move to a new ticket, 005, which only 024 needs | Your call: devkitPro’s servers refuse cloud machines even with the hosts allowed, and its Docker Hub image hits the anonymous rate limit |
| D14 | 2026-12-16 | This project’s cloud sessions use their own personal environment, “PS3 homebrew”, which adds NVIDIA’s download server for the Cg Toolkit. The Default environment stays unchanged | You approved it when ticket 002’s planning found the host blocked; the Default is shared by all your repos |
| D13 | 2026-12-16 | The repo's docs/plan.md is a public copy of this doc, without personal details or private links | The repo is public and this doc is private; ticket 001's plan review flagged it |
| D12 | 2026-12-16 | Ticket 001 goes straight to main without a pull request; D11 applies from 002 on | Your call: the repo was new and empty |
| D11 | 2026-12-16 | Each ticket closes on its own branch with a pull request you merge, and when this doc and the repo disagree about a ticket, the repo wins | Cloud sessions work on branches and lose their files when they end, so finished work has to reach the default branch, where the next session starts |
| D10 | 2026-12-16 | The translator replaces C library and libnx functions by symbol instead of translating them | Translating a whole library, with its system calls and hand-written vector routines, would swamp the translator track |
| D9 | 2026-12-16 | You run the RPCS3 and real-PS3 checks from each ticket's checklist, unless 003 finds a way to automate RPCS3 | A cloud session can't download the PS3 system software or show a screen |
| D8 | 2026-12-16 | Every ticket goes through the Kupo pipeline: plan, adversary plan review, approval, implementation, adversary code review, triage, close | It's how you already work, and the adversary catches mistakes before they ship |
| D7 | 2026-12-16 | The translator writes C, which the PS3 toolchain's GCC compiles | GCC handles registers and instruction order for the Cell, and C can be read and debugged; N64Recomp and XenonRecomp work this way |
| D6 | 2026-12-16 | The engine doubles as the translator's screen, input and file layer | Translated code still asks a Switch system for the screen and controllers, so something on the PS3 has to answer |
| D5 | 2026-12-16 | Translator research uses Switch homebrew we compile ourselves | No keys or game dumps, and we have the source and symbols to check against |
| D4 | 2026-12-16 | Build an original engine in C on PSL1GHT; the first game is an original 4-player kart racer | No modern engine exports to PS3 homebrew, and split-screen suits playing together |
| D3 | 2026-12-16 | REA is not a porting tool | It helps an AI agent read and explain code; it does not convert or recompile programs |
| D2 | 2026-12-16 | nxnative's method does not carry over to the PS3 | It runs the game's own ARM64 code directly on Apple silicon; even Intel Macs can't run it |
| D1 | 2026-12-16 | Commercial Switch games such as Mario Kart 8 Deluxe will not run on the PS3 | ARM64 code versus a PowerPC processor, about 2.4 GB in use versus 512 MB in total, shaders the RSX can't run, and 1 general-purpose core versus 3 |

## Key facts and constraints

The PS3 has about a sixth of the memory a Switch game gets and a graphics chip about ten years older, so everything we build is sized for it from the start.

|  | PS3 | Switch |
| --- | --- | --- |
| Processor | Cell: 1 PowerPC core (2 threads, 3.2 GHz) and 6 SPUs for games, with 256 KB of memory each | 4 ARM Cortex-A57 cores (ARM64), about 1 GHz |
| Cores for general game code | 1 | 3 |
| Memory | 256 MB main and 256 MB graphics, part of it kept by the system | 4 GB, about 3.2 GB of it for games |
| Graphics | RSX, GeForce 7800-class: vertex and fragment shaders only; DXT1, DXT3 and DXT5 textures | NVIDIA Maxwell through the NVN API, with compute and geometry shaders |
| Byte order | Big-endian | Little-endian |
| Homebrew | PSL1GHT (C, C++), installed as .pkg on a PS3 running HEN or custom firmware | devkitA64 and libnx, as .nro files |

Mario Kart 8 Deluxe, per [nxnative's notes on the game](https://github.com/seedds/nxnative/blob/main/dm/games/0100152000022000/README.md): a 3.03 GB heap, about 2.4 GB in use during a race, and 29,785 shaders, 28 of them compute and 1 geometry. The hardware rows are the consoles' commonly published specifications.

## Plan review

The adversary agent (on Sonnet) reviewed this plan on 2026-12-16 and returned **PLAN\_CHANGES**, with 9 major findings, 5 minor and 1 nit. It checked the plan against Kupo's pipeline, nxnative's notes, and copies of PSL1GHT, ps3toolchain, devkitPro's Docker images and RPCS3. Every accepted change is now in the sections above. Kupo's rules allow one round of plan review, so the next step is your approval.

| ID | Severity | Finding | Decision | What changed |
| --- | --- | --- | --- | --- |
| F1 | Major | The cloud network blocks the hosts the toolchains download from | Accepted | 002 and 004 list the hosts for you to allow and try the prebuilt ps3dev SDK first; new risk row |
| F2 | Major | RPCS3 can't run in a cloud session without the PS3 system software or a screen | Accepted | You run RPCS3 and real-PS3 checks from a checklist (D9); 003 ends in one of two answers |
| F3 | Major | Ticket state could get lost between cloud sessions and branches | Accepted, changed | One branch and pull request per ticket, and the repo wins over this doc (D11). No separate status file: the `.pipeline/` folders already show state |
| F4 | Major | The start prompt named no repo or fallback, and Kupo's files are specific to Flutter, Django and ClickUp | Accepted | The prompt has a repo line (001 fills it in) and falls back to `docs/plan.md`; 001 removes everything Kupo-specific |
| F5 | Major | 023 meant translating a whole C library | Accepted | 023 replaces library functions by symbol (D10) |
| F6 | Major | Linux system calls were never planned, and 024's stub level was unclear | Accepted, changed | 020 handles only `write` and `exit`; 024 replaces libnx functions by symbol. 024 isn't split, because 023 builds the by-symbol mechanism and 024 adds only the loader and a few stubs |
| F7 | Major | 022's "vector instructions GCC emits" had no limit | Accepted | A committed list of instructions, each with its own test |
| F8 | Major | Several "Done when" criteria couldn't be checked | Accepted | Logs, counters and replays for agents; checklists and reference images for you. 016's 30 fps with 4 viewports is a proposal you can change |
| F9 | Major | Missing dependencies, and the PS3 lane contradicted itself | Accepted | 010 depends on 003; translated C compiles with the PS3's GCC from 020 on; the risk row is fixed |
| F10 | Minor | 002 was too big, and a container's setup is lost when it ends | Accepted | Split into 002 (PS3) and 004 (Switch and cross compilers); each saves its recipe for new sessions |
| F11 | Minor | The big-endian lane may not match the PS3 compiler's type sizes | Accepted | 002 and 004 record pointer and `long` sizes |
| F12 | Minor | Gaps against Kupo's process | Partly | Added "the implementer never commits"; the rest was already covered, or is this section |
| F13 | Minor | Licences, HEN, memory and other gaps | Partly | 026 records its game's licence; a HEN risk row from PS3HEN's README; the memory row notes the system's share. Audio format, saves and controller count are left to each ticket's plan |
| F14 | Minor | Recovering jump tables is guesswork | Accepted | 021 sends indirect branches through a lookup table that stops on a missing entry |
| F15 | Nit | Kupo's link was called private, yet it was read without credentials | Accepted | The reference now says a session must attach the repo |

**Confirmed by the review, and checked again:** PSL1GHT's README says its shader workflow relies on the Cg Toolkit, and its CI publishes compiled shaders for machines without it; the devkitPro Docker image for devkitA64 installs `switch-dev`; RPCS3 has a headless mode and writes `TTY.log`; the Mario Kart 8 Deluxe numbers and the Intel Mac sentence match nxnative's notes; the copied Kupo rules match its README.

**Not verified yet:** the Switch's clock, core and memory figures; how much PS3 memory a game really gets; whether RPCS3 runs PSL1GHT programs without the system software; whether every new session has the Claude Docs connector.

- Evidence for tickets 002, 003 and 020
  - Hosts the proxy refused in this cloud session: sourceware.org, ftp.gnu.org, gcc.gnu.org, developer.download.nvidia.com, apt.devkitpro.org, archive.org and www.playstation.com. registry-1.docker.io was reachable.
  - ps3toolchain's `archives/archives.txt` downloads binutils, GCC 9.5.0 and 13.2.0 and newlib from sourceware.org, and gdb from ftpmirror.gnu.org.
  - PSL1GHT's `.github/workflows/build.yml` installs a prebuilt SDK from the newest ps3dev/ps3dev pre-release (`ps3dev-linux-<arch>.tar.gz`), fetches the x86-64 Linux Cg Toolkit from NVIDIA, and publishes the compiled `.vpo` and `.fpo` shaders "for users without the Cg Toolkit (e.g. macOS arm64)".
  - PSL1GHT's `tools/cgcomp/source/main.cpp` loads `libCg.so` at run time. PSL1GHT's licence is MIT.
  - RPCS3: `--headless` and `--no-gui` (`rpcs3/rpcs3.cpp`, around line 391), `TTY.log` (`rpcs3/Emu/System.cpp`, line 481), a Null renderer (`rpcs3/Emu/RSX/Null`), and a "Firmware not installed. Skipping required firmware check" warning (`System.cpp`, line 2474).
  - PS3HEN's README lists official firmware (OFW) 4.80 to 4.82, and its hybrid firmware (HFW) from 4.83.1 to 4.93.1.

## References

Every repository link below was checked on 2026-12-16.

**PS3**

- [PSL1GHT](https://github.com/ps3dev/PSL1GHT): the open-source PS3 SDK.
- [ps3toolchain](https://github.com/ps3dev/ps3toolchain): builds the compilers PSL1GHT uses.
- [ps3libraries](https://github.com/ps3dev/ps3libraries): common libraries ported to PSL1GHT.
- [Tiny3D](https://github.com/wargio/tiny3D): an older open-source 3D library for PS3 homebrew, worth reading.
- [PS3HEN](https://github.com/PS3Xploit/PS3HEN): lets a PS3 run homebrew.
- [RPCS3](https://github.com/RPCS3/rpcs3): the PS3 emulator.

**Switch homebrew and translation**

- [libnx](https://github.com/switchbrew/libnx) and [switch-examples](https://github.com/switchbrew/switch-examples): the Switch homebrew library and its example programs.
- [devkitPro Docker images](https://github.com/devkitPro/docker): containers with devkitA64.
- [Capstone](https://github.com/capstone-engine/capstone): decodes ARM64 instructions.
- [N64Recomp](https://github.com/N64Recomp/N64Recomp) and [XenonRecomp](https://github.com/hedge-dev/XenonRecomp): static recompilers that write C and C++.
- [nxnative](https://github.com/seedds/nxnative): runs Switch games on Apple silicon; its host code shows which requests a Switch program makes.

**Process**

- Kupo's pipeline (the owner's other project): the README, templates and `.claude/agents/` that ticket 001 adapts. 001 drops everything Kupo-specific.
