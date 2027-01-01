# The checks of ticket 063, read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 063-mallard'

SCOPE=('third_party/mallard/*' 'ports/mallard/*' apps/mallard/Makefile apps/sdlrender/Makefile apps/sdlrender/source/main.c .gitignore
  'tests/host/mallard_match*' 'tests/host/mallard_rules*' 'tests/switch-host/xlat_mallard*' 'tests/switch-ps3-emulator/mallard_frames*'
  docs/mallard.md docs/sdlrender.md docs/third-party.md)
REMOVED_TESTS=()
NO_EXPECTED=()
CHANGED_EXPECTED=()
PACKAGES=('mallard:HMAL00063:Mallard')
PS3_TESTS=()

ticket_before() {
  local L=$LOGS/063 p=third_party/mallard
  mkdir -p "$L"
  cmp tests/switch-host/xlat_mallard.expected tests/switch-ps3-emulator/mallard_frames.expected || bad "the two expected files of the scripted game differ"
  # Hydra Harmonics and all that both games share are as before.
  git diff --quiet "$BASE" -- ports/hydra ports/libdragon translator engine third_party/hydra 'tests/host/hydra_*' 'tests/switch-host/xlat_hydra*' \
    'tests/switch-ps3-emulator/hydra_frames*' || bad "Hydra Harmonics, libdragon's stand-in, the translator or the engine changed"
  # Upstream's files are upstream's (upstream.blobs has the ids that git gives them at the commit), all of them and no other but UPSTREAM.md.
  (cd $p && find . -type f ! -name UPSTREAM.md | sed 's|^\./||' | LC_ALL=C sort | while read -r f; do echo "$(git hash-object --no-filters "$f") $f"; done) > "$L/blobs"
  LC_ALL=C sort -k 2 "$T/upstream.blobs" | diff - "$L/blobs" > "$L/blobs.log" || bad "third_party/mallard is not upstream's files (063/blobs.log)"
  # No picture, font, tune or sound but our icon.
  find $p ports/mallard apps/mallard -type f | grep -vE '\.([ch]|md|py|sh|patch|sha256|txt)$|/(LICENSE|Makefile)$' | grep -vx ports/mallard/ICON0.PNG &&
    bad "a file that the plan leaves out is there"
  return 0
}

ticket_after() {
  local L=$LOGS/063 W n r x
  W=$(mktemp -d)

  # The rules: the computer players with five seeds, and all of the lane's test on a big-endian CPU, which that lane cannot do with generated files.
  (
    mkdir "$W/rules" && bash tests/host/mallard_rules/generate.sh "$W/rules" > "$L/rules.log" 2>&1 &&
      powerpc64-linux-gnu-gcc -std=c11 -O2 -static -Wall -Wextra -Werror -ffp-contract=off -Iengine/include -I"$W/rules" -o "$W/rules/be" \
        tests/host/mallard_rules/main.c -lm >> "$L/rules.log" 2>&1 &&
      gcc -std=c11 -O2 -Wall -Wextra -Werror -Iengine/include -I"$W/rules" -o "$W/rules/x" tests/host/mallard_rules/main.c -lm >> "$L/rules.log" 2>&1 &&
      { seq 0 6 | xargs -P 3 -I{} bash -c 'qemu-ppc64 "$0/be" part {} > "$0/be.{}" 2>&1' "$W/rules" &&
        for l in 0 1 2; do for s in 0 1 2 3 4; do echo "$l $s"; done; done |
        xargs -P 3 -L 1 bash -c '"$0/x" strength "$1" 100 "$2" > "$0/table.$1.$2" 2>&1' "$W/rules"; }
    echo $? > "$W/rules.rc"
  ) &
  # The same on x86-64 with the sanitizers, and the matches with them.
  (
    mkdir "$W/san" && bash tests/host/mallard_rules/generate.sh "$W/san" > "$L/sanitizers.log" 2>&1 &&
      gcc -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror -Iengine/include -I"$W/san" -o "$W/san/x" \
        tests/host/mallard_rules/main.c -lm >> "$L/sanitizers.log" 2>&1 &&
      { seq 0 6 | xargs -P 2 -I{} bash -c 'ASAN_OPTIONS=detect_leaks=0 "$0/x" part {} > "$0/out.{}" 2> "$0/err.{}"' "$W/san"; }
    echo $? > "$W/san.rc"
  ) &
  (
    mkdir "$W/match" && bash tests/host/mallard_match/generate.sh "$W/match" > "$L/match.log" 2>&1 &&
      gcc -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror -Iengine/include -I"$W/match" -o "$W/match/x" \
        tests/host/mallard_match/main.c tests/host/mallard_match/sdl.c -lm >> "$L/match.log" 2>&1 &&
      ASAN_OPTIONS=detect_leaks=0 "$W/match/x" > "$L/match.out" 2>> "$L/match.log" && cmp tests/host/mallard_match.expected "$L/match.out" >> "$L/match.log" 2>&1
    echo $? > "$W/match.rc"
  ) &
  # The files are the committed list's when they are made again, all of them and no other.
  (
    mkdir "$W/files" && bash ports/mallard/make-files.sh "$W/files" > "$L/files.log" 2>&1 &&
      (cd "$W/files" && find . -type f | sed 's|^\./||' | LC_ALL=C sort | xargs sha256sum) | diff ports/mallard/romfs.sha256 - >> "$L/files.log" 2>&1
    echo $? > "$W/files.rc"
  ) &
  # The counted program, and then whole rounds with it.
  (
    mkdir "$W/gen" "$W/src" && bash tests/switch-host/xlat_mallard/generate.sh --count "$W/gen" > "$L/count.log" 2>&1 &&
      cp -R translator apps engine ports "$W/src/" && mkdir -p "$W/src/tests/switch-host" &&
      cp -R tests/switch-host/xlat_sdlaudio "$W/src/tests/switch-host/" &&
      (cd "$W/src" && git apply -p1 "$OLDPWD/$T/count/pixels.patch") >> "$L/count.log" 2>&1 &&
      gcc -std=c11 -O1 -w -DRT_COUNTING=1 -I"$W/src" -I"$W/src/engine/include" -I"$W/gen" -o "$W/count" "$T/count/count.c" -lm \
        >> "$L/count.log" 2>&1
    echo $? > "$W/count.rc"
    printf '%s\n' match one four | ROMFS=$W/gen/romfs W=$W L=$L xargs -P 3 -I{} bash -c \
      'RUN={} timeout 180 "$W/count" > "$L/round.{}" 2>&1; echo $? > "$W/round.{}"'
  ) &
  wait
  cat "$W"/rules/be.? 2> /dev/null > "$L/be.out"
  test "$(cat "$W/rules.rc")" = 0 && sed '$d' tests/host/mallard_rules.expected | cmp - "$L/be.out" || bad "the rules on a big-endian CPU (063/rules.log, 063/be.out)"
  cat "$W"/san/out.? > "$L/sanitizers.out" 2> /dev/null; cat "$W"/san/err.? >> "$L/sanitizers.log" 2> /dev/null
  test "$(cat "$W/san.rc")" = 0 && sed '$d' tests/host/mallard_rules.expected | cmp - "$L/sanitizers.out" ||
    bad "the rules with the address and undefined-behaviour sanitizers (063/sanitizers.log)"
  test "$(cat "$W/match.rc")" = 0 || bad "the matches with the address and undefined-behaviour sanitizers (063/match.log)"
  # The plan's targets: the mean of the five seeds, in percent. Each model wins less often from level to level, and tapping gains little.
  cat "$W"/rules/table.* 2> /dev/null | tee "$L/strength" | awk '
    { level = $1 == "EASY," ? 0 : $1 == "NORMAL," ? 1 : 2; for (i = 9; i < NF; i += 2) p[$i, level] += $(i + 1) / 5; n++ }
    function outside(model, level, low, high) { return p[model, level] < low || p[model, level] > high }
    function gains(model, level, most) { return p[model "-tap3", level] - p[model, level] >= most + 0.5 || p[model "-tap5", level] - p[model, level] >= most + 0.5 }
    END {
      split("clumsy clumsy-tap3 clumsy-tap5 average average-tap3 average-tap5 at-once", names, " ")
      for (k = 1; k <= 7; k++) {
        printf "%-13s EASY %5.1f  NORMAL %5.1f  HARD %5.1f\n", names[k], p[names[k], 0], p[names[k], 1], p[names[k], 2]
        for (l = 0; l < 2; l++)
          if (p[names[k], l + 1] >= p[names[k], l] && p[names[k], l] > 0 && p[names[k], l] < 100) wrong = 1
      }
      if (outside("clumsy", 0, 50, 70) || outside("average", 1, 60, 80) || outside("at-once", 2, 30, 50)) wrong = 1
      if (gains("clumsy", 0, 58) || gains("clumsy", 1, 27) || gains("clumsy", 2, 0)) wrong = 1
      if (gains("average", 0, 0) || gains("average", 1, 19) || gains("average", 2, 9)) wrong = 1
      exit wrong || n != 15
    }' || bad "the computer players are too strong or too weak, or tapping pays (063/strength)"
  test "$(cat "$W/files.rc")" = 0 || bad "the pictures, tunes or sounds are not those of ports/mallard/romfs.sha256 (063/files.log)"
  test "$(cat "$W/count.rc")" = 0 || { bad "the counted program does not build (063/count.log)"; rm -rf "$W"; return 0; }
  for r in match one four; do
    cat "$L/round.$r"
    test "$(cat "$W/round.$r")" = 0 || bad "a whole round or match (063/round.$r)"
  done

  # A missing file and a short one end the program with a message.
  stops() { # <message>
    ROMFS=$W/bad RUN=stop timeout 60 "$W/count" > "$L/stop.log" 2>&1
    test $? = 1 && grep -q "^mallard: $1" "$L/stop.log" || bad "the game does not stop with 'mallard: $1'"
    rm -rf "$W/bad"
  }
  x=$W/gen/romfs
  ROMFS=$x RUN=stop timeout 60 "$W/count" > "$L/stop.log" 2>&1 || bad "the game does not start (063/stop.log)"
  cp -R "$x" "$W/bad" && rm "$W/bad/sheets/duck-3.rgba" && stops 'cannot read romfs:/sheets/duck-3.rgba'
  cp -R "$x" "$W/bad" && head -c 900 "$x/sheets/snowman.rgba" > "$W/bad/sheets/snowman.rgba" && stops 'not a sprite: snowman'
  cp -R "$x" "$W/bad" && rm "$W/bad/audio/win.wav" && stops 'cannot read romfs:/audio/win.wav'
  cp -R "$x" "$W/bad" && head -c 9000 "$x/audio/menu.wav" > "$W/bad/audio/menu.wav" && stops 'not a sound: menu'

  # The package itself, unpacked, has every file of a second build, byte for byte, and with them the credits and the licence.
  mkdir "$W/unpacked"
  (source tools/ps3dev-env.sh && cd "$W/unpacked" && pkg -x "$PACKAGE_DIR/mallard/mallard.pkg") > "$L/unpack.log" 2>&1 ||
    bad "the package cannot be unpacked (063/unpack.log)"
  n=$(echo "$W"/unpacked/*/USRDIR/romfs)
  diff -r "$x" "$n" > "$L/romfs.log" 2>&1 || bad "the package's files are not those of another build (063/romfs.log)"
  cmp ports/mallard/ICON0.PNG "$(echo "$W"/unpacked/*/ICON0.PNG)" || bad "the package does not have our icon"
  cmp ports/mallard/CREDITS.txt "$n/CREDITS.txt" || bad "the package has no CREDITS.txt"
  grep -q 'N64brew Game Jam 2024' "$n/CREDITS.txt" && sed -n '/^Copyright (c) 2024 N64brew$/,$p' "$n/CREDITS.txt" | cmp - <(cat third_party/mallard/LICENSE && echo) ||
    bad "CREDITS.txt does not name the game jam or does not end with upstream's licence"
  rm -rf "$W"
  return 0
}
