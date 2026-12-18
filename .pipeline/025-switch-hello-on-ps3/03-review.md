---
verdict: APPROVE
round: 1
---
# Code review

Reviewed `git diff 8fcb17b -- . ':(exclude).pipeline/025-switch-hello-on-ps3'` plus the untracked files
(`apps/nxhello/`, `docs/images/nxhello-reference.png`, `docs/nxhello.md`, `tests/host/nx_console_test.c`,
`tests/switch-ps3-emulator/`, `tools/nxhello-reference.py`). Experiments ran in /scratch/rv025. `git status
--porcelain --ignored` was the same before and after every container run, so nothing was left in the repo.

## Lanes run again
All ran in the lanes container with `ps3dev-opt` at /opt and `devkitpro-opt` at /opt/devkitpro.
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/025-switch-hello-on-ps3/checks.sh` gives
  `ALL CHECKS PASSED`. This is the checks.sh in the working tree, which already compares the git status before and
  after the build, as the report's first deviation proposes.
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh` gives
  `PASS tests/switch-ps3-emulator/nxhello_frames` and `ps3-emulator lane: 1 passed, 0 failed`.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` gives `host lane: 1 passed, 0 failed`.
- host: `bash tools/host-lane.sh` gives `PASS /src/tests/host/nx_console_test.c` and
  `host lane: 23 passed, 0 failed`.
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` gives `ps3-emulator lane: 6 passed, 0 failed`.

## Plan conformance
- **Acceptance criteria met** (agent side):
  - The switch-ps3-emulator lane gives 1/0.
  - switch-host, host and ps3-emulator pass unchanged.
  - The no-volume build fails and names `devkitpro-opt` (checks §3).
  - The reference PNG and the check script are in place.
  - No libnx-built bytes are in the repo.
  - checks pass.
- **Still open:** the RPCS3 picture check on the Mac and the frame-time record (main session), and the real-PS3
  item (owner).
- **Triage items:** all present.
  - Shaders come from `apps/sprites/shaders`, not copied.
  - The atlas is uploaded once, and two 21,600-vertex buffers are used in turn.
  - `guest.c` is the only translation unit that includes the runtime.
  - checks §3 builds through wrapper folders.
  - The frame time is printed every 600 frames outside the test build.
  - `sysUtilCheckCallback` runs in both the running hook and the present hook.
  - The screen is a 1280x720 virtual screen.
  - The parser state persists between calls and is tested byte by byte and split.
  - `DEVKITPRO ?=`.
  - `build/gen` is under `$(CURDIR)`.
- **Deviations accepted:**
  - The `#define asm __asm__` around the PSL1GHT headers is scoped and undone. It leaves `-std=c11` unchanged and
    builds under `-Werror`.
  - `main.c` includes only the header `guest.h`, which type-checks the hooks.
  - The deferred wrap matches libnx and is tested, including no blank row after exactly 80 characters + `\n`.
  - Ignoring bytes >= 0x7f is documented and tested.
- **Out-of-scope changes:** none. checks §7 passes, and 023's and 024's tests (`tests/translator`,
  `tests/switch-host`, `tests/switch`) are unchanged since base.
- **Owner's checks:** the owner's result is empty, so the ticket stays In review. That does not block the verdict.

## What was probed (no defect found)
- **RSX buffer reuse vs flip timing.** `video_flip` (engine/ps3/video.c:203) waits for the previous flip to finish
  before it queues its own. `rt_nx_host_present` fills buffer `frames % 2` and then flips. So when frame n writes
  buffer n%2, `video_flip(n-1)` has already waited for flip n-2. Frame n-2's draw, the last reader of that buffer,
  is before its flip in the command stream, so it is done. Frame 1 writes the buffer frame 0 never used. Two buffers
  are enough. 016's counter uses the same scheme.
- **atexit path.** The guest's `main` returns into the runtime's `exit`, and then `done` runs. It prints the done
  line through PSL1GHT's `printf`, not through `rt_out`, so nothing reaches the console. It then clears
  `video_ready` before `video_finish`. `rt_nx_host_present` returns early when `!video_ready`, and no guest code runs
  after `exit` anyway. The `rt_fatal` and guest `exit()` paths also run `done`. The exit status is the guest's
  (`exit(x0 & 0xff)`). If setup fails, the program calls `sysProcessExit(1)` before `atexit` is registered.
- **Sysutil exit during the guest loop.** The callback sets `running = 0`. `appletMainLoop`'s hook polls the
  callback and returns 0, so the hello world leaves its `while`, calls `consoleExit` and returns, and then `exit`
  and `done` run. The present hook keeps flipping while the XMB is open, as the hello world loops every frame.
- **Console parser.** Probed on the host (`/scratch/rv025/probe.c`) with these inputs:
  - `ESC[H` and `ESC[;5H` (missing numbers become 1);
  - three parameters (the extra one is ignored);
  - a 20-digit number (capped at 9999, then clamped to row 45, with no int overflow);
  - `ESC[2;3f` (ignored);
  - 50 lines (scrolls correctly; rows 1 to 44 hold the last 44 lines);
  - a character at row 45, column 80 followed by one more character (wraps and scrolls);
  - TAB, BS, DEL and UTF-8 bytes (ignored).

  All match `console.h`. The host test asserts the grid and the cursor, not just that it ran.
- **Output hook coverage.** Every stdout write in `libc.c` and `runtime.c` is covered. A grep shows the only
  `fwrite`/`fputc` left are inside `c_write`/`c_putc`. puts, putchar, fputs, fputc, fwrite, printf, fprintf and
  vprintf go through `c_put`, then `c_write`. The `write` syscall on fd 1 calls `rt_out` after each successful
  chunk. stderr never goes to the hook. When `rt_out_hook` is NULL, `rt_out` is a no-op, so host output is
  byte-identical. switch-host and 023's tests pass unchanged.
- **Makefile.** Generation goes to `$(CURDIR)/build/gen`. The wrapper builds left `git status --ignored` unchanged.
  Building in place inside `apps/nxhello` is documented and lands in an ignored `build/`.
- **Reference PNG determinism.** `draw` gives byte-identical output to the committed PNG in the container (checks
  §4). It also does on macOS's Python (zlib 1.2.12).
- **The check's sample points test the text.** An all-black 1280x720 PNG fails with `13296 passed, 304 failed`.
  The 304 failures are the ink pixels of rows 1 and 2. A frame-999 drawing passes 13600/0, because the counter row
  is excluded as planned. `check` wrote no `__pycache__`.
- **No libnx-built bytes in the repo.** The untracked files are only sources, docs, the test and the PNG. The PNG
  holds only our font's pixels for the two lines and `frame 0`. checks §6 (`nxhello.c`/ELF/SELF/PKG/map, build
  folders, private words, emails) passes.
- **Byte order.** The console gets host bytes. Vertices and texels are written natively for the big-endian RSX, as
  in 012 and 016. Guest memory accesses in `nx.c` still go through `g_ld64`/`g_st64`.

## Findings
### nit: ESC inside an unfinished CSI sequence does not start a new one
- Where: `apps/nxhello/source/console.c:73`
- Failing scenario: `"ab\x1b[\x1b[4;1Hxy"` puts `ab4;1Hxy` on row 1. The second ESC is consumed and its `[`
  (0x5b) ends the CSI as a final byte, so `4;1H` prints as text. A VT terminal would abort the first CSI and move
  the cursor. The hello world never sends this, and the plan only asks that other sequences be consumed.
- Suggested fix (optional): in `STATE_CSI`, treat ESC as starting a new escape (`c->state = STATE_ESC`), and
  CAN/SUB (0x18/0x1a) as aborting.

### nit: `NXHELLO_TEST_FRAMES` is not a build dependency
- Where: `apps/nxhello/Makefile:56`
- Failing scenario: in one folder, `make` and then `NXHELLO_TEST_FRAMES=4 make` reuses the old `main.o`. The test
  build then never presses +. The lane and checks.sh always use fresh folders, so they are not affected.
- Suggested fix (optional): say in docs/nxhello.md to `make clean` between the two builds, or write the flag into a
  stamp file that `main.o` depends on.

### nit: the first frame-time window includes start-up
- Where: `apps/nxhello/source/main.c:148`
- Failing scenario: `last_flip` is taken before the guest starts. The first 600-frame average therefore also
  counts the 34 MiB arena calloc and the guest's set-up before the first flip, which inflates the first printed
  value slightly.
- Suggested fix (optional): record the frame time from the second window on, or reset `last_flip` at the first
  present.

## Verdict
APPROVE. There are no blockers or majors. The three nits are optional.
