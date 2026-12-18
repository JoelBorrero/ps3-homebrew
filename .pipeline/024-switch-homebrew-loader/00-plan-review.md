---
verdict: PLAN_CHANGES
round: 1
---
# 024 plan review (adversary, plan mode)

## What I verified
All of this ran in the lanes container (`ps3-homebrew-lanes`, `--platform linux/amd64`) on the owner's Mac, with the
`devkitpro-opt` volume mounted at `/opt/devkitpro` (`volume-subpath=devkitpro`) and nothing pulled. Experiments were in
a scratch folder outside the repo; nothing of them is in the repo.

- **Build.** A copy of `tests/switch/hello` built with plain `make` (`DEVKITPRO=/opt/devkitpro`, and also with a bare
  `PATH=/usr/bin:/bin`: `base_rules` finds the tools itself) in about 1.2 s. Built outside `/project`, the ELF is
  2,940,264 bytes with a different SHA-256 from 005's, and two builds in different folders have different build ids
  (`1a27536a…` and `7fe49c96…`): the debug paths change, the code does not.
- **What `main.o` calls** (`objdump -d build/main.o`), in order: `consoleInit`, `padConfigureInput(1, 0x1f)`,
  **`padInitializeWithMask(&pad, 0x100000001)`** (`padInitializeDefault` is an `NX_INLINE` macro around it),
  **`puts` twice** (GCC turned both plain `printf`s into `puts`), `appletMainLoop`, `padUpdate`, `printf` (the frame
  line only), `consoleUpdate`, `consoleExit`. **No call to `__aarch64_read_tp`**, no TLS access, no GOT load, no global
  read or write: the only data it touches are its own strings (`adrp`/`add`, PC-relative) and the `PadState` on its
  stack. `padGetButtonsDown` is inline (`NX_CONSTEXPR`): `ldp x0, x1, [sp, #72]` reads `buttons_cur` and
  `buttons_old` at `PadState` offsets 0x10 and 0x18, `bic`, then `tbnz w0, #10` (`HidNpadButton_Plus` = bit 10).
  `appletMainLoop`'s result is tested with `tbnz w0, #0`.
- **`PadState` in libnx 4.12.0** (`runtime/pad.h`): `u8 id_mask, active_id_mask; bool read_handheld,
  active_handheld; u32 style_set, attributes; u64 buttons_cur, buttons_old; HidAnalogStickState sticks[2];
  u32 gc_triggers[2]` - so the offsets above match.
- **Nothing of crt0 or `__libnx_init` is read by `main.o`**: no globals, no `__system_argc/argv`, no TLS.
- **023's map reader on devkitA64's map:** `read_map` parses `build/hello.map` (1,120 entries). With 023's
  `is_program_file` unchanged, the program's own entries are only `main.o`'s: `.text.startup.main` 0x180+0xa0,
  `.rodata.str1.8` 0x22100+0x27d, `.eh_frame` and debug sections. crt0 is `libnx.a(switch_crt0.o)`, an archive member,
  so 023's rule already leaves it out; `main.o` is the only input file not under `/opt/devkitpro/`. Every callee has
  exactly one symbol at its address (`consoleInit` 0x4a40, `padInitializeWithMask` 0x36c0, `puts` 0x14040, `printf`
  0x124a0, ...).
- **Relocations:** 17 RELR entries, 387 locations, first entry an address; `DT_RELASZ` 0, no `DT_JMPREL`. The
  locations are in `.init_array` (1), `.fini_array` (1), `.data.rel.ro` (27), `.got` (70) and `.data` (288; 256 of them
  newlib's `__malloc_av_`). **None is in a section of `main.o`**, so no word the translated code reads is relocated.
  The image's `readelf -rW` (binutils 2.45.1) decodes RELR into one address per location.
- **TLS:** there is **no `PT_TLS` program header** (4 headers: 3 `LOAD` and `DYNAMIC`); `.tbss` is 0x410, `.main.tls`
  0x410 at 0x32750. `__aarch64_read_tp` is `mrs x0, tpidrro_el0; ldr x0, [x0, #504]; ret` (libnx's ThreadVars), not
  the TP-plus-16 layout the plan describes.
- **Arena:** with base 0x10000000 the runtime's arena starts at the lowest segment (0x10000000), so the span is about
  0x33000 + 32 MiB heap + 64 KiB + 1 MiB stack, about 34 MiB, under `RT_MAX_SPAN` (192 MiB). 4 KiB alignment of the base
  keeps `adrp` right.
- **checks.sh section 3, RELA variant:** the link works and gives `DT_RELASZ` 9288, `RELACOUNT` 387 (the user's
  `-z nopack-relative-relocs` comes after the specs' `-z pack-relative-relocs`) - but only with `DEVKITPRO` exported:
  `switch.specs` reads `%:getenv(DEVKITPRO ...)`, and without it gcc stops with "environment variable 'DEVKITPRO' not
  defined". `aarch64-linux-gnu-gcc` (for the static check) is in the container.
- **Expected output:** with `buttons_cur` 0 on `padUpdate` calls 1-3 and Plus on call 4, the loop prints frames 0, 1, 2
  and breaks on the 4th iteration; `puts` adds the two newlines. The planned bytes are right, and `rt_start`'s exit path
  flushes stdout, so the final line without a newline is written.

## Findings

### 1. major - Decision 2 / Acceptance: the host lane becomes unrunnable without devkitPro's volume
`xlat_nxhello` goes into `tests/host`, and the plan says it fails (never skips) without the volume. The host lane is
the lane almost every ticket names (`lanes: host`), and 005 recorded that a cloud session cannot get devkitA64 at all.
From this ticket on, every engine-track ticket's "host lane: n passed, 0 failed" is impossible in a cloud session, and
on any machine without the volume - a cost the plan does not state and the owner has not agreed to. **Fix:** keep the
host lane's dependencies as they are. Either put libnx tests in their own folder run by the same script
(`HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`, named as its own lane in `AGENTS.md`'s table, e.g.
`switch-host`, and in this plan's `lanes:`), or get the owner's explicit decision recorded in `AGENTS.md` that the host
lane needs the volume everywhere. The first keeps "never skip" intact without blocking other tickets. Adjust
checks.sh section 2 (counts, the no-volume run) to match.

### 2. major - Acceptance "a refused input ... each exit 1" / checks.sh section 3: wrong exit status
`recomp.py`'s `main` returns **2** for every `RecompError` (and `PlainError`), and `docs/translator.md` ("The
translator exits 2 with `recomp: <file>: <reason>`") documents that. checks.sh tests `test "$?" = 1` for both the
static ELF and the RELA ELF. An implementer who follows the existing convention fails the check; one who follows the
check breaks the documented convention for one option. **Fix:** say exit 2 with `recomp: <file>: <reason>` in the
acceptance criterion and in both checks, and grep the message (e.g. `ET_DYN`, `RELA`) so a crash for another reason
does not pass.

### 3. major - Decision 4 "TLS": built on two wrong premises
`main.o` never calls `__aarch64_read_tp` (measured), and the ELF has no TLS segment to take the size from. libnx's
`__aarch64_read_tp` also does not use a "16-byte thread pointer offset": it loads `[tpidrro_el0 + 504]` (ThreadVars).
An implementer who follows the decision either refuses the ELF ("no TLS segment") or writes an untested wrapper with a
made-up layout. **Fix:** drop the TLS hook and `__aarch64_read_tp` from `NX_LIB`; with 023's rule a future program that
calls it stops with "library function __aarch64_read_tp ... is not replaced", which is the right behaviour until a
ticket needs TLS. Update decision 5's expected set to the measured one: `consoleInit`, `consoleUpdate`, `consoleExit`,
`padConfigureInput`, `padInitializeWithMask`, `padUpdate`, `appletMainLoop`, plus 023's `puts` and `printf`.

### 4. major - Decisions 4 and Acceptance: the relocations are never checked
The ticket row says the ELF "loads (segments and relocations)". Every RELR location is in libnx or newlib data that the
translated `main` never reads (measured above), so a RELR decoder that is off by one word, skips bitmaps, or adds the
base twice still passes every check. **Fix:** add a listing, e.g. `--relocs <elf> --nx-map <map>`, that prints each
relocated location and its new value (link value + base), and a check that its addresses equal the "Address" column of
`aarch64-none-elf-readelf -rW hello.elf` (387 lines) and that each value is the original word + 0x10000000. Also say in
decision 4 whether relocation happens before or after 023's dropping of library bytes (a dropped, zeroed word plus B is
a bogus pointer); "before, then drop" or "only kept bytes" both work, but pick one.

### 5. minor - checks.sh section 3: the RELA link depends on the caller's environment
The second link runs without `DEVKITPRO` in its environment (only `make` gets it), so it works only when the caller
exported `DEVKITPRO`; otherwise it reports "could not link the RELA variant (checks.sh needs fixing)". **Fix:** prefix
that `gcc` call with `DEVKITPRO=/opt/devkitpro` as the `make` above it is. It could also reuse `$L/g/build/main.o`
instead of a second full build.

### 6. minor - Decision 2: the `generate.sh` rule needs a working directory and a timeout
"run first as `bash generate.sh <out dir>`" does not say the working directory, and `generate.sh` copies
`tests/switch/hello` by a path; checks.sh runs it from the repo root, the lane may not. A hung `make` or `recomp` also
hangs the lane (only the program run has `HOST_TIMEOUT`). **Fix:** state that the lane runs it from the repo root (or
that `generate.sh` finds the repo from its own path, quoting it - the repo path has spaces) and under
`timeout -k 5 <n>`; `FAIL <test> (generate)` on a timeout too.

### 7. minor - Decision 4 "Entry" vs the runtime
`rt_start` sets x0 = 1 and x1 = an argv in the heap; the plan wants `main(0, 0)`. Name how (a field in `rt_program` or
a second start function) so `libc.c`'s existing tests stay byte-for-byte unchanged. Also `padInitializeWithMask`'s
wrapper should zero the guest `PadState` (libnx does) rather than rely on the arena being zeroed.

### 8. minor - Decision 1 / docs: "byte-identical to 005's" does not hold for the lane build
`generate.sh` builds in a temporary folder, not at `/project`, so the ELF differs from 005's SHA-256 and its build id
changes each run; if the build-id note's bytes are emitted, the generated C differs from run to run (the output does
not). Say so in the docs, or build in a fixed path; do not claim the lane's ELF matches 005's hash.

### 9. nit - Decision 4 "own objects ... by path prefix /opt/devkitpro/"
023's `is_program_file` already leaves out crt0 (an archive member) and gives exactly `main.o` on this map; the
prefix rule is redundant, and a hard-coded `/opt/devkitpro/` disagrees with "not under `$DEVKITPRO`". Either drop it
or use the `DEVKITPRO` path the build used.

### 10. nit - Decision 5 `consoleInit`'s `PrintConsole` block
`main` ignores `consoleInit`'s result; any non-zero guest pointer (or 0) works. The `PrintConsole` size needs no
measurement.

## Scope
One ticket: the volume script, a lane hook, `--nx-map` (mostly 023's code with a base and RELR) and seven small
wrappers. With TLS dropped (finding 3) it is smaller than 023. `tools/devkitpro-volume.sh` cannot run in the lanes
container (no Docker there); checks.sh only greps it, so the implementation report should record one real run on the
Mac (the volume already exists; say what the script does when it does).

## Verdict
PLAN_CHANGES: findings 1 to 4. The measured facts above (calls, `PadState` offsets, no globals or TLS in `main.o`, map
parsing, RELR locations, arena size, expected bytes) support the rest of the plan.
