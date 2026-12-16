---
verdict: PLAN_CHANGES
round: 1
---
# 002 plan review (adversary, plan mode)

Read: `AGENTS.md`, `.pipeline/README.md`, the 002 row and rules in `docs/plan.md`, `01-plan.md`, `checks.sh`, and the PSL1GHT clone at `17aa436` (`ppu_rules`, `base_rules`, `data_rules`, `samples/graphics/rsxtest/Makefile`, `.github/workflows/build.yml`, `tools/`). `bash -n` on `checks.sh` is fine. HEAD requests re-checked: the SDK asset gives 302 to `release-assets.githubusercontent.com`, then 200 with Content-Length 300304545; the Cg tarball gives 200 with content-length 24829131. The host is x86_64, and `uname -m` there agrees with the plan's host guard.

What holds up (verified against the clone):
- The ELF header bytes are right. `head -c 6` gives `7f45 4c46 02 02` (64-bit, big-endian), and `e_machine` at offset 18 is `0x0015`, PowerPC64.
- The output places are right. In `samples/graphics/rsxtest/Makefile`, `OUTPUT := $(CURDIR)/$(TARGET)` is exported by the outer make and TARGET is `rsxtest`. So `rsxtest.elf`, `.self` and `.pkg` land in the sample folder, and `ppu_rules` `%.pkg` writes `$@` there. The inner make runs inside `build/`, so `%.vpo: %.vcg` (ppu_rules:167) puts `.vpo` and `.fpo` in `build/`. The plan's paths in check 5 are correct.
- The pkg step needs no Python. `tools/Makefile` `all` and `install` do not list `tools/ps3py` at all. `PKG` and `SFO` are the C programs from `tools/sfo_pkg`, which also installs `ICON0.PNG` and `sfo.xml` to `$PS3DEV/bin`. The plan's "pkg tools may need Python modules" edge case is unfounded. This is good news, because the legacy `pkg.py` does an unconditional `import pkgcrypt` of a prebuilt C extension, and this container has Python 3.13.
- `cgcomp` does `dlopen("libCg.so")` (`tools/cgcomp/source/main.cpp:86`) and returns false if it is missing. So `LD_LIBRARY_PATH` must point at `<cg>/usr/lib64`. CI confirms the path (`build.yml`, Install NVIDIA Cg Toolkit).
- `tools/ps3dev-setup.sh` is not caught by the no-binaries regex. I ran the regex on `tools/ps3dev-setup.sh` and `docs/ps3dev-notes.md`, and neither matches. Only a directory component named `ps3dev/`, `cg/` or `psl1ght/` matches.
- Check 2's dead proxy does cut off GitHub and NVIDIA here. `NO_PROXY` lists neither, and there is no direct egress.

## Findings

### F1 (major) Which PSL1GHT the sample builds against is undecided, and "build PSL1GHT first" breaks the recipe
Plan: "Acceptance criteria", `tools/build-sample.sh` bullet; `tools/ps3dev-env.sh` bullet.
Evidence: `rsxtest/Makefile` includes `$(PSL1GHT)/ppu_rules`. `ppu_rules` takes the headers and libs from `$(PSL1GHT)/ppu/include` and `$(PSL1GHT)/ppu/lib`. Those exist only in an installed tree. In `build.yml` CI sets `PSL1GHT=$PS3DEV`, so the samples build against the SDK's bundled PSL1GHT. Only the later `make install` replaces it with the checkout's build. The plan says the env script sets `PSL1GHT` but not to what, and it pins a separate PSL1GHT commit for the clone.
Failing scenario:
1. If `PSL1GHT` points at the clone (the obvious reading of "fetches PSL1GHT at a pinned commit"), `ppu/include` and `ppu/lib` are absent and the build fails with a missing `rsx/rsx.h`.
2. If `PSL1GHT` points at the SDK, the sample source is from `17aa436` but the headers and `libgcm_sys` are whatever the `nightly-2026-12-16` bundle holds. Nothing records which commit that is, so an API skew could fail the build.
3. If the script falls back to "build PSL1GHT first", it runs `make install` into `/opt/ps3dev`. That needs autoconf, libelf, gmp and ssl dev packages (the CI list) and mutates the shared SDK. After that the install no longer matches the pinned SHA-256, and a second setup run would not know it.
Suggested change:
- State that `PSL1GHT=$PS3DEV` (the bundled one) is the default, as in CI, and that the clone supplies only the sample sources.
- Have the first build record whether the bundle and the pinned commit agree. For example, build with the bundle and report any header mismatch.
- If a source build of PSL1GHT is needed, install it into a private prefix under the workdir (`PS3DEV` stays read-only, `PSL1GHT=<workdir>/psl1ght-install`), never into `/opt/ps3dev`.
- Say in the plan that the plan stops and reports if neither works.

### F2 (major) Check 2 does not test its criteria
Plan: "Acceptance criteria" first bullet, check 2; `checks.sh:23-30`.
Evidence:
- The criterion says a second run "takes under 10 seconds" and "skips the downloads". The check measures no time, so a 3-minute second run passes.
- It only requires exit 0 with `HTTPS_PROXY` dead. A script that tries `curl` or `apt-get update`, tolerates the failure and carries on (`|| true`, or `set +e` around a freshness check) passes while still touching the network.
- Run in the implementer's own session, `setup1` is already a skip run, because the SDK is installed from step 1. The download, SHA-256 verify, unpack and Cg paths are never run by the check, and neither is the mismatch path ("leave nothing half-installed, exit non-zero").
- "Fails with a clear message on hosts other than Linux x86-64" has no check at all.
- A failed or killed first unpack that leaves `/opt/ps3dev` half-extracted makes a later run skip, if the skip test is "directory exists". The plan names no completion marker.
- `apt-get install` of already-installed packages needs no network, but `apt-get update` does. The plan does not say the second run skips apt when `dpkg -s` already shows the packages.
Failing scenario: a script that re-downloads every run, taking 120 s, or one that skips an incomplete install, passes `ALL CHECKS PASSED`.
Suggested change:
- Let the scripts take overrides (`PS3DEV_PREFIX`, `CG_PREFIX`, or an env var for the install root) so the check can do a real cold install into a scratch dir and a second run into the same dir.
- Time the second run with `SECONDS` or `date +%s` and fail at 10 s or more.
- Put `curl`, `wget`, `apt-get` and `git` shims first on `PATH` for the second run. They log to a file and exit 1, and the check asserts the log is empty.
- Test a tampered SHA by pointing the script at a small local file or `file://` URL with a wrong sum, and expect non-zero and no leftover install dir.
- Use a completion stamp (tag plus both sums) written last and tested by the skip logic.
- Test the host guard with a `uname` shim.
If a cold download cannot run in a check, say so in the plan and move those items to "Checks for the owner" or the report.

### F3 (major) Check 9 prints the matched lines, so personal data could be copied into the public repo
Plan: check 9; `checks.sh:94-95`.
Evidence: `hits=$(grep -rniEf "$WORDS" ...)` then `bad "personal data: $hits"`. The matching line, including the personal word, goes to stdout. The implementer pastes check output into `02-impl-report.md`, and README rule "push the ticket's files after each step" pushes that folder to the public repo.
Failing scenario: the check fails once on a real hit, and the implementer pastes the failing run into the report. The personal string is now in a pushed commit, in exactly the place the check exists to protect.
Suggested change: use `grep -rliEf` (file names only) and print counts, never the content. Also tell the implementer in the plan not to paste check output verbatim into the report.
Related, minor: `WORDS` is hard-coded to this session's scratchpad. A different session, or the owner re-running the check, fails check 9 permanently. Allow an override (`PRIVATE_WORDS=...`) and say in the plan which sessions have the list.

### F4 (major) The environment setup script can make every new session fail to start
Plan: "Checks for the owner" last sentence; "Acceptance criteria" `AGENTS.md` bullet.
Evidence: from the tool description of the environment setup script, a failing script stops the session from starting. It runs as root on every fresh container, from the directory above the repo checkouts, after the checkouts. The plan has the setup script download about 325 MB (SDK 300,304,545 bytes plus Cg 24,829,131) on each fresh container, and it depends on:
- a pre-release nightly asset that `ps3dev/ps3dev` can rotate or delete,
- NVIDIA's old download host,
- the owner's allowlist staying as it is.
Failing scenarios:
1. The nightly tag is deleted, and every new session in the PS3 homebrew environment dies before Claude starts.
2. A session on a branch or `main` without `tools/ps3dev-setup.sh` (any branch that predates 002's merge) fails at "no such file".
3. The 100 lines of 200 bytes limit means the saved script can only be a thin wrapper, so the real logic must handle both cases.
Suggested change:
- The plan should require the setup script to be safe as a start-up hook. It should be a wrapper that does nothing and exits 0 when `tools/ps3dev-setup.sh` is missing. It should print a loud warning and exit 0 on a download or checksum failure when called with a `--session-start` flag. It should exit non-zero only when run by hand or by `checks.sh`.
- Record the pinned nightly's availability risk in `docs/toolchain.md`.
- Say that the tag can disappear and what then (a new pin, a re-pinned sum and a new `Versions` row), or note a fallback host, if there is one.
- `AGENTS.md` should say "if `/opt/ps3dev` is missing, run `tools/ps3dev-setup.sh`" rather than "the environment runs it at start". Today that claim is false until the owner approves the card at close, and false if the owner declines.

### F5 (major) The plan's "Done when" coverage has gaps
Plan: Goal, "Acceptance criteria", `docs/toolchain.md` bullet; check 6.
Evidence, row 002 of `docs/plan.md`: "the hosts the environment must allow (added with your OK)".
- `Hosts` must say which hosts were added with the owner's OK and which are default-allowed. The plan only says the two GitHub hosts are "both allowed" and the NVIDIA host is allowed since the owner approved the environment. Nothing records this as evidence. The `git clone` of PSL1GHT also needs `github.com`, and `apt-get` needs the distro mirror. Check 6 greps only two of these hosts plus the tag. `github.com` and the apt hosts are not required, and "whether allowed by default" is not checked at all.
- "the recipe is saved where new sessions get it": the plan proposes the env setup script only "at close", as an owner approval card, with no check, and describes `AGENTS.md` as saying it runs at start (see F4). The criterion should be satisfied by something that does not depend on the card: `AGENTS.md` plus `docs/toolchain.md`. The plan-doc 002 row is updated at close and is not checkable here.
- `Versions` must also list the PSL1GHT commit and Cg 3.1 plus both sums. Check 6 verifies none of them, so the sums in the doc could differ from those in the script.
- `Type sizes` requires rows for `int`, `long long` and `size_t`, but check 6 verifies only `pointer`, `long` and byte order.
Failing scenario: the doc passes check 6 with a missing `github.com` row, a wrong sum and a wrong `size_t`.
Suggested change: extend check 6 to compare each `sha256` in `docs/toolchain.md` with the script's pinned sums, and the PSL1GHT SHA against `build-sample.sh`. Check the remaining five type rows from the same `-dM` output. Require `github.com` and the apt host. Add the "added with the owner's OK" wording to `Hosts` (a column).

### F6 (minor) Type sizes: how they are read
Plan: Edge cases ("never from memory"), check 6; `checks.sh:64-68`.
Evidence: `ppu-gcc -dM -E -` reports the default ABI of the compiler. Samples are built with `-mcpu=cell $(MACHDEP)` and `-mhard-float`, which do not change data sizes, so the macros are fine. But the plan's example row `| pointer | 8 bytes |` is a guess: the PS3 PPU ABI is 64-bit registers with an ELF64 container, and the pointer size must be read, not assumed. The check does read the real value and compares, so it is sound.
Gaps:
- If `ppu-gcc` fails, `P` and `G` are empty. The failure message says "pointer row is not ' bytes'", which hides the real cause.
- `-dM` reports only what the preprocessor knows. A compiled `_Static_assert` or a printf-free `sizeof` test compiled with `ppu-gcc -c`, checked with `readelf`, would be better evidence for `size_t`.
Suggested change: guard with a clear message when `m` is empty, and compile a tiny `sizeof` probe (to an object file, with `-S` or `-c`) instead of relying on macros only for `size_t`, `long long` and `int`. Record `ppu-gcc --version` in the doc.

### F7 (minor) Check 5 can pass with empty or wrong outputs
Plan: check 5; `checks.sh:43-51`.
- `.self`, `.pkg` are tested with `test -s` only. A 1-byte file passes. Check the magics: PKG starts with `7f 50 4b 47`, and the SELF with `53 43 45 00` ("SCE\0"). Both are real for these tools (`make_self`, `pkg` C tool), but verify them on the first run before pinning them in the check.
- `find ... -name '*.vpo' | grep -q .` accepts zero-byte shader output. Use `-size +0c`, and also check `rsxtest.elf` size is plausibly more than a few KB.
- The ELF test passes on the stripped copy only if the right file is read: the `.elf` in the sample dir is the unstripped one, which is what the check reads. Fine.
- The criterion says the script "prints the elapsed time" and the doc records it: neither is checked. `grep -qiE 'elapsed|seconds' "$L/build.log"` is enough for the first.
- `source tools/ps3dev-env.sh` runs under `set -u` in the check's subshell (the `set -u` is inherited by subshells and sourced files). An env script that expands `$LD_LIBRARY_PATH` unguarded fails. Say that the env script must work under `set -u` and not call `exit` or `set -e`.

### F8 (minor) Check 9 does not cover what its message says
Plan: check 9; `checks.sh:101-103`.
- `git ls-files --others --exclude-standard` omits ignored files. `.gitignore` already ignores `build/`, `*.o`, `*.a`, `*.elf`, `*.self`, `*.pkg`, `*.sprx`. So "waiting to be added" never sees those, and `git add -f` would bypass the guard in a later step. The tracked half works (`git ls-files`). That is acceptable given `.gitignore`, but the message "or waiting to be added" overpromises. Run `git status --ignored --short` over the repo (outside `.git`) too, and flag anything under `tools/`, `docs/` or the repo root that is ignored and not a known pattern.
- Missing from the pattern: `.map` (the sample links with `-Wl,-Map,...`, which writes `rsxtest.elf.map` into the build dir), `.sfo`, `.rap`, `.PNG`/`ICON0` copies, `cgc`, `.zip`, `.xz`, `.bz2`, `.tar`. The build is done in a temp dir, so risk is low.
- The email regex matches anything shaped like an address (a name, an at sign, a domain). `docs/toolchain.md` is likely to mention something like an SSH clone address for GitHub or `noreply@...`, or an apt line, and would then fail. It currently finds nothing in the repo. Say what is allowed.

### F9 (minor) Cg install layout and dependencies
Plan: `tools/ps3dev-setup.sh` bullet, `ps3dev-env.sh` bullet, edge case "shared libraries".
- The Cg tarball unpacks to `usr/...`. The plan says "Cg to `/opt/cg`" without the layout. The env script must set `LD_LIBRARY_PATH=/opt/cg/usr/lib64` (as CI does). Setting a global `LD_LIBRARY_PATH` also leaks into `git`, `curl` and `make` run from the same shell. A smaller option is a `cgcomp` wrapper or setting it only in `build-sample.sh`, but the plan's check 4 expects `cgcomp` on `PATH`, so keep the plain version and mention it in the doc.
- The plan never says which apt packages the prebuilt tools need. The CI list for the bundled SDK is in `build.yml` (autoconf ... libgmp-dev libssl-dev). Those are for building PSL1GHT, not for running the SDK. The runtime set should come from `ldd` over `ppu-gcc`, `cc1`, `ld`, `make_self`, `pkg`, `cgcomp`, `cgc`, recorded in `docs/toolchain.md`. Check 4 runs only `ppu-gcc --version`, so a missing `cc1` library shows up only in check 5. That is acceptable, but the doc must list what was needed, not what was guessed.
- `cgcomp` returns false when `libCg.so` is missing (main.cpp:89), so the failure shows as a message and a missing `.vpo`. The check does catch it via the `.vpo`.
- Python is not needed (see above). Drop it from the edge case, or say it was checked and not needed.

### F10 (minor) Disk, time, and reruns
Plan: edge cases "Disk", "Re-running".
- Disk: 60 GB is free here, so no risk, but installed size is unknown. Record it with `du -sh /opt/ps3dev /opt/cg`. Extract to a temp dir next to the target and `mv` into place, so a failed unpack never leaves a partial `/opt/ps3dev`.
- The plan keeps the tarballs only until unpacked. Say they go to a temp dir that is removed even on failure (`trap`).
- Build time depends on `make -j`. Record `nproc` and whether `-j` was used.
- `build-sample.sh <workdir>` on a used workdir: say whether it re-fetches, resets the clone to the pinned commit and runs `make clean`, or fails clearly. "Either" is untestable.
- Fetching a pinned commit needs `git fetch --depth 1 origin <full-sha>` (GitHub allows it) rather than `clone` then `checkout` of a short SHA. Pin the 40-character SHA (`17aa4365e5697663491f524bab9027ffa03ff74c`), not `17aa436`.

### F11 (minor) What 003 will need from 002
Plan: not covered.
003 needs a built, runnable artifact and a way to get a TTY line out of RPCS3.
- `rsxtest` draws graphics and prints nothing useful headlessly. 002 should record which sample under `samples/` prints to the console (a hello-style sample with `printf`/`sysLv2` output), and `build-sample.sh` should take an optional sample path (default `samples/graphics/rsxtest`), so 003 builds a TTY sample with the same script.
- The build output paths (where `.elf`, `.self`, `.pkg` and `.fake.self` land) should be printed by the script and written in the doc. The checks delete the temp directory at the end, so there is no artifact left for 003 unless the script says where to rebuild it. The `.fake.self` and `.gnpdrm.pkg` also come out of the `pkg` rule: say what each is for.
- Record the SDK's GCC version, `make` version, and whether `spu-gcc` is present.
- Record the Mac story concretely: the nightly has a macOS ARM64 asset (planner-verified), `cgcomp` there needs an x86-64 Cg, and CI's compiled-shader artifact (build.yml, "Collect compiled shaders") needs the API or a login and is not reachable here. `docs/plan.md` risk row says "fallback: compile ours in an x86-64 container and commit them". The plan should say whether our compiled `.vpo`/`.fpo` may be committed (output of our own shaders, but compiled by NVIDIA's compiler: check the Cg licence text before the doc says yes).

### F12 (nit) Third-party rows
Plan: `docs/third-party.md` bullet, check 7.
- `docs/third-party.md` has a `No entries yet.` line. The plan should say to remove it.
- Check 7 uses `grep -ciF 'not in the repo' ... -ge 3`, which counts matching lines and passes if one row repeats the phrase, but a missing third row is caught by the name check. Fine.
- Licences to check, not to guess: the SDK is a bundle (GCC and binutils GPL, newlib, PSL1GHT under its own licence), and Cg Toolkit is NVIDIA's proprietary licence. State licence names as read from the files, in the row.

### F13 (nit) Scope
- `.pipeline/README.md` step 1 is a fair in-scope backlog item. `AGENTS.md` section is in scope.
- Check 10 will fail if re-run after close, because close touches `docs/plan.md`, `backlog.md` and `summaries/`. Say it is for the implementation and review rounds only.
- The backlog entry for 001's README fix should be removed at close; mention it in the plan's close notes.

## Verdict
PLAN_CHANGES. No blockers. Five majors (F1 to F5) concern the sample/PSL1GHT mix-up, checks that cannot fail when they should, a leak path for personal data, a setup script that can stop sessions starting, and Done-when gaps. The rest are minor or nits. None needs the owner; all can be folded in by the planner.
