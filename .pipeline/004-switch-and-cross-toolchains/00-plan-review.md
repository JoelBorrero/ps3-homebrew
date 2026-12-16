---
verdict: PLAN_CHANGES
round: 1
---
# Plan review: 004, cross toolchains and the big-endian lane

Reviewed against the repo at `88dbcf7`. I ran probes in this container (Ubuntu 24.04.5, the five packages installed,
`/opt/ps3dev` present) and ran `checks.sh` once: it fails on the missing files, as expected.

**Scope.** The plan covers the 004 row as the owner reshaped it: devkitA64 and libnx are split out, and the cross
compilers, QEMU, the type sizes, the lane and the saved recipe stay. Nothing is silently dropped. The split makes the
row's first clause ("builds a libnx hello world") untrue for 004. The plan says the main session records this in
`docs/plan.md` at close. That is the right place; the close step must also fix the 024 row's dependency, so it names
the new ticket.

**Verified claims.**
- `qemu-ppc64` runs a static big-endian PowerPC program and reports its exit code.
- `ppu-gcc` has `__SIZEOF_LONG_DOUBLE__ 8`, `__CHAR_UNSIGNED__` and `_CALL_ELF 1`.
- Installed versions are `4:13.2.1-2ubuntu1`, `2.39-0ubuntu8.2cross1`, `4:13.2.0-7ubuntu1`,
  `2.39-0ubuntu8cross1` and `1:8.2.2+ds-0ubuntu1.20`.
- `timeout 3 qemu-ppc64 ./loop` returns 124.
- A program that calls `abort()` makes `qemu-ppc64` die by signal 6 (shell status 134).
- `return 300` gives status 44.

## Findings

### F1 (major): check 2 can pass for a script that does use the network
Plan "Lanes and checks" 2, `checks.sh` lines 36-38.
- I ran `http_proxy=http://127.0.0.1:9 apt-get update`. It prints `W: Failed to fetch ...` and **exits 0**.
- `apt-get install -y qemu-user` for an already installed package also succeeds with the dead proxy.
- So a script that runs `apt-get update && apt-get install` unconditionally, then prints `cross: already installed`,
  passes check 2. The "makes no network request" criterion is not tested.
- The two refusal cases have the same hole. A script that runs `apt-get update` before the host guard still exits
  non-zero afterwards and prints the message.
- The dead-proxy trick also depends on variable case. apt reads only the lowercase `http_proxy` (I tested
  `HTTP_PROXY` alone: no effect). The check sets both, which is fine, but the criterion does not rely on the proxy.

Suggested change: in all three setup runs, put a fake `apt-get`, `sudo` and `curl` first in `PATH`. Each appends its
name to a log file and exits 1. Then assert the log is empty. This is deterministic and tests "no network use"
directly. Keep the dead proxy as a second layer if wanted.

### F2 (major): the lane has no place for libraries or extra sources, and `$BE_CFLAGS` position matters
Plan acceptance criterion `tools/big-endian-lane.sh`; tickets 014 and 020 to 023.
- The plan's command is "gcc ... plus `$BE_CFLAGS`" with one `.c` file per test.
- I verified that `-lm` placed before the source fails:
  `powerpc64-linux-gnu-gcc -static -lm m.c` gives `undefined reference to fmod`. The same flag after the source
  links. With a static link, order matters. If `BE_CFLAGS` lands before the file, `BE_CFLAGS=-lm` silently does not work.
- 014 (an asset converter with round-trip tests) and 020 (recompiler output plus a small runtime, such as syscall
  `write`/`exit` stubs) will need more than one `.c` file per test, plus `-I` paths and `-lm`.
- The lane also has no way to check printed output. 020's criterion is "print the same output as the originals".
  Without an expected-output hook, every ticket would reinvent it.

Suggested change:
- Put `$BE_CFLAGS` (compile and `-I` and `-D` flags) before the file and add `$BE_LDLIBS` after it.
- Let the file arguments include extra `.c` files, for example `-- test.c helper.c`, or `BE_SRCS`. State one rule:
  with no arguments, each `tests/big-endian/*.c` is one test; with arguments, all are one test.
- Support an optional `<test>.expected` file: if present, stdout must equal it (`cmp`).
- Document all of this in `## Big-endian lane` and add a check for each (a `-lm` test, a two-file test, an expected-output mismatch).

### F3 (major): the timeout path and the "tool missing" and "no file" paths are specified but untested
Plan acceptance criterion for the lane; `checks.sh` check 3.
- The plan says the lane has a 60-second timeout and exits non-zero when no file is found or a tool is missing.
- Check 3 tests only exit 1, a build error and a missing file. A lane that never applied `timeout` passes every
  check, and so does one that ignores an empty directory.
- A 60 s hang cannot be tested in a check, which would make the check slow.

Suggested change:
- Add `BE_TIMEOUT` (default 60), documented. The check then runs `for(;;);` with `BE_TIMEOUT=2` and expects `FAIL` and
  non-zero, in about 2 s.
- For the other two cases, run the lane with an empty directory (a `BE_TEST_DIR` override, or a fake `PATH` with no
  `powerpc64-linux-gnu-gcc`) and assert non-zero plus the "run `bash tools/cross-setup.sh`" text.
- Use `timeout -k 2` so a QEMU that ignores SIGTERM is still killed.
- Run QEMU with `</dev/null`, so a test that reads stdin cannot hang on a terminal.

### F4 (major): `sudo -n` drops the proxy variables; `apt-get update` exit code is not a failure signal
Plan acceptance criterion `tools/cross-setup.sh`, the "needs root" bullet. The ask was how apt behaves under a cut-off network.
- In this container the environment has `https_proxy`/`HTTPS_PROXY` and no `http_proxy`.
- Ubuntu's sources here are `http://archive.ubuntu.com` and `http://security.ubuntu.com`, plus Docker's `https://` source.
  apt honours lowercase `http_proxy` and `https_proxy` only, and there is no apt proxy configuration under `/etc/apt/apt.conf.d`.
- As root (this container, uid 0) the variables pass through. Through `sudo -n` they are removed by `env_reset`. A
  non-root cloud session would then reach the mirrors only if direct access works.
- `apt-get update` returns 0 when every index fails to fetch. A script with `set -e` and no further checks goes on to
  `apt-get install` and fails there with a confusing "Unable to locate package" message.

Suggested change:
- Under `sudo`, pass the variables through: `sudo -n env "http_proxy=${http_proxy-}" "https_proxy=${https_proxy-}" apt-get ...`.
- After `apt-get update`, treat any `W: Failed to fetch` or `Err:` line as a failure with a clear "package mirrors unreachable"
  message. Alternatively, skip the separate update and say that clearly.
- Record in `## Hosts` the proxy variables and `apt-config dump | grep -i proxy` as seen in the implementation session.

### F5 (minor): "already installed" test should look at dpkg status, not only a version
Plan: "When every package is already installed (`dpkg-query`)".
- `dpkg-query -W` on a removed-but-configured package ("rc") can still list it.
- Use `dpkg-query -W -f='${Status}'` and require `install ok installed` for each package.
- Check 2 only covers the all-installed case. Add a case (with a fake `dpkg-query` in `PATH` reporting one package
  missing) that expects the install path to run, using the fake `apt-get` from F1 to record that it was called.

### F6 (minor): `-std=c11 -Werror -Wextra` will bite generated code; `BE_CFLAGS` must be able to relax it
Plan acceptance criterion for the lane.
- 020's recompiler output will probably need GNU extensions (computed goto, `__int128`) and will produce warnings such as unused labels.
- Flags later on the command line win (I checked `-std=c11` with `__int128` and `&&label` under `-Wall -Wextra -Werror`;
  they are accepted without `-pedantic`).
- So `BE_CFLAGS=-std=gnu11 -Wno-unused-label` would work only if appended after the defaults.
- State in the doc that `BE_CFLAGS` is appended after the defaults and is how a test relaxes a warning.
- Say that tests for the *recompiler's own C code* must instead keep `-Werror`, so the generated code stays clean.

### F7 (minor): lane compiler targets POWER7 (VSX), the PS3 has a Cell PPU
Plan "Type sizes" and "Big-endian lane" docs.
- `powerpc64-linux-gnu-gcc -Q --help=target` shows `-mcpu=power7 -mtune=power7`. QEMU's default CPU accepts it.
- The lane is a byte-order and type-size proxy, not a PPU emulator. The compiler can emit VSX or POWER7 instructions
  that a Cell PPU does not have, and the lane never executes AltiVec as the PS3's `ppu-gcc -mcpu=cell` would. 022's vector work should not treat a lane pass as PS3 evidence.
- Add one sentence to `## Big-endian lane`, and a row for `-mcpu` default in the type table is optional.
- Optionally pass `-mcpu=powerpc64` in the lane flags so it is closer to the baseline. If the plan keeps the default, say so.

### F8 (minor): the `long double` risk is flagged but not made safe
Plan "Edge cases", "Found while planning".
- The doc says tests must not depend on `long double`, but nothing stops a test from using it.
- Add `-Wdouble-promotion`-style protection, or better a lane check: the self-test asserts `sizeof(long double) == 16` as
  an "info" line, and the doc says the recompiler runtime must not use `long double` (ARM64's own `long double` is 16 bytes of IEEE quad, PowerPC's is IBM double-double).
- A line in the doc is enough; mention that the lane's `long double` is IBM double-double, not just "16 bytes".

### F9 (minor): the `apt-get purge` and `autoremove` step can remove unrelated packages
Plan "Steps" 1.
- `autoremove -y` removes anything auto-installed and now unneeded, not only what these five brought in.
- In a shared cloud container it can take away unrelated tools.
- Use `apt-get purge -y <five>` only, and measure the "installed size" with `apt-get -s install` or from dpkg's `Installed-Size`.
  If autoremove is wanted, run `apt-get -s autoremove` first and record what it would remove.

### F10 (minor): the self-test's "unsigned char" assertion and the criteria on what it proves
Plan acceptance criterion for `lane_selftest.c`.
- It asserts `char` is unsigned. That is a PowerPC ABI fact, but it also happens to fail on x86-64 for a second reason.
  Fine, but "exits non-zero on little-endian" could then hold because of `char` alone, not byte order.
- Check 4 should therefore make the byte-order failure observable by itself: print one line per failed assertion (the plan
  already says "It prints what failed") and have check 4 grep for the byte-order message in the x86-64 and ARM64 output.
- That is the only way check 4 shows the endian test itself is live, since both little-endian machines fail the other assertions too.
  Also keep the memcpy-through-`unsigned char` approach and build it with `volatile` or `-O2` so the compiler cannot fold the store/load pair.

### F11 (minor): `checks.sh` hard-codes this session's scratchpad path
`checks.sh:11` and the header comment.
- The path contains an internal session id and is committed in a public repo. It also means any other session or CI run fails check 8 with "word list ... is not in this session".
- Take the path from an environment variable (for example `PRIVATE_WORDS`), defaulting to that path only if set in the
  environment. Keep "a missing list is a failure".
- The failure message prints the full path; print only the variable name.

### F12 (minor): check 9 and check 8 scan more than the ticket
`checks.sh:130-143`.
- Check 8's `grep -rliEf` runs over `.`, including other tickets' `.pipeline` folders and this review file.
  A hit there from an unrelated ticket fails 004. That is fair, but note that the email regex also scans this folder, so findings and
  reports must avoid anything shaped like an address.
- Check 9 hard-codes `833155f` in the script as well as in `01-plan.md`; read `base_sha` from the plan with `sed` so they cannot diverge.
  The plan commit (`88dbcf7`) touches only this folder, so the exclude works today.

### F13 (nit): non-checkable doc criteria
Plan acceptance criterion `docs/cross-toolchains.md`; check 5.
- `Hosts`, `Install time` and the `long double` sentence are not checked at all.
- Add cheap checks: the `Hosts` section mentions `archive.ubuntu.com`, `apt.devkitpro.org`, `registry-1.docker.io` or `Docker Hub`, and the HTTP statuses
  (`403`, `429`); `Install time` contains a number followed by `s`; `Type sizes` mentions `long double` outside the table.
- Also record `powerpc64-linux-gnu-gcc -dumpfullversion` (13.3.0 per the plan) in `Packages`, since the package version `4:13.2.1-2ubuntu1` does not say the GCC version.

### F14 (nit): `OS_RELEASE` is a production override
Plan "Before anything else it checks ... `${OS_RELEASE:-/etc/os-release}`".
- A stray `OS_RELEASE` in a user's environment changes the guard. Prefer a name like `CROSS_SETUP_OS_RELEASE` and document it as a test hook.

## What is sound
- Static linking is right: `qemu-ppc64` without `-L` cannot start a dynamic binary (`Could not open '/lib64/ld64.so.1'`).
  I got it working only with `QEMU_LD_PREFIX`, and the plan avoids that. Keep `-static` and say why in the doc.
- The lane's output comparison (check 3, `cmp` of two runs) and the `TMPDIR` cleanup check are real tests.
- Check 5 derives the type table from the compilers' `-dM -E` output rather than from a copy of the plan, so it cannot pass vacuously.
- Check 8 prints file names only, as promised.
- Ubuntu-only with versions recorded, not pinned, is a reasonable decision. `01-plan.md` states it, and the guard fails early with a named reason.

## Verdict
`PLAN_CHANGES`: F1 to F4 should be fixed in the plan and `checks.sh` before implementation. The rest can be folded in at the implementer's discretion.
