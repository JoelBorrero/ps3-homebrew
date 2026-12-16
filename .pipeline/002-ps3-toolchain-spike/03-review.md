---
verdict: APPROVE
round: 1
---
# Code review

## Lanes run again
- none (`lanes: none`). Plan check script: `bash .pipeline/002-ps3-toolchain-spike/checks.sh` -> real final output `ALL CHECKS PASSED` (exit 0), run by me in this container with a fresh download into temporary prefixes.
- Reviewed exactly the two commands from the brief. `git status` shows only the in-scope files (README, AGENTS.md, third-party.md modified; `docs/toolchain.md` and `tools/` new). No build output, SDK, Cg or PSL1GHT files in the repo.

## Plan conformance
- Acceptance criteria met: host guard comes first, tag and both sums pinned, `curl -fsSL -o` into `mktemp -d`, `sha256sum` before unpack, stamp written into the staged folder before the `mv`, `trap` removes temp and stage, an unstamped `ps3dev/` or `cg/` stops and names the folder (it never deletes), second run prints both skip lines with no network (check 2b), env script works under `set -u`, `build-sample.sh` prints the four lines and the second run exits 0, doc headings, rows and type table match the compiler. The AGENTS.md section is 3 lines and does not claim the environment runs setup. README step 1 has the `-u` push line.
- Facts I checked against the real files: `/opt/ps3dev/build.txt` has the PSL1GHT line `17aa4365...` (the doc's "the SDK's own" is true); the Cg `license.txt` says what the doc says (use, reproduce, distribute; unmodified compiler and runtime binaries; no reverse engineering; nothing about compiled output); the ps3dev repo clone has no LICENSE file (the row says so, true); `ppu-gcc` 13.2.0; the toolchain.md "no library was missing" claim holds for the final tool set (`cgfxcat`, the only user of libGLU, is no longer scanned).
- Out-of-scope changes: none.
- Owner's checks: none.

## Findings
### [minor] The soname-to-package map misses libraries the SDK tools really need, and an unknown soname aborts the whole setup
- Where: `tools/ps3dev-setup.sh:99-115`
- Failing scenario: I ran `ldd` over the scanned files. They need `libcrypto.so.3` (`make_self`, `make_sprx`, `make_self_npdrm`, `package_finalize`), `libelf.so.1` (`sprxlinker`), `libncursesw.so.6` and `libpython3.12.so.1.0` (both only `ppu-gdb`). None is in the map (the map has `libncurses.so.6`, which no tool asks for). On a container image that lacks any of them, `ldd` reports it missing and setup dies at line 115 with "no package for it" before installing anything, even for `libpython3.12` that only gdb needs and that the build never uses. Package names differ across Ubuntu releases too (`libelf1t64`, `libpython3.12t64` on 24.04). The implementer's own report says only libGLU was ever exercised, so the apt branch is untested. It cannot mask a problem on a fresh container for libs that are mapped, but a missing unmapped one is a hard stop.
- Suggested fix: add `libcrypto.so.3`, `libelf.so.1`, `libncursesw.so.6`; limit the scan to the tools the recipe uses (`make_self`, `sprxlinker`, `cgcomp`, `ppu-gcc` and its `cc1`, `cgc`) or make an unmapped soname for gdb a warning; and test the apt branch once (for example with a fake `ldd` and a fake `apt-get` in `checks.sh`).

### [minor] `pipefail` plus a missing directory makes the scan abort silently
- Where: `tools/ps3dev-setup.sh:90-95`
- Failing scenario: `find "$sdkdir/bin" "$sdkdir/ppu/bin" "$sdkdir/ppu/libexec" ... 2> /dev/null` exits 1 if any listed directory is absent. Under `set -euo pipefail` the `$(...)` returns non-zero and `missing=$(...)` kills the script with no message (I reproduced the pattern: exit 1, nothing printed). A future nightly that moves `ppu/libexec` makes setup fail silently after the download, with the staged folder removed by the trap. The same happens if the last `ldd` (the `cgc` entry) returns non-zero.
- Suggested fix: append `|| true` inside the substitution, or loop over directories that exist, and keep the `die` for a real "no `ppu-gcc`" case.

### [minor] The SDK's third-party row understates its licences
- Where: `docs/third-party.md` (ps3dev row)
- Failing scenario: the row says the parts are GCC/binutils/GDB (GPL) or PSL1GHT (MIT). The SDK also ships `portlibs` (SDL, curl, cairo, FLAC, mbedtls and more). For example `portlibs/ppu/include/mbedtls/LICENSE` says Apache-2.0 OR GPL-2.0-or-later. A later ticket that links a portlib reads the row and assumes MIT or GPL. Nothing is in the repo, so this is not a distribution problem now.
- Suggested fix: add "plus `portlibs` (many libraries, each with its own licence; check before linking one)".

### [minor] `build-sample.sh` trusts any `ppu-gcc` already on `PATH` and skips the env script
- Where: `tools/build-sample.sh:152-155`
- Failing scenario: a shell where `ppu-gcc` is on `PATH` but `PSL1GHT` is unset or points elsewhere (for example a session that added only `ppu/bin`): the script skips sourcing, then `make` fails inside the sample on the missing `ppu_rules` with no hint. Also, `cgcomp` could not find `libCg.so` if `LD_LIBRARY_PATH` was not set.
- Suggested fix: always `source ps3dev-env.sh` (it is idempotent for the pins), or test `PSL1GHT` and `LD_LIBRARY_PATH` too and print "source tools/ps3dev-env.sh".

### [nit] Smaller points
- `tools/ps3dev-setup.sh:69,78`: run as root, `tar -x` restores the archive's owner ids on files in `/opt`. `--no-same-owner` avoids odd owners.
- `tools/ps3dev-setup.sh:31`: a dangling symlink at `$PREFIX/ps3dev` passes `-e`, so the `mv` moves the stage inside the link target or fails; `-e || -L` would catch it. A `kill -9` leaves `.ps3dev-stage.*` in the prefix (the check only covers normal failure paths).
- `tools/build-sample.sh:162-165`: reuse accepts a clone at the right commit with a modified tree. Fine for a spike, say so in the doc if it matters.
- A work folder or prefix containing a space or colon is not supported by the sample Makefiles or by `LD_LIBRARY_PATH`; the scripts quote correctly but neither script nor doc says so.
- `docs/toolchain.md:100-103`: the "prints to the TTY" sample list comes from grepping sources, not from running (the report says so; the doc says "by their sources"). Acceptable, not evidence of runtime behaviour. No claim about RPCS3 or a real PS3 is made.
- `docs/toolchain.md:66-68`: the Apple silicon paragraph is explicitly unverified. Good.
