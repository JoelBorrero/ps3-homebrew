# Switch homebrew toolchain

How the project builds Switch homebrew (libnx programs, ARM64) for the translator's tests. Written by ticket 005;
ticket 024 uses it. Nothing here runs a program: there is no Switch, no Switch emulator, and no Nintendo firmware or
keys in the project. Nothing from the toolchain is in the repo, and no Switch binary is ever committed (see Output).

## Route

devkitA64 and libnx come from devkitPro's own Docker image, `devkitpro/devkita64`, pulled once on the owner's Mac with
the owner's consent (2026-12-17). The x86-64 variant is used (the lanes container is x86-64 too; on an Apple-silicon
Mac it runs under emulation). It is pinned by digest, never by tag:

```
devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
```

The image was created 2026-02-19. devkitPro's package servers (`pkg.devkitpro.org` and the others) are not used: they
refuse cloud machines (see [cross-toolchains.md](cross-toolchains.md), Hosts). `tools/switch-build.sh` never pulls;
if the image is missing it prints the command to pull it and exits 2. To get it on a new machine (the owner's call):

```sh
docker pull --platform linux/amd64 devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
```

## Versions

Read with `dkp-pacman -Qi <package>` inside the image.

| Package | Version | What it gives |
|---|---|---|
| `devkitA64` | r29.2-1 | The bundle: compiler, binutils, C library, `base_rules` |
| `devkita64-gcc` | 15.2.0-7 | `aarch64-none-elf-gcc` 15.2.0 and libgcc |
| `devkita64-binutils` | 2.45.1-2 | `aarch64-none-elf-ld`, `readelf`, `objdump` 2.45.1 |
| `devkita64-newlib` | 4.6.0.20260123-4 | newlib 4.6.0.20260123 (libc, libm, libsysbase), prebuilt |
| `libnx` | 4.12.0-1 | libnx 4.12.0: headers, `libnx.a`, crt0, `switch.specs`, `switch.ld`, `switch_rules` |
| `switch-tools` | 1.13.1-1 | `elf2nro`, `nacptool`, `elf2nso` 1.13.1 |

## Build

```sh
bash tools/switch-build.sh tests/switch/hello         # builds hello.elf, hello.nacp, hello.nro
bash tools/switch-build.sh clean tests/switch/hello   # removes them and build/
```

- `<dir>` is a libnx project with a fixed `TARGET` in its `Makefile`. A relative `<dir>` is made absolute first
  (`docker -v` would take a relative path for a volume name). Paths with spaces work.
- The script runs `docker run --rm --pull=never --platform linux/amd64 --user <uid>:<gid> -v <dir>:/project
  -w /project <image@digest> make`. `--user` makes the outputs belong to the calling user (on a Linux host a root
  container would leave root-owned files; OrbStack on the Mac hides that). Nothing needs write access outside
  `/project`.
- On success it prints `switch-build: hello.elf <bytes>`, `switch-build: hello.nro <bytes>` and
  `switch-build: hello.map`. The linker map is `build/hello.map` (023's `recomp.py --map` reads it); `build/` also
  holds `hello.lst` (`nm -CSn`). `clean` deletes all of them.
- Exit 2: Docker missing or not running, the image not present, or a bad argument. Exit 1: `make` failed.
- **Reproducible:** two clean builds give byte-identical `hello.elf`, `hello.nacp` and `hello.nro` (built with no
  timestamps; the build id is a SHA-1 of the content). The bytes depend on three things together: the pinned digest,
  the Makefile's `TARGET`, and the mount point `/project`. The ELF's debug info holds `/project` paths, so the same
  sources mounted anywhere else give a different ELF, and a different NRO from its build id on. Do not change the
  mount point.
- A build takes a few seconds on the owner's Mac, under x86-64 emulation.

`tests/switch/hello` is the hello world: it sets up the console (`consoleInit`), one pad (`padConfigureInput`,
`padInitializeDefault`), prints `hello from libnx` and a frame counter in an `appletMainLoop()` loop with
`padUpdate` and `consoleUpdate`, and exits on + (`HidNpadButton_Plus`) through `consoleExit`. Its `Makefile` is
libnx's application template rewritten for this project, with `TARGET := hello` (the template's
`$(notdir $(CURDIR))` would give `project` under the mount), `APP_TITLE` "Hello Switch" and `APP_AUTHOR`
"ps3-homebrew".

## What a cloud agent can do

- **Alone: nothing here.** A cloud session cannot get devkitA64: devkitPro's servers answer 403 to cloud machines,
  and Docker Hub rate-limits anonymous pulls of the image (ticket 004). The lanes container has no Docker and no
  devkitPro either.
- **With help:** a session that can reach a mirror of the image (the same digest), or that can pull from Docker Hub
  with an authenticated account, can run `tools/switch-build.sh` wherever Docker runs.
- **On the owner's Mac:** a session builds with `tools/switch-build.sh` directly; the image is already there.
- **Route for 024 (recorded, not built here):** 024's tests run in the host lane, inside the lanes container. 024
  copies the image's `/opt/devkitpro` once into a Docker volume (the same way a volume holds the PS3 SDK) and mounts
  it in the lanes container, so the host lane builds its libnx test programs itself, with this Makefile and the
  mount at `/project`. No Switch binary goes into the repo (see Output).

## Output

What `hello.elf` is, measured with the image's `aarch64-none-elf-readelf -h -l -d -S -s -r` (for 024's loader):

- ELF64, little-endian, AArch64 (`e_machine` 183), **`Type: DYN` (position-independent executable)**, from the
  template's `-fPIE` and `switch.specs` (`-pie --no-dynamic-linker -z pack-relative-relocs --build-id=sha1`).
- **Entry point 0x0**, which is `_start`, libnx's crt0. `main` is at 0x180.
- 3 `LOAD` segments (plus `DYNAMIC`), all aligned to 0x10000:

  | Segment | Address | File size | Memory size | Flags |
  |---|---|---|---|---|
  | code | 0x0 | 0x21138 | 0x21138 | R E |
  | read-only data | 0x22000 | 0x7734 | 0x7734 | R |
  | data and `.bss` | 0x2a000 | 0x4390 | 0x8b60 | RW |

- **Relocations are RELR only**: `.relr.dyn` at 0x22010 has 17 entries that relocate 387 locations
  (`DT_RELR` 0x22010, `DT_RELRSZ` 136, `DT_RELRENT` 8). `DT_RELASZ` is 0: there are no RELA relocations. Every one is a
  base-relative pointer (add the load address).
- **TLS**: `.tdata` is empty, `.tbss` is 0x410 bytes, and libnx keeps the main thread's TLS block in `.main.tls`
  (0x410 bytes at 0x32750). Code reads the thread pointer through the function `__aarch64_read_tp` (`-mtp=soft`), not
  the `TPIDR_EL0` register.
- **Start-up**: crt0's `_start` runs `__nx_dynamic` (applies the RELR relocations to itself) and then
  `__libnx_init` (services, heap, console set-up) before `main`.
- The full symbol table is there, for example `main`, `_start`, `consoleInit`, `padUpdate`, `appletMainLoop`,
  `consoleUpdate`, `printf`, `__nx_dynamic`, `__libnx_init` and `__aarch64_read_tp`.
- The NRO (`elf2nro`) packs the three segments with the NACP and libnx's default icon.

So 024 must apply the RELR relocations itself, stand in for `__aarch64_read_tp`, and replace crt0's start-up
(`__nx_dynamic`, `__libnx_init`) if it starts at `main`.

`hello.elf` from `tests/switch/hello` with the pinned image is 2,940,240 bytes, with SHA-256
`6fca06b5097f2b940cd8157b223b4c53b30e896041591195db0493b8a88940f7`. `hello.nro` is 215,237 bytes. A different
SHA-256 means the sources, the image, `TARGET` or the mount point changed.

**No libnx ELF is ever committed**, nor its data bytes. The image's prebuilt newlib holds `__FILE__` strings with
absolute paths from devkitPro's build machine, which contain a developer's login name; the project's no-personal-data
rule keeps them out of the repo, and they cannot be remapped, since newlib comes prebuilt. `.gitignore` ignores
`*.elf`, `*.nro`, `*.nacp`, `*.map`, `*.lst` and `build/`. If 024 ever needs data bytes from such a program in
generated files, it must mask those strings first.
