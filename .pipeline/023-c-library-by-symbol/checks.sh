#!/usr/bin/env bash
# Checks for ticket 023 (C library by symbol). Run from anywhere in the repo, on Linux x86-64 (on the owner's Mac:
# inside the lanes container, see 01-plan.md):
#   PRIVATE_WORDS=<word list> bash .pipeline/023-c-library-by-symbol/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Needs the cross compilers and QEMU (tools/cross-setup.sh), the PS3 SDK for ppu-gcc (tools/ps3dev-setup.sh) and
# python3.
# Check 7 greps a private word list kept outside the repo, because it names what it looks for. Unset or missing is a
# failure, never a pass. It prints file names only, never the matching text.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/023-c-library-by-symbol
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
PY=translator/recomp.py
RT=translator/runtime
TT=tests/translator
OLD="arith logic muldiv branch loops memory calls cfuncs cswitch cmem fp simd cfloat cvec"
ASM="arith logic muldiv branch loops memory calls fp simd"
CPROGS="cfuncs cswitch cmem cfloat cvec"
LPROGS="clib cheap cstr"
PROGS="$ASM $CPROGS $LPROGS"
CFLAGS_A64="-std=c11 -O2 -ffreestanding -nostdlib -static -no-pie -fno-stack-protector -mgeneral-regs-only -mbranch-protection=none -fno-pic -Wl,--build-id=none"
# decision 7: the FP programs drop -mgeneral-regs-only and add -fno-math-errno; cvec is built at -O3
CFLAGS_FP="-std=c11 -O2 -ffreestanding -nostdlib -static -no-pie -fno-stack-protector -fno-math-errno -mbranch-protection=none -fno-pic -Wl,--build-id=none"
# 023 decision 8: statically linked glibc programs, with a linker map
CFLAGS_LIBC="-std=c11 -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -mbranch-protection=none -fno-pic -fno-tree-vectorize"
LIBNAMES="printf fprintf snprintf sprintf puts putchar fputs fputc fwrite fflush malloc calloc realloc free memcpy memmove memset
  memcmp memchr strlen strcmp strncmp strcpy strncpy strcat strchr strrchr strstr atoi strtol strtoul qsort exit
  __errno_location"
L=$(mktemp -d /var/tmp/checks023.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
fail=0
bad() { echo "FAIL: $*"; fail=1; }
mkdir -p "$TMPDIR"
build() { # <src.S> <out.elf>
  aarch64-linux-gnu-gcc -nostdlib -static -no-pie -Wl,--build-id=none -I "$TT" -o "$2" "$1"
}
buildc() { # <name> <out.elf>: a C program with tiny.c (021 decision 5, 022 decision 7)
  local fl=$CFLAGS_A64
  case "$1" in cfloat) fl=$CFLAGS_FP ;; cvec) fl="$CFLAGS_FP -O3" ;; esac
  # shellcheck disable=SC2086
  aarch64-linux-gnu-gcc $CFLAGS_A64 -I "$TT/csrc" -c -fno-builtin -fno-tree-loop-distribute-patterns -o "$2.tiny.o" "$TT/csrc/tiny.c" \
    && aarch64-linux-gnu-gcc $fl -I "$TT/csrc" -o "$2" "$TT/csrc/$1.c" "$2.tiny.o"
}
buildlib() { # <name> <out.elf>: a glibc program from libsrc, its map at <out.elf>.map
  # shellcheck disable=SC2086
  aarch64-linux-gnu-gcc $CFLAGS_LIBC -c -o "$2.o" "$TT/libsrc/$1.c" \
    && aarch64-linux-gnu-gcc -static -no-pie -Wl,--build-id=none -Wl,-Map="$2.map" -o "$2" "$2.o"
}
buildany() { # <name> <out.elf>
  case " $CPROGS " in *" $1 "*) buildc "$1" "$2" ;; *)
    case " $LPROGS " in *" $1 "*) buildlib "$1" "$2" ;; *) build "$TT/src/$1.S" "$2" ;; esac ;; esac
}
mapopt() { # <name> <elf>: the translator's --map option for a glibc program, nothing otherwise
  case " $LPROGS " in *" $1 "*) printf -- '--map\n%s.map\n' "$2" ;; esac
}

# 1. Files exist; Python compiles; runtime headers
for f in "$PY" $RT/guest.h $RT/runtime.c $TT/print.inc $TT/regenerate.sh $TT/fpgen.py docs/translator.md; do
  test -s "$f" || bad "missing or empty: $f"
done
for p in $ASM err_syscall err_insn err_dispatch err_addr err_edge err_vec; do test -s "$TT/src/$p.S" || bad "missing or empty: $TT/src/$p.S"; done
for p in $CPROGS tiny; do test -s "$TT/csrc/$p.c" || bad "missing or empty: $TT/csrc/$p.c"; done
for p in $LPROGS cexit err_lib err_fmt err_free; do test -s "$TT/libsrc/$p.c" || bad "missing or empty: $TT/libsrc/$p.c"; done
test -s "$TT/csrc/tiny.h" || bad "missing or empty: $TT/csrc/tiny.h"
for p in $PROGS; do
  for f in "$TT/generated/$p.c" "$TT/expected/$p.txt" "tests/host/xlat_$p/main.c" "tests/host/xlat_$p.expected" \
    "tests/big-endian/xlat_$p/main.c" "tests/big-endian/xlat_$p.expected"; do
    test -s "$f" || bad "missing or empty: $f"
  done
done
python3 -c 'import py_compile, sys; py_compile.compile(sys.argv[1], cfile=sys.argv[2], doraise=True)' "$PY" "$L/r.pyc" \
  2> "$L/pyc.log" || bad "$PY does not compile (log: $L/pyc.log)"
grep -hE '^[[:space:]]*#[[:space:]]*include' $RT/*.c $RT/*.h \
  | grep -vE '#[[:space:]]*include[[:space:]]*(<(stdint|stdio|stdlib|string|unistd)\.h>|"[a-z_]+\.[ch]")' \
  | grep -q . && bad "the runtime includes headers other than stdint, stdio, stdlib, string, unistd and its own files"
# 023 decision 4: no format literal the PS3's newlib printf lacks
grep -nE '"[^"]*%[-+ #0-9.*]*(hh|z|t|j|L|[FpaA])[^"]*"' $RT/*.c $RT/*.h > "$L/fmtlit.txt" 2> /dev/null
test -s "$L/fmtlit.txt" && bad "the runtime has format literals with hh, z, t, j, L, %F, %p or %a: $(cut -d: -f1,2 "$L/fmtlit.txt" | tr '\n' ' ')"
python3 - translator tests/translator > "$L/ldbl.txt" << 'EOFLD'
import os, re, sys
for top in sys.argv[1:]:
    for d, _, fs in os.walk(top):
        for f in fs:
            if f.endswith(('.c', '.h', '.py', '.S', '.inc')):
                t = open(os.path.join(d, f), errors='replace').read()
                t = re.sub(r'/\*.*?\*/', ' ', t, flags=re.S)
                t = re.sub(r'(//|#).*', ' ', t) if f.endswith(('.c', '.h')) else re.sub(r'(//|#).*', ' ', t)
                if re.search(r'long\s+double', t):
                    print(os.path.join(d, f))
EOFLD
test -s "$L/ldbl.txt" && bad "code uses long double (decision 3): $(tr '\n' ' ' < "$L/ldbl.txt")"
for k in __FAST_MATH__ __FLT_EVAL_METHOD__ __STRICT_ANSI__; do
  grep -q "$k" $RT/guest.h || bad "guest.h does not test $k (decision 3)"
done
printf 'int main(void){return 0;}\n' > "$L/ansi.c"
gcc -std=gnu11 -include "$RT/guest.h" -c -o "$L/ansi.o" "$L/ansi.c" > /dev/null 2>&1 && bad "guest.h compiles under -std=gnu11 (it must require __STRICT_ANSI__)"
git diff --quiet "$BASE" -- $TT/print.inc 2> /dev/null || bad "$TT/print.inc changed (decision 7 keeps it)"
for p in $OLD; do
  git diff --quiet "$BASE" -- "$TT/expected/$p.txt" 2> /dev/null || bad "the expected output of $p changed"
done

# 2. Regeneration, originals under qemu-aarch64, coverage, wrappers
mkdir -p "$L/copy"
cp -r translator tests "$L/copy/"
cp -r tools "$L/copy/" 2> /dev/null
( cd "$L/copy" && bash tests/translator/regenerate.sh ) > "$L/regen.log" 2>&1 \
  || bad "regenerate.sh failed in a copy (log: $L/regen.log)"
for p in $PROGS; do
  for f in "$TT/generated/$p.c" "$TT/expected/$p.txt" "tests/host/xlat_$p/main.c" "tests/host/xlat_$p.expected" \
    "tests/big-endian/xlat_$p/main.c" "tests/big-endian/xlat_$p.expected"; do
    cmp -s "$f" "$L/copy/$f" || bad "$f does not regenerate to the same bytes"
  done
  cmp -s "$TT/expected/$p.txt" "tests/host/xlat_$p.expected" && cmp -s "$TT/expected/$p.txt" "tests/big-endian/xlat_$p.expected" \
    || bad "the lane expected files for $p differ from $TT/expected/$p.txt"
  for w in "tests/host/xlat_$p/main.c" "tests/big-endian/xlat_$p/main.c"; do
    test "$(grep -cvE '^[[:space:]]*$' "$w")" = 2 && test "$(grep -cE '^#include "\.\./\.\./\.\./(translator/runtime/runtime|tests/translator/generated/'"$p"')\.c"$' "$w")" = 2 \
      || bad "$w is not exactly the two planned #include lines"
  done
done
git status --porcelain --untracked-files=all --ignored | grep -qE '\.(elf|o)$' && bad "regenerate.sh or a build left .elf files in the repo"
: > "$L/stats.all"
for p in $PROGS; do
  if buildany "$p" "$L/$p.elf" 2> "$L/as-$p.log"; then
    rc=0; timeout 60 qemu-aarch64 "$L/$p.elf" > "$L/$p.out" 2>&1 || rc=$?
    test "$rc" = 0 || bad "$p under qemu-aarch64 exits $rc"
    cmp -s "$L/$p.out" "$TT/expected/$p.txt" || bad "$p under qemu-aarch64 does not print $TT/expected/$p.txt"
    test "$(wc -l < "$L/$p.out")" -ge 10 || bad "$p prints fewer than 10 lines"
    test -s "$L/$p.elf" || bad "no $p.elf was built"
    mapfile -t MO < <(mapopt "$p" "$L/$p.elf")
    python3 "$PY" --stats "$L/$p.elf" "${MO[@]}" > "$L/stats-$p.txt" 2> "$L/stats-$p.err" || bad "--stats failed on $p"
    tail -n 1 "$L/stats-$p.txt" | grep -qx 'unsupported: 0' || bad "--stats on $p does not end 'unsupported: 0'"
    grep -v '^unsupported:' "$L/stats-$p.txt" >> "$L/stats.all"
    python3 "$PY" "$L/$p.elf" "$L/gen-$p.c" "${MO[@]}" > /dev/null 2>&1 && cmp -s "$L/gen-$p.c" "$TT/generated/$p.c" \
      || bad "translating $p does not give $TT/generated/$p.c"
  else
    bad "$p does not build (log: $L/as-$p.log)"
  fi
done
need() { grep -qE "^$1 $2 $3\$" "$L/stats.all" || bad "no test program uses $1 in width $2, form $3"; }
for m in ADD ADDS SUB SUBS; do for w in W X; do for f in imm sreg ereg; do need "$m" $w $f; done; done; done
for m in AND ANDS ORR EOR; do for w in W X; do for f in imm sreg; do need "$m" $w $f; done; done; done
for m in CCMP CCMN; do for w in W X; do for f in imm reg; do need "$m" $w $f; done; done; done
for m in ADC ADCS SBC SBCS BIC BICS ORN EON MOVZ MOVN MOVK SBFM BFM UBFM EXTR LSLV LSRV ASRV RORV MADD MSUB UDIV SDIV \
  CLZ CLS RBIT REV REV16 CSEL CSINC CSINV CSNEG CBZ CBNZ TBZ TBNZ; do
  for w in W X; do need "$m" $w '[a-z]+'; done
done
for m in SMADDL SMSUBL UMADDL UMSUBL SMULH UMULH REV32; do need "$m" X '[a-z]+'; done
for w in W X; do
  for f in uoff pre post reg-lsl-s reg-uxtw reg-sxtw-s reg-sxtx unsc lit; do need LDR $w $f; done
  for f in uoff pre post 'reg-[a-z-]+' unsc; do need STR $w $f; done
  for f in uoff pre post 'reg-[a-z-]+' unsc; do need LDRSB $w $f; need LDRSH $w $f; done
  for f in off pre post; do need LDP $w $f; need STP $w $f; done
  need LDAR $w '[a-z]+'; need STLR $w '[a-z]+'
done
for m in LDRB STRB LDRH STRH; do for f in uoff pre post 'reg-[a-z-]+' unsc; do need "$m" '[-WX]' $f; done; done
for f in uoff pre post 'reg-[a-z-]+' unsc lit; do need LDRSW X $f; done
for f in off pre post; do need LDPSW X $f; done
for m in LDARB STLRB LDARH STLRH BL BLR BR RET; do need "$m" '[-WX]' '[a-z]+'; done
for f in uoff 'reg-[a-z-]+' lit unsc; do need PRFM '[-WX]' "$f"; done
for m in ADR ADRP NOP B B.COND SVC; do need "$m" - '[a-z]+'; done
for m in ADD ADDS SUB SUBS ADC ADCS SBC SBCS AND ANDS ORR EOR BIC BICS ORN EON MOVZ MOVN MOVK ADR ADRP SBFM BFM UBFM \
  EXTR LSLV LSRV ASRV RORV MADD MSUB SMADDL SMSUBL UMADDL UMSUBL SMULH UMULH UDIV SDIV CLZ CLS RBIT REV REV16 REV32 \
  CSEL CSINC CSINV CSNEG CCMP CCMN NOP B B.COND CBZ CBNZ TBZ TBNZ SVC LDR STR LDRB STRB LDRH STRH LDRSB LDRSH LDRSW \
  LDP STP LDPSW LDAR STLR LDARB STLRB LDARH STLRH PRFM BL BLR BR RET; do
  grep -q "\`$m\`" docs/translator.md || bad "docs/translator.md does not list \`$m\`"
done
# decision 4 and 10: scalar FP in both sizes
FPS="FADD FSUB FMUL FDIV FNMUL FMADD FMSUB FNMADD FNMSUB FABS FNEG FSQRT FMIN FMAX FMINNM FMAXNM FRINTN FRINTA FRINTP
  FRINTM FRINTZ FRINTX FRINTI FCMP FCMPE FCCMP FCCMPE FCSEL"
for m in $FPS; do for w in S D; do need "$m" $w '[a-z]+'; done; done
for w in S D; do
  need FCMP $w zero; need FCMPE $w zero; need FMOV $w reg; need FMOV $w imm
  for f in to-w to-x from-w from-x; do need FMOV '(S|D|D1)' $f; done
  for m in FCVTNS FCVTNU FCVTAS FCVTAU FCVTPS FCVTPU FCVTMS FCVTMU FCVTZS FCVTZU SCVTF UCVTF; do
    for f in w x; do need "$m" $w $f; done
  done
  for m in FCVTZS FCVTZU SCVTF UCVTF; do need "$m" $w '[wx]-fix'; done
done
need FMOV D1 to-x; need FMOV D1 from-x; need FCVT S d; need FCVT D s
for w in S D Q; do need LDNP $w off; need STNP $w off; done
# decision 5: FP and SIMD loads and stores
for w in B H S D Q; do
  for f in uoff pre post reg-lsl-s reg-uxtw reg-sxtw-s reg-sxtx unsc; do need LDR $w $f; done
  for f in uoff pre post 'reg-[a-z-]+' unsc; do need STR $w $f; done
done
for w in S D Q; do
  need LDR $w lit
  for f in off pre post; do need LDP $w $f; need STP $w $f; done
done
for m in $FPS FCVT FCVTNS FCVTNU FCVTAS FCVTAU FCVTPS FCVTPU FCVTMS FCVTMU FCVTZS FCVTZU SCVTF UCVTF FMOV LDNP STNP; do
  grep -q "\`$m\`" docs/translator.md || bad "docs/translator.md does not list \`$m\`"
done
# decision 6: the vector list
ARR='(1B|1H|1S|1D|8B|16B|4H|8H|2S|4S|2D)'
python3 "$PY" --vector-list > "$L/vlist.txt" 2> "$L/vlist.err" || bad "recomp.py --vector-list failed"
awk '/^<!-- vector-list -->$/ {on=1; next} /^<!-- \/vector-list -->$/ {on=0} on && !/^```/ && NF' docs/translator.md > "$L/vdocs.txt"
cmp -s "$L/vlist.txt" "$L/vdocs.txt" || bad "the docs' vector list differs from recomp.py --vector-list"
n=$(grep -c . "$L/vlist.txt"); test "$n" -ge 18 && test "$n" -le 30 || bad "the vector list has $n entries, not 18 to 30"
for e in 'ADD 16B' 'ADD 4S' 'SUB 4S' 'MUL 4S' 'AND 16B' 'EOR 16B' 'ORN 16B' 'BIT 16B' 'BSL 16B' 'CMGT 4S' 'UMAX 16B' \
  'SHL 4S' 'SSHR 4S' 'MOVI 4S' 'ADDV 4S' 'FADD 4S'; do
  grep -q "^$e " "$L/vlist.txt" || bad "the vector list has no '$e' (decision 6)"
done
test "$(grep -c '^FMUL 4S ' "$L/vlist.txt")" -ge 2 || bad "the vector list does not have FMUL 4S as vector and by element"
grep -vE "^[A-Z0-9.]+ $ARR [a-z-]+\$" "$L/vlist.txt" | grep -q . && bad "a vector list line is not 'NAME ARRANGEMENT form'"
grep -q '^TBX ' "$L/vlist.txt" && bad "TBX is on the vector list (err_vec needs it unsupported)"
for p in cfloat cvec; do
  grep -E "^[A-Z0-9.]+ $ARR " "$L/stats-$p.txt" 2> /dev/null | while IFS= read -r v; do
    grep -qxF "$v" "$L/vlist.txt" || echo "$v"
  done > "$L/offlist-$p.txt"
  test -s "$L/offlist-$p.txt" && bad "$p uses vector entries not on the list: $(tr '\n' ';' < "$L/offlist-$p.txt")"
done
test "$(grep -cE "^[A-Z0-9.]+ $ARR " "$L/stats-cvec.txt" 2> /dev/null)" -ge 5 || bad "cvec uses fewer than 5 vector entries: it is not vectorised"
while IFS= read -r v; do
  grep -qxF "$v" "$L/stats-simd.txt" 2> /dev/null || bad "simd.S does not use list entry '$v'"
done < "$L/vlist.txt"

# 3. Lanes
lane() { # <script> <log> <expected last line>
  if bash "tools/$1" > "$L/$2" 2>&1; then
    tail -n 1 "$L/$2" | grep -qx "$3" || bad "tools/$1 does not end '$3' (log: $L/$2)"
  else
    bad "tools/$1 failed (log: $L/$2)"
  fi
}
lane host-lane.sh host.log 'host lane: 21 passed, 0 failed'
lane big-endian-lane.sh be.log 'big-endian lane: 20 passed, 0 failed'
for p in $PROGS; do
  grep -qE "^PASS .*xlat_$p/?\$" "$L/host.log" || bad "the host lane did not pass xlat_$p"
  grep -qE "^PASS .*xlat_$p/?\$" "$L/be.log" || bad "the big-endian lane did not pass xlat_$p"
done

# 4. Error programs and rejections
for e in err_syscall err_insn err_dispatch err_addr err_edge err_vec; do
  if build "$TT/src/$e.S" "$L/$e.elf" 2> "$L/as-$e.log" && python3 "$PY" "$L/$e.elf" "$L/$e.c" > "$L/tr-$e.log" 2>&1 \
    && gcc -std=c11 -O2 -Wall -Wextra -Werror -include "$RT/guest.h" -o "$L/$e" "$L/$e.c" "$RT/runtime.c" > "$L/cc-$e.log" 2>&1; then
    rc=0; "$L/$e" > "$L/$e.out" 2>&1 || rc=$?
    test "$rc" = 3 || bad "translated $e exits $rc, not 3"
  else
    bad "could not build or translate $e (logs in $L)"
  fi
done
grep -qE '^recomp: unsupported system call 63 at 0x[0-9a-f]+$' "$L/err_syscall.out" 2> /dev/null || bad "err_syscall does not stop with 'recomp: unsupported system call 63 at 0x...'"
if test -s "$L/err_insn.elf"; then
  line=$(aarch64-linux-gnu-objdump -d "$L/err_insn.elf" | grep -E '^ +[0-9a-f]+:[[:space:]]+[0-9a-f]{8}[[:space:]]+fadd' | head -1)
  addr=$(echo "$line" | awk '{print $1}' | tr -d :); word=$(echo "$line" | awk '{print $2}')
  grep -qx "recomp: unsupported instruction 0x$word at 0x$addr" "$L/err_insn.out" 2> /dev/null \
    || bad "err_insn does not stop with 'recomp: unsupported instruction 0x$word at 0x$addr'"
fi
if test -s "$L/err_vec.elf"; then
  line=$(aarch64-linux-gnu-objdump -d "$L/err_vec.elf" | grep -E '^ +[0-9a-f]+:[[:space:]]+[0-9a-f]{8}[[:space:]]+tbx' | head -1)
  addr=$(echo "$line" | awk '{print $1}' | tr -d :); word=$(echo "$line" | awk '{print $2}')
  test -n "$word" || bad "err_vec has no tbx"
  grep -qx "recomp: unsupported instruction 0x$word at 0x$addr" "$L/err_vec.out" 2> /dev/null \
    || bad "err_vec does not stop with 'recomp: unsupported instruction 0x$word at 0x$addr'"
fi
if test -s "$L/err_insn.elf"; then
  aarch64-linux-gnu-objdump -d "$L/err_insn.elf" | grep -E '[[:space:]]fadd[[:space:]]+h[0-9]' > /dev/null || bad "err_insn's fadd is not half precision"
fi
grep -qE '^recomp: no code at 0x[0-9a-f]+$' "$L/err_dispatch.out" 2> /dev/null || bad "err_dispatch does not stop with 'recomp: no code at 0x...'"
grep -qE '^recomp: bad guest address 0x10 at 0x[0-9a-f]+$' "$L/err_addr.out" 2> /dev/null || bad "err_addr does not stop with 'recomp: bad guest address 0x10 at 0x...'"
grep -qE '^recomp: bad guest address 0x[0-9a-f]+ at 0x[0-9a-f]+$' "$L/err_edge.out" 2> /dev/null || bad "err_edge does not stop with 'recomp: bad guest address ...'"
if test -s "$L/cswitch.elf"; then
  aarch64-linux-gnu-objdump -d "$L/cswitch.elf" | grep -qE '[[:space:]]br[[:space:]]+x[0-9]+' || bad "cswitch has no br: its switch is not a jump table"
fi
printf 'int main(void){return 0;}\n' > "$L/dyn.c"
gcc -o "$L/x86.elf" "$L/dyn.c" 2> /dev/null
aarch64-linux-gnu-gcc -no-pie -o "$L/dyn.elf" "$L/dyn.c" 2> /dev/null
aarch64-linux-gnu-gcc -pie -fPIE -o "$L/pie.elf" "$L/dyn.c" 2> /dev/null
printf 'not an elf\n' > "$L/text.elf"
if test -s "$L/loops.elf"; then
  python3 - "$L/loops.elf" "$L" << 'EOF3'
import sys
d = bytearray(open(sys.argv[1], 'rb').read()); o = sys.argv[2]
c = bytearray(d); c[4] = 1; open(o + '/class.elf', 'wb').write(c)
e = bytearray(d); e[5] = 2; open(o + '/endian.elf', 'wb').write(e)
open(o + '/trunc.elf', 'wb').write(d[:100])
EOF3
fi
for r in x86.elf dyn.elf pie.elf class.elf endian.elf trunc.elf text.elf; do
  test -s "$L/$r" || { bad "the rejection fixture $r was not made"; continue; }
  mkdir -p "$L/o"; rm -f "$L/o/"*
  python3 "$PY" "$L/$r" "$L/o/out.c" > "$L/rej.log" 2>&1
  rc=$?
  test "$rc" = 2 && grep -q '^recomp: ' "$L/rej.log" || bad "the translator on $r: exit $rc, not 2 with 'recomp: '"
  grep -q Traceback "$L/rej.log" && bad "the translator on $r prints a traceback"
  test -z "$(ls -A "$L/o")" || bad "the translator on $r leaves files behind"
done

python3 - "$L/raw.bin" << 'EOF4'
import random, struct, sys
rng = random.Random(20)
# fixed bits of supported classes: (mask, value) of the opcode bits; the other bits random
classes = [(0x1f000000, 0x11000000), (0x1f200000, 0x0b000000), (0x1f200000, 0x0b200000), (0x1f800000, 0x12000000),
           (0x1f000000, 0x0a000000), (0x1f800000, 0x12800000), (0x1f800000, 0x13000000), (0x1f800000, 0x13800000),
           (0x1fe00000, 0x1a000000), (0x1fe00000, 0x1a800000), (0x1fe00000, 0x1a400000), (0x1fe00000, 0x1ac00000),
           (0x1f000000, 0x1b000000), (0x1fe00000, 0x1ac00000), (0x5fe00000, 0x5ac00000), (0x1f000000, 0x10000000),
           (0x7c000000, 0x14000000), (0xff000010, 0x54000000), (0x7e000000, 0x34000000), (0x7e000000, 0x36000000),
           (0xfffff01f, 0xd503201f), (0xffe0001f, 0xd4000001),
           (0x3b000000, 0x39000000), (0x3b200c00, 0x38000000), (0x3b200c00, 0x38000400), (0x3b200c00, 0x38000c00),
           (0x3b200c00, 0x38200800), (0x3b000000, 0x18000000), (0x3a000000, 0x28000000), (0x3f000000, 0x08000000),
           (0xfc000000, 0x94000000), (0xfe1f0000, 0xd61f0000),
           (0x5f200000, 0x1e200000), (0x5f000000, 0x1f000000), (0x9f200400, 0x0e200400), (0x9f200c00, 0x0e200000),
           (0x9f000400, 0x0f000400), (0x3b000000, 0x3d000000), (0x3a000000, 0x2c000000), (0x3b200c00, 0x3c000000),
           (0x3b200c00, 0x3c200800), (0x3b000000, 0x1c000000), (0xbfbf0000, 0x0c000000)]
words = []
for i in range(20000):
    if i % 2:
        words.append(rng.getrandbits(32))
    else:
        m, v = classes[rng.randrange(len(classes))]
        words.append((rng.getrandbits(32) & ~m) | v)
open(sys.argv[1], 'wb').write(b''.join(struct.pack('<I', w) for w in words))
EOF4
if python3 "$PY" --raw "$L/raw.bin" 400000 "$L/raw.c" > "$L/raw.log" 2>&1; then
  gcc -std=c11 -O2 -Wall -Wextra -Werror -include "$RT/guest.h" -c -o "$L/raw.o" "$L/raw.c" > "$L/rawcc.log" 2>&1 \
    || bad "the C for 20,000 random words does not compile with -Werror (log: $L/rawcc.log)"
else
  bad "the translator fails on random words (log: $L/raw.log)"
fi

# 4b. Random differential test (decision 9)
for seed in 1 2; do
  g="$L/fpgen$seed"
  if python3 "$TT/fpgen.py" "$seed" "$g.S" > "$g.gen.log" 2>&1 && build "$g.S" "$g.elf" 2> "$g.as.log" \
    && python3 "$PY" "$g.elf" "$g.c" > "$g.tr.log" 2>&1; then
    python3 "$PY" --stats "$g.elf" > "$g.stats" 2>&1
    tail -n 1 "$g.stats" | grep -qx 'unsupported: 0' || bad "fpgen seed $seed uses unsupported instructions"
    while IFS= read -r v; do grep -qxF "$v" "$g.stats" || bad "fpgen seed $seed does not test list entry '$v'"; done < "$L/vlist.txt"
    for m in $FPS FCVT FCVTNS FCVTNU FCVTAS FCVTAU FCVTPS FCVTPU FCVTMS FCVTMU FCVTZS FCVTZU SCVTF UCVTF; do
      grep -qE "^$m (S|D) " "$g.stats" || bad "fpgen seed $seed does not test $m"
    done
    timeout 300 qemu-aarch64 "$g.elf" > "$g.qemu" 2>&1 || bad "fpgen seed $seed fails under qemu-aarch64"
    test "$(wc -l < "$g.qemu")" -ge 5000 || bad "fpgen seed $seed prints fewer than 5,000 lines"
    s0=$(date +%s)
    timeout 600 gcc -std=c11 -O2 -Wall -Wextra -Werror -include "$RT/guest.h" -o "$g.host" "$g.c" "$RT/runtime.c" -lm > "$g.cc.log" 2>&1 \
      || bad "fpgen seed $seed: host build failed (log: $g.cc.log)"
    timeout 300 "$g.host" > "$g.hout" 2>&1; cmp -s "$g.qemu" "$g.hout" || bad "fpgen seed $seed: host output differs from qemu-aarch64"
    s1=$(date +%s)
    timeout 600 powerpc64-linux-gnu-gcc -std=c11 -O2 -mcpu=cell -Wall -Wextra -Werror -static -include "$RT/guest.h" -o "$g.be" "$g.c" "$RT/runtime.c" > "$g.be.log" 2>&1 \
      || bad "fpgen seed $seed: big-endian build failed (log: $g.be.log)"
    echo "fpgen seed $seed: host compile $((s1 - s0)) s, powerpc64 compile+link $(( $(date +%s) - s1 )) s (recorded, not checked)"
    powerpc64-linux-gnu-gcc -std=c11 -O2 -mcpu=cell -include "$RT/guest.h" -c -o "$g.be.o" "$g.c" 2> /dev/null \
      && powerpc64-linux-gnu-nm -u "$g.be.o" | awk '{print $NF}' | grep -v '^rt_' | grep -q . \
      && bad "fpgen seed $seed: the powerpc64 object references non-runtime symbols"
    timeout 600 qemu-ppc64 "$g.be" > "$g.bout" 2>&1; cmp -s "$g.qemu" "$g.bout" || bad "fpgen seed $seed: big-endian output differs from qemu-aarch64"
  else
    bad "fpgen seed $seed could not be generated, built or translated (logs: $g.*.log)"
  fi
done

# 4c. A single-site FSQRT, compiled as the lanes do (runtime and generated C in one unit), needs no maths library
cat > "$L/sq.S" << 'EOFSQ'
        .text
        .globl _start
_start: fmov    s1, #2.0
        fsqrt   s0, s1
        fmov    d1, #2.0
        fsqrt   d0, d1
        mov     x0, #0
        mov     x8, #93
        svc     #0
EOFSQ
if build "$L/sq.S" "$L/sq.elf" 2> /dev/null && python3 "$PY" "$L/sq.elf" "$L/sq.c" > /dev/null 2>&1; then
  printf '#include "%s/%s/runtime.c"\n#include "%s/sq.c"\n' "$REPO" "$RT" "$L" > "$L/sqone.c"
  gcc -std=c11 -O2 -include "$RT/guest.h" -c -o "$L/sqh.o" "$L/sqone.c" 2> /dev/null \
    && nm -u "$L/sqh.o" | grep -qE '[[:space:]]sqrtf?$' && bad "a single-site FSQRT calls sqrt on host gcc"
  powerpc64-linux-gnu-gcc -std=c11 -O2 -mcpu=cell -static -include "$RT/guest.h" -o "$L/sqbe" "$L/sqone.c" > "$L/sqbe.log" 2>&1 \
    || bad "a single-site FSQRT does not link in the big-endian lane's way (log: $L/sqbe.log)"
  ( unset PS3DEV PSL1GHT; source tools/ps3dev-env.sh > /dev/null 2>&1
    ppu-gcc -std=c11 -O2 -include "$RT/guest.h" -c -o "$L/sqp.o" "$L/sqone.c" && ppu-nm -u "$L/sqp.o" ) 2> /dev/null \
    | grep -qE '[[:space:]]sqrtf?$' && bad "a single-site FSQRT calls sqrt with ppu-gcc"
else
  bad "the single-site FSQRT program could not be built or translated"
fi

# 4d. C library (023)
printf '%s\n' $LIBNAMES | sort > "$L/lib.want"
python3 "$PY" --lib-list > "$L/lib.got" 2> "$L/lib.err" || bad "recomp.py --lib-list failed"
sort "$L/lib.got" | cmp -s - "$L/lib.want" || bad "recomp.py --lib-list is not the 34 names of decision 3"
awk '/^<!-- lib-list -->$/ {on=1; next} /^<!-- \/lib-list -->$/ {on=0} on && !/^```/ && NF' docs/translator.md | sort > "$L/lib.docs"
cmp -s "$L/lib.docs" "$L/lib.want" || bad "the docs' wrapper list is not the 34 names of decision 3"
: > "$L/libcalls.all"
for p in $LPROGS; do
  test -s "$L/$p.elf.map" || { bad "no map for $p"; continue; }
  aarch64-linux-gnu-nm --defined-only "$L/$p.elf.o" | awk '$2 ~ /^[tT]$/ {print $3}' | sort > "$L/own-$p.txt"
  python3 "$PY" --functions "$L/$p.elf" --map "$L/$p.elf.map" > "$L/fn-$p.txt" 2>&1 || bad "--functions failed on $p"
  cmp -s "$L/own-$p.txt" "$L/fn-$p.txt" || bad "--functions on $p is not exactly the program's own functions"
  python3 "$PY" --lib-calls "$L/$p.elf" --map "$L/$p.elf.map" >> "$L/libcalls.all" 2>&1 || bad "--lib-calls failed on $p"
  test "$(wc -c < "$TT/generated/$p.c")" -lt 1000000 || bad "$TT/generated/$p.c is 1 MB or more (decision 11)"
  words=$(aarch64-linux-gnu-readelf -SW "$L/$p.elf.o" | python3 -c '
import re, sys
n = 0
for l in sys.stdin:
    m = re.match(r"\s*\[\s*\d+\]\s+(\S+)\s+(\S+)\s+\S+\s+\S+\s+([0-9a-f]+)\s+\S+\s+([A-Z]*)", l)
    if m and m.group(2) == "PROGBITS" and "X" in m.group(4):
        n += int(m.group(3), 16) // 4
print(n)')
  cases=$(grep -cE 'case UINT64_C\(0x[0-9a-f]+\):' "$TT/generated/$p.c")
  test "$words" -gt 0 && test "$cases" = "$words" || bad "$TT/generated/$p.c has $cases case labels, not the $words code words of $p's own object"
  grep -qF "$L" "$TT/generated/$p.c" && bad "$TT/generated/$p.c contains a build path"
done
for n in $LIBNAMES; do grep -qx "$n" "$L/libcalls.all" || bad "no lane program calls $n"; done
# cexit: stdout, stderr and exit status against qemu-aarch64, host and big-endian
if buildlib cexit "$L/cexit.elf" 2> "$L/as-cexit.log" && python3 "$PY" "$L/cexit.elf" "$L/cexit.c" --map "$L/cexit.elf.map" > "$L/tr-cexit.log" 2>&1; then
  rq=0; timeout 60 qemu-aarch64 "$L/cexit.elf" > "$L/cexit.q1" 2> "$L/cexit.q2" || rq=$?
  test "$rq" = 3 || bad "cexit under qemu-aarch64 exits $rq, not 3"
  test -s "$L/cexit.q1" && test -s "$L/cexit.q2" || bad "cexit does not write to both stdout and stderr under qemu-aarch64"
  printf '#include "%s/%s/runtime.c"\n#include "%s/cexit.c"\n' "$REPO" "$RT" "$L" > "$L/cexit-main.c"
  if gcc -std=c11 -O2 -Wall -Wextra -Werror -o "$L/cexit.host" "$L/cexit-main.c" -lm > "$L/cc-cexit.log" 2>&1; then
    rh=0; "$L/cexit.host" > "$L/cexit.h1" 2> "$L/cexit.h2" || rh=$?
    test "$rh" = 3 && cmp -s "$L/cexit.q1" "$L/cexit.h1" && cmp -s "$L/cexit.q2" "$L/cexit.h2" \
      || bad "translated cexit on the host differs from qemu-aarch64 (exit $rh)"
  else
    bad "cexit does not build on the host (log: $L/cc-cexit.log)"
  fi
  if powerpc64-linux-gnu-gcc -std=c11 -O2 -mcpu=cell -Wall -Wextra -Werror -static -o "$L/cexit.be" "$L/cexit-main.c" > "$L/be-cexit.log" 2>&1; then
    rb=0; timeout 60 qemu-ppc64 "$L/cexit.be" > "$L/cexit.b1" 2> "$L/cexit.b2" || rb=$?
    test "$rb" = 3 && cmp -s "$L/cexit.q1" "$L/cexit.b1" && cmp -s "$L/cexit.q2" "$L/cexit.b2" \
      || bad "translated cexit in the big-endian way differs from qemu-aarch64 (exit $rb)"
  else
    bad "cexit does not build for big-endian (log: $L/be-cexit.log)"
  fi
else
  bad "cexit could not be built or translated (logs in $L)"
fi
# error programs
if buildlib err_lib "$L/err_lib.elf" 2> /dev/null; then
  mkdir -p "$L/el"; python3 "$PY" "$L/err_lib.elf" "$L/el/out.c" --map "$L/err_lib.elf.map" > "$L/err_lib.log" 2>&1; re=$?
  test "$re" = 2 && grep -qE '^recomp: library function fopen called at 0x[0-9a-f]+ is not replaced$' "$L/err_lib.log" \
    || bad "err_lib: translation exit $re, not 2 with 'recomp: library function fopen called at 0x... is not replaced'"
  test -z "$(ls -A "$L/el")" || bad "the translator leaves files behind on err_lib"
else
  bad "err_lib does not build"
fi
for e in err_fmt err_free; do
  if buildlib "$e" "$L/$e.elf" 2> /dev/null && python3 "$PY" "$L/$e.elf" "$L/$e.c" --map "$L/$e.elf.map" > /dev/null 2>&1; then
    printf '#include "%s/%s/runtime.c"\n#include "%s/%s.c"\n' "$REPO" "$RT" "$L" "$e" > "$L/$e-main.c"
    if gcc -std=c11 -O2 -Wall -Wextra -Werror -o "$L/$e.host" "$L/$e-main.c" -lm > "$L/cc-$e.log" 2>&1; then
      rc=0; "$L/$e.host" > "$L/$e.out" 2>&1 || rc=$?
      test "$rc" = 3 || bad "translated $e exits $rc, not 3"
    else
      bad "$e does not build on the host (log: $L/cc-$e.log)"
    fi
  else
    bad "$e could not be built or translated"
  fi
done
grep -qE '^recomp: unsupported printf format at 0x[0-9a-f]+$' "$L/err_fmt.out" 2> /dev/null || bad "err_fmt does not stop with 'recomp: unsupported printf format at 0x...'"
grep -qE '^recomp: bad free of 0x[0-9a-f]+ at 0x[0-9a-f]+$' "$L/err_free.out" 2> /dev/null || bad "err_free does not stop with 'recomp: bad free of 0x... at 0x...'"

# 5. ppu-gcc
if ( unset PS3DEV PSL1GHT; source tools/ps3dev-env.sh > /dev/null 2>&1; command -v ppu-gcc > /dev/null ); then
  for p in $PROGS; do
    ( unset PS3DEV PSL1GHT; source tools/ps3dev-env.sh > /dev/null 2>&1
      ppu-gcc -std=c11 -O2 -Wall -Wextra -Werror -include "$RT/guest.h" -c -o "$L/ppu-$p.o" "$TT/generated/$p.c" \
        && ppu-gcc -std=c11 -O2 -Wall -Wextra -Werror -c -o "$L/ppu-rt.o" "$RT/runtime.c" ) > "$L/ppu-$p.log" 2>&1 \
      || bad "ppu-gcc does not compile $p with the runtime (log: $L/ppu-$p.log)"
    ( unset PS3DEV PSL1GHT; source tools/ps3dev-env.sh > /dev/null 2>&1
      ppu-nm -u "$L/ppu-$p.o" ) 2> /dev/null | awk '{print $NF}' | grep -v '^rt_' > "$L/ppu-und-$p.txt"
    test -s "$L/ppu-und-$p.txt" && bad "the ppu-gcc object of $p references non-runtime symbols: $(tr '\n' ' ' < "$L/ppu-und-$p.txt")"
    powerpc64-linux-gnu-gcc -std=c11 -O2 -mcpu=cell -Wall -Wextra -Werror -include "$RT/guest.h" -c -o "$L/be-$p.o" "$TT/generated/$p.c" 2> /dev/null \
      && powerpc64-linux-gnu-nm -u "$L/be-$p.o" | awk '{print $NF}' | grep -v '^rt_' | grep -q . \
      && bad "the powerpc64 object of $p references non-runtime symbols"
  done
else
  bad "ppu-gcc not found (tools/ps3dev-env.sh)"
fi

  # the runtime itself: only rt_ names and the C library calls 020 and 021 already made
  RTOK='^(rt_.*|write|exit|_exit|calloc|malloc|free|memcpy|memset|memmove|memcmp|memchr|strlen|strcmp|strncmp|strcpy|strncpy|strcat|strchr|strrchr|strstr|fprintf|printf|fputs|fputc|fflush|fwrite|snprintf|stderr|stdout|abort|_impure_ptr|__getreent|__fprintf_chk|__fwrite_chk|__snprintf_chk|__memcpy_chk|__memmove_chk|__memset_chk|__strcpy_chk|__strncpy_chk|__strcat_chk|__stack_chk_.*|_GLOBAL_OFFSET_TABLE_|\.TOC\.)$'
  ( unset PS3DEV PSL1GHT; source tools/ps3dev-env.sh > /dev/null 2>&1; ppu-nm -u "$L/ppu-rt.o" ) 2> /dev/null \
    | awk '{print $NF}' | grep -vE "$RTOK" > "$L/ppu-und-rt.txt"
  test -s "$L/ppu-und-rt.txt" && bad "the ppu-gcc runtime object references: $(tr '\n' ' ' < "$L/ppu-und-rt.txt")"
  powerpc64-linux-gnu-gcc -std=c11 -O2 -mcpu=cell -c -o "$L/be-rt.o" "$RT/runtime.c" 2> /dev/null \
    && powerpc64-linux-gnu-nm -u "$L/be-rt.o" | awk '{print $NF}' | grep -vE "$RTOK" > "$L/be-und-rt.txt"
  test -s "$L/be-und-rt.txt" && bad "the powerpc64 runtime object references: $(tr '\n' ' ' < "$L/be-und-rt.txt")"

# 6. Docs
for h in Overview Input 'Guest state and memory' 'Generated C' Instructions 'Calls and indirect branches' 'Floating point and vectors' 'C library' 'System calls' Tests Limits; do
  grep -qx "## $h" docs/translator.md 2> /dev/null || bad "docs/translator.md has no '## $h'"
done
for k in 'rt_stop_dispatch' 'no code at' 'g_ld64' '__builtin_bswap' '1 MiB' 'mgeneral-regs-only' 'v[32][2]' 'FPCR' 'default NaN' 'ffp-contract=off' 'fpgen.py' 'vector-list' 'lib-list' '--map' 'IRELATIVE' '__libc_start_main' 'malloc' 'qsort'; do
  grep -qF -- "$k" docs/translator.md || bad "docs/translator.md does not mention $k"
done

# 7. No personal data or email address (file names only); no binaries or build output
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
out=""
while IFS= read -r f; do
  test -f "$f" || continue
  case "$f" in
    docs/images/*-reference.png | tests/assets/*.png | tests/assets/*.glb) continue ;;
    *.o | *.a | *.so | *.elf | *.self | *.pkg | *.vpo | *.fpo | *.gz | *.tgz | *.png | *.PNG | */build/* | build/* | *.pyc)
      out="$out $f"; continue ;;
  esac
  test "$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')" = 7f454c46 && out="$out $f"
done < <( { git ls-files; git ls-files --others --exclude-standard; git ls-files --others --ignored --exclude-standard; } | sort -u)
test -z "$out" || bad "binaries or build output in the repo:$out"
test -z "$(find . -name __pycache__ -not -path './.git/*' 2> /dev/null)" || bad "__pycache__ left in the repo"

# 8. Only files in scope changed since base_sha (this ticket's folder excluded)
P='(arith|logic|muldiv|branch|loops|memory|calls|cfuncs|cswitch|cmem|fp|simd|cfloat|cvec|clib|cheap|cstr)'
N='(clib|cheap|cstr)'
allowed="^(translator/(recomp\\.py|runtime/[a-z_]+\\.[ch])|tests/translator/(libsrc/(clib|cheap|cstr|cexit|err_lib|err_fmt|err_free)\\.c|regenerate\\.sh|generated/$P\\.c|expected/$N\\.txt)|tests/(host|big-endian)/xlat_$N(/main\\.c|\\.expected)|docs/(translator|third-party)\\.md)\$"
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

cd "$REPO" || true
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
