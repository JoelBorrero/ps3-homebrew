---
status: done
base_sha: 8fcb17b
rounds: 1 of 3
---
# 025: Switch hello world on PS3

**Goal:** the hello world 024 translates runs on the PS3 as a PSL1GHT program: its console text is drawn with the
engine's 8x8 font, START stands in for the Switch's +, and + exits as the source says. The C is generated while the
program is built and never committed.

## What changed
- **Runtime:** four host hooks (`rt_nx_host_buttons`, `_running`, `_present`, `_exit`) that `nx.c`'s wrappers call,
  with 024's scripted behaviour as the default unless `RT_NX_HOST_HOOKS` is defined; `rt_out_hook`, NULL by default,
  fed by every guest stdout write (the `write` call and 023's output wrappers). Host output is unchanged.
- **`apps/nxhello`** ("Switch Hello", HBKR00025): `guest.c` alone includes the runtime and the generated C (its
  `main` renamed); `main.c` sets up video, pad, sysutil and an `atexit` clean-up and defines the hooks (START is +);
  `draw.c` draws an 80x45 text grid with `apps/sprites`' shaders, an atlas uploaded once and two vertex buffers used
  in turn; `console.c` parses text, `\n`, `\r`, wrap, scroll and `ESC[row;colH`. The Makefile runs 024's
  `generate.sh` into `$(CURDIR)/build/gen` and needs devkitPro (`DEVKITPRO ?= /opt/devkitpro`).
- **Tests:** `tests/host/nx_console_test.c`; a new lane `switch-ps3-emulator` with
  `tests/switch-ps3-emulator/nxhello_frames` (RPCS3 headless; + pressed from the 4th frame).
- **Tools and docs:** `tools/nxhello-reference.py` (draw/check), `docs/images/nxhello-reference.png`,
  `docs/nxhello.md`, "Host hooks (025)" in `docs/translator.md`, the lane row in `AGENTS.md`.

## Decisions
- A separate emulator lane, so the `ps3-emulator` lane never needs devkitPro (as 024 did for `host`).
- PSL1GHT headers that use the GNU `asm` keyword are wrapped in `#define asm __asm__` under `-std=c11`.
- Nothing from a libnx build (generated C, SELF, PKG) is committed; the reference image holds only our font's pixels.

## Deferred
- First frame-time window, `check`'s one-pixel and non-720p limits, real PS3 (`backlog.md`).

## Lanes and results
- switch-ps3-emulator 1 passed; switch-host 1 passed; host 23 passed; ps3-emulator 6 passed.
- `checks.sh`: ALL CHECKS PASSED (implementer with a fix to the script, adversary, main session after triage).

## Owner's checks and results
- RPCS3 on the owner's Mac (run by the main session): installed as a package; screenshot 13600 of 13600 samples;
  the counter counts; START exits ("done after 180980 frames"); median frame time 20.3 ms.
- Real PS3: not run (HEN question).

## Plan doc update
The Claude Docs connector refused access from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`): Status board: 025 Done. "Where we are": 025 added with a sentence; "Done":
020 to 025, 025 with checks in RPCS3; "Next": 017 once 013 is closed, and 026, which also needs 013. The changes
listed in 005's, 016's, 020's to 024's summaries are also still to make.
