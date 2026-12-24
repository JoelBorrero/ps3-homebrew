# The checks of ticket 045 (package versions), read by tools/checks.sh, which runs the lanes, tests/tools/run.sh (with
# package_test.sh) and the common checks:
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 045-lanes-and-tools'

SCOPE=(AGENTS.md 'apps/*/Makefile' tests/ps3-emulator/xlat_cthreads/Makefile tests/tools/package_test.sh tools/package.sh
  docs/{assessment,basics3d,breakout,first-triangle,hello-ps3,input,kart,nxhello,sdlrender,split,sprites-and-text,starfall,toolchain,translator}.md)
REMOVED_TESTS=()
NO_EXPECTED=()
CHANGED_EXPECTED=()
# ticket_after builds the packages: all the programs whose Makefile changed, with make -j4, and again after a change.
PACKAGES=()
PS3_TESTS=()

rows() { awk '!/^#/ {t = $0; sub(/^[^ ]+ +[^ ]+ +[^ ]+ +/, "", t); print $1 "|" $2 "|" $3 "|" t}' apps/versions.txt; }
copy_repo() { # <folder>: the files that git names
  mkdir -p "$1" && { git ls-files -z && git ls-files -z --others --exclude-standard; } | sort -zu \
    | while IFS= read -r -d '' f; do test ! -e "$f" || printf '%s\0' "$f"; done | tar --null -T - -cf - | tar -xf - -C "$1"
}

ticket_before() { # the table, against the Makefiles of the base and of now
  local w id v p t want r f d
  w=$(mktemp -d) && mkdir "$w/base" && git archive "$BASE" apps tests tools | tar -xf - -C "$w/base" || bad "cannot unpack the base"
  facts() ( # <repo> <program> [setting]: title, APPID and content id, from make itself
    source tools/ps3dev-env.sh
    if test -d "$1/tests/ps3-emulator/$2"; then set -- "$1" "tests/ps3-emulator/$2" "${@:3}"
    elif test -d "$1/apps/$2"; then set -- "$1" "apps/$2" "${@:3}"
    else set -- "$1" apps/sdlrender "SDLRENDER_PROGRAM=$2" "${@:3}"; fi
    mkdir -p "$w/empty" && make -s -C "$w/empty" -f "$1/$2/Makefile" PS3_REPO="$1" "${@:3}" --eval 'facts: ; @echo "$(TITLE)|$(APPID)|$(CONTENTID)"' facts 2>&1
  )
  test "$(rows | wc -l)" = 19 || bad "apps/versions.txt does not have 19 rows"
  while IFS='|' read -r id v p t; do
    [[ $v =~ ^[0-9]{2}\.[0-9]{2}$ ]] && test "$((10#${v/./}))" -ge 100 || bad "the version of $p is '$v'"
    want="$t|$id|UP0001-${id}_00-0000000000000000"
    for r in "$w/base" "$PWD"; do
      f=$(facts "$r" "$p")
      test "$f" = "$want" || bad "$p in ${r##*/} is '$f', and the table says '$want'"
    done
  done < <(rows)
  for d in apps/*/; do
    d=$(basename "$d")
    test "$(rows | cut -d'|' -f3 | grep -cx "$d")" = 1 || bad "$d does not have one row"
  done
  test "$(facts "$PWD" breakout BREAKOUT_PROFILE=1)" = 'Switch Breakout Profile|HBKR00026|UP0001-HBKR00026_00-0000000000000000' || bad "the profiling build does not have its own title"
  test "$(grep -lE '^pkg:' apps/*/Makefile | wc -l)" = 10 || bad "not 10 Makefiles in apps/ with a pkg rule"
  ! grep -nE '^pkg:.*OUTPUT' apps/*/Makefile tests/ps3-emulator/xlat_cthreads/Makefile || bad "an old pkg rule is left"
  for f in "${SCOPE[@]}"; do case $f in *.md) grep -q 'tools/package\.sh' "$f" || bad "$f does not name tools/package.sh" ;; esac; done
  f=$(git diff --name-only "$BASE" -- '*.c' '*.h' | tr '\n' ' ')
  test -z "$f" || bad "this ticket changes no program: $f"
  rm -rf "$w"
}

ticket_after() { # every program's package with make -j4, twice; and tools/package.sh for the variants, on copies
  local w
  w=$(mktemp -d) && copy_repo "$w/clean" || bad "cannot copy the repo"
  export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
  # No check reads the signed program of the plain builds, and signing takes long. So there it is only copied.
  echo 'cp "$1" "$2"' > "$w/copy"
  field() { sed -n "s/.*'$2': '\([^']*\)'.*/\1/p" "$1"; }
  read_package() { # <folder> <program> <version> <title> <APPID>: with the SDK's tools
    local x=$1/unpacked id=UP0001-${5}_00-0000000000000000 f
    rm -rf "$x"
    mkdir "$x" && (cd "$x" && pkg -x "$1/$2.pkg") > /dev/null && sfo -l "$x/$id/PARAM.SFO" > "$x/sfo" || { echo "cannot read $2.pkg"; return 1; }
    test "$(field "$x/sfo" APP_VER)|$(field "$x/sfo" VERSION)|$(field "$x/sfo" TITLE)|$(field "$x/sfo" TITLE_ID)" = "$3|$3|$4|$5" || { echo "$2.pkg says:"; cat "$x/sfo"; return 1; }
    for f in pkg gnpdrm.pkg; do test "$(head -c 84 "$1/$2.$f" | tail -c 36)" = "$id" || { echo "$2.$f has another content id"; return 1; }; done
    test "$2" != sdlfiles || find "$x/$id/USRDIR/romfs" -type f | grep -q . || { echo "sdlfiles.pkg has no romfs"; return 1; }
  }
  build() { # <program>: make -j4 pkg gives both packages, newer than the program, at 01.00
    local d=$w/plain/$1 row f
    make -j4 -C "$d" pkg SPRX=true SELF="bash $w/copy" FSELF="bash $w/copy" SELF_NPDRM="bash $w/copy" || { echo "$1: make -j4 pkg fails"; return 1; }
    for f in elf pkg gnpdrm.pkg; do test -s "$d/$1.$f" || { echo "no $1.$f"; return 1; }; done
    test "$d/build/pkg/USRDIR/EBOOT.BIN" -nt "$d/$1.elf" && test ! "$d/build/pkg/USRDIR/EBOOT.BIN" -nt "$d/$1.pkg" || { echo "$1.pkg is older than the program"; return 1; }
    row=$(rows | awk -F'|' -v p="$1" '$3 == p')
    read_package "$d" "$1" 01.00 "${row##*|}" "${row%%|*}"
  }
  plain() ( # <program>: in a clean folder, then again after a change of its source, in a copy of the repo of its own
    source tools/ps3dev-env.sh
    p=$1 d=$w/plain/$1 mark=checks045-new-program
    export PS3_REPO=$w/repo/$p
    mkdir -p "$d" "$w/repo" && cp -R "$w/clean" "$PS3_REPO" || exit 1
    src=$PS3_REPO/apps/$p/source/main.c
    if test "$p" = xlat_cthreads; then cp -R "$PS3_REPO/tests/ps3-emulator/$p/." "$d/" && src=$d/source/main.c
    elif test -d "apps/$p"; then echo "include $PS3_REPO/apps/$p/Makefile" > "$d/Makefile"
    else printf 'SDLRENDER_PROGRAM := %s\ninclude %s/apps/sdlrender/Makefile\n' "$p" "$PS3_REPO" > "$d/Makefile"; fi
    test -f "$src" || src=$PS3_REPO/apps/sdlrender/source/main.c # sdlfiles and starfall
    build "$p" || exit 1
    ! grep -aq "$mark" "$d/build/$p.elf" && cp "$d/$p.pkg" "$d/first.bin" || { echo "$p has the mark too early"; exit 1; }
    printf '\nextern const char checks045[];\nconst char checks045[] __attribute__((used)) = "%s";\n' "$mark" >> "$src"
    build "$p" || exit 1
    grep -aq "$mark" "$d/build/$p.elf" && ! cmp -s "$d/first.bin" "$d/$p.pkg" || { echo "$p.pkg has the old program"; exit 1; }
  )
  hand_over() ( # <program> <title> <APPID> [setting]: tools/package.sh on a copy of the repo, all rows at 01.00
    source tools/ps3dev-env.sh
    c=$w/hand/$1
    mkdir -p "$c" && cp -R "$w/clean" "$c/repo" && cd "$c/repo" || exit 1
    sed -i 's/^\([A-Z0-9]\{9\} *\)[0-9][0-9]\.[0-9][0-9]/\101.00/' apps/versions.txt
    git init -q && git add -A && git -c user.name=t -c user.email=t commit -qm t || exit 1
    PACKAGE_OUT=$c/out bash tools/package.sh "$1" ${4:+"$4"} && read_package "$c/out/$1-01.01" "$1" 01.01 "$2" "$3" || exit 1
    test "$(git diff -U0 | grep -E '^[+-][A-Z]' | tr -s ' ' | cut -d' ' -f1-3)" = "$(printf -- '-%s 01.00 %s\n+%s 01.01 %s' "$3" "$1" "$3" "$1")" || { echo "not only the row of $1 changed"; git diff; exit 1; }
  )
  run() { # <name> <command>: its own log, and a failure when it does not exit 0
    local name=$1 t=$SECONDS
    shift
    "$@" > "$LOGS/ticket.$name.log" 2>&1 || { bad "$name failed (ticket.$name.log)"; tail -n 25 "$LOGS/ticket.$name.log"; }
    echo "$name: $((SECONDS - t)) s" | tee -a "$w/ran"
  }
  each() { local n; for n in "$@"; do run "$n" plain "$n"; done; }
  # Six chains of about the same length: this runs alone, after the lanes.
  ( each starfall nxhello ) &
  ( each sdlrender breakout ) &
  ( each sdlfiles hello; run hand_breakout hand_over breakout 'Switch Breakout Profile' HBKR00026 BREAKOUT_PROFILE=1 ) &
  ( each xlat_cthreads kart ) &
  ( run hand_sdlfiles hand_over sdlfiles 'SDL2 files test' HSDL00039
    run hand_cthreads hand_over xlat_cthreads 'Translated cthreads (store buffering)' HBKR00033 CTHREADS_SB_REPORT=1 ) &
  ( run hand_kart hand_over kart 'Kart Racer Replay' HBKR00017 KART_REPLAY=1; each basics3d input split sprites triangle ) &
  wait
  test "$(wc -l < "$w/ran")" = 17 || bad "not all 17 package jobs came to their end"
  rm -rf "$w"
}
