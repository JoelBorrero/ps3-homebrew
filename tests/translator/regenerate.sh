#!/usr/bin/env bash
# Regenerates the translator's committed test files (see docs/translator.md):
#   tests/translator/generated/<name>.c     the translator's output for tests/translator/src/<name>.S (assembly),
#                                           tests/translator/csrc/<name>.c with tiny.c (C), or
#                                           tests/translator/libsrc/<name>.c, statically linked with the C library and
#                                           translated with its linker map (ticket 023); cthreads_lse is
#                                           libsrc/cthreads.c built for LSE (ticket 031)
#   tests/translator/expected/<name>.txt    the original's stdout under qemu-aarch64 (it must exit 0)
#   tests/{host,big-endian}/xlat_<name>/main.c and xlat_<name>.expected, the lane tests
#   tests/translator/generated/cfbench_count.c, cfbench translated with --count (ticket 032), which
#                                           tests/host/xlat_cfbench_count includes (its main.c and expected file are
#                                           written by hand: the expected file holds counts, not QEMU's output)
# Needs aarch64-linux-gnu-gcc and qemu-aarch64 (tools/cross-setup.sh) and python3; run it in the lanes container.
# It finds the repo from its own location, so it also works in a copy. The .elf files are built in a temporary
# folder and never kept, and so are the .o and .map files.
set -eu

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../.." && pwd -P)
cd "$repo"

ASM="arith logic muldiv branch loops memory calls fp simd simd2 simd3 simd4"
CPROGS="cfuncs cswitch cmem cfloat cvec"
LPROGS="clib cheap cheapbig cstr cthreads cthreads_lse cfbench"
PROGS="$ASM $CPROGS $LPROGS"
# The C test programs: freestanding, no C library, no FP or SIMD registers (docs/translator.md). tiny.c and 021's
# programs keep these flags.
CFLAGS_A64="-std=c11 -O2 -ffreestanding -nostdlib -static -no-pie -fno-stack-protector -mgeneral-regs-only -mbranch-protection=none -fno-pic -Wl,--build-id=none"
# The FP programs (ticket 022): FP and SIMD registers allowed, and -fno-math-errno so the maths builtins are single
# instructions; cvec is built at -O3, which vectorises its loops.
CFLAGS_FP="-std=c11 -O2 -ffreestanding -nostdlib -static -no-pie -fno-stack-protector -fno-math-errno -mbranch-protection=none -fno-pic -Wl,--build-id=none"
# The C library programs (ticket 023): statically linked with glibc, without _FORTIFY_SOURCE, the stack protector,
# branch protection or the vectoriser (so the 022 vector list is enough). Compiled to an object, then linked with a
# map, which the translator reads to find the program's own code.
CFLAGS_LIBC="-std=c11 -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -mbranch-protection=none -fno-pic -fno-tree-vectorize"
# The threaded programs (ticket 031): CFLAGS_LIBC and -pthread, with -mno-outline-atomics so the atomics are inline
# instructions, not calls to libgcc's helpers (__aarch64_cas8_acq_rel, ...): exclusives (LDXR/STXR) by default, the
# LSE forms (CAS, LDADD, SWP, ...) with -march=armv8.1-a. Their lane tests define RT_THREADS before the runtime.
CFLAGS_THREADS="-pthread -mno-outline-atomics"
for tool in aarch64-linux-gnu-gcc qemu-aarch64 python3; do
  command -v "$tool" > /dev/null 2>&1 || { echo "regenerate: $tool not found; run: bash tools/cross-setup.sh" >&2; exit 2; }
done

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
export PYTHONDONTWRITEBYTECODE=1

mkdir -p tests/translator/generated tests/translator/expected
for p in $PROGS; do
  case " $CPROGS " in
    *" $p "*)
      # shellcheck disable=SC2086
      aarch64-linux-gnu-gcc $CFLAGS_A64 -I tests/translator/csrc -c -fno-builtin -fno-tree-loop-distribute-patterns \
        -o "$W/tiny.o" tests/translator/csrc/tiny.c
      case "$p" in
        cfloat) fl=$CFLAGS_FP ;;
        cvec) fl="$CFLAGS_FP -O3" ;;
        *) fl=$CFLAGS_A64 ;;
      esac
      # shellcheck disable=SC2086
      aarch64-linux-gnu-gcc $fl -I tests/translator/csrc -o "$W/$p.elf" "tests/translator/csrc/$p.c" "$W/tiny.o"
      ;;
    *)
      case " $LPROGS " in
        *" $p "*)
          case "$p" in
            cthreads) src=cthreads extra=$CFLAGS_THREADS ;;
            cthreads_lse) src=cthreads extra="$CFLAGS_THREADS -march=armv8.1-a" ;;
            *) src=$p extra= ;;
          esac
          # shellcheck disable=SC2086
          aarch64-linux-gnu-gcc $CFLAGS_LIBC $extra -c -o "$W/$p.o" "tests/translator/libsrc/$src.c"
          # shellcheck disable=SC2086
          aarch64-linux-gnu-gcc -static -no-pie $extra -Wl,--build-id=none -Wl,-Map="$W/$p.map" -o "$W/$p.elf" "$W/$p.o"
          ;;
        *)
          aarch64-linux-gnu-gcc -nostdlib -static -no-pie -Wl,--build-id=none -I tests/translator -o "$W/$p.elf" \
            "tests/translator/src/$p.S"
          ;;
      esac
      ;;
  esac
  rc=0
  timeout 60 qemu-aarch64 "$W/$p.elf" < /dev/null > "$W/$p.txt" || rc=$?
  if [ "$rc" != 0 ]; then
    echo "regenerate: $p exits $rc under qemu-aarch64" >&2
    exit 1
  fi
  case " $LPROGS " in
    *" $p "*)
      python3 translator/recomp.py "$W/$p.elf" "tests/translator/generated/$p.c" --map "$W/$p.map"
      if [ "$p" = cfbench ]; then
        python3 translator/recomp.py --count "$W/$p.elf" "tests/translator/generated/${p}_count.c" --map "$W/$p.map"
      fi
      ;;
    *) python3 translator/recomp.py "$W/$p.elf" "tests/translator/generated/$p.c" ;;
  esac
  cp "$W/$p.txt" "tests/translator/expected/$p.txt"
  for lane in host big-endian; do
    mkdir -p "tests/$lane/xlat_$p"
    if grep -q '^#if !defined(RT_THREADS)' "tests/translator/generated/$p.c"; then
      threads='#define RT_THREADS 1\n'
    else
      threads=
    fi
    printf "$threads"'#include "../../../translator/runtime/runtime.c"\n#include "../../../tests/translator/generated/%s.c"\n' \
      "$p" > "tests/$lane/xlat_$p/main.c"
    cp "$W/$p.txt" "tests/$lane/xlat_$p.expected"
  done
  echo "regenerate: $p ($(wc -l < "$W/$p.txt") lines)"
done
