# The checks of ticket 059, read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 059-capture-levels'

SCOPE=('ports/capture/*' docs/capture.md 'tests/switch-host/xlat_capture*' tests/switch-ps3-emulator/capture_frames.expected
  'tests/host/capture_levels*')
REMOVED_TESTS=()
NO_EXPECTED=()
# The menu's fourth row, and a match on NORMAL and one on HARD that is chosen in the menu (the report has each hash).
CHANGED_EXPECTED=(tests/switch-host/xlat_capture.expected tests/switch-host/xlat_capture_match.expected
  tests/switch-ps3-emulator/capture_frames.expected)
PACKAGES=('capture:HCTF00053:Capture the Flag')
PS3_TESTS=()

ticket_before() {
  local x
  cmp tests/switch-host/xlat_capture.expected tests/switch-ps3-emulator/capture_frames.expected ||
    bad "the two expected files of the scripted game differ"
  cmp tests/switch-host/xlat_capture_replays.expected tests/switch-ps3-emulator/capture_replays.expected ||
    bad "the two expected files of the replays differ"
  grep -qx '33 of 33 replays passed' tests/switch-host/xlat_capture_replays.expected || bad "not all 33 replays are expected to pass"
  test "$(find third_party/capture/tests/replays -name '*.rpl' | wc -l)" -eq 33 || bad "there are not 33 replays"
  # HARD is upstream's: the match's three pictures of play are the base's.
  for x in 1600 2200 4240; do
    test "$(grep "^frame $x " tests/switch-host/xlat_capture_match.expected)" = "$(git show "$BASE:tests/switch-host/xlat_capture_match.expected" | grep "^frame $x ")" ||
      bad "picture $x of the match on HARD is not the base's"
  done
  # No N64 button in the game's texts.
  git apply --numstat ports/capture/capture.patch > /dev/null || bad "the patch cannot be read"
  mkdir "$LOGS/059" && cp -R third_party/capture "$LOGS/059/src" && (cd "$LOGS/059/src" && git apply -p1 "$OLDPWD/ports/capture/capture.patch") ||
    bad "the patch does not apply"
  grep -nE '"([^"]*[^A-Z0-9"])?(A|B|Z|L|C)( (BACK|IN|AGAINST|:)[^"]*)?"|(DOWN|UP) \+ [ABZ]\b' "$LOGS/059/src/platform/common/scene.c" &&
    bad "a text of the game names an N64 button"
  rm -rf "$LOGS/059/src"
  return 0
}

ticket_after() {
  local L=$LOGS/059 W n r
  W=$(mktemp -d)

  # The replays and the matches on a big-endian CPU: the lane takes only committed C.
  (
    mkdir "$W/be" && bash tests/switch-host/xlat_capture_replays/generate.sh "$W/be" > "$L/be.log" 2>&1 &&
      powerpc64-linux-gnu-gcc -std=c11 -O2 -static -Wall -Wextra -Werror -Iengine/include -I"$W/be" -o "$W/be/x" \
        tests/switch-host/xlat_capture_replays/main.c -lm >> "$L/be.log" 2>&1 &&
      qemu-ppc64 "$W/be/x" > "$L/be.out" 2>> "$L/be.log"
    echo $? > "$W/be.rc"
  ) &
  (
    mkdir "$W/levels059" "$W/be059" && bash tests/host/capture_levels/generate.sh --build "$W/levels059" > "$L/levels-build.log" 2>&1 &&
      LEVELS_CC='powerpc64-linux-gnu-gcc -static' bash tests/host/capture_levels/generate.sh --build "$W/be059" >> "$L/levels-build.log" 2>&1 &&
      STAGES=3 "$W/levels059/matches" ports/capture/levels 1 1 E3 NX > "$L/matches.le" &&
      STAGES=3 qemu-ppc64 "$W/be059/matches" ports/capture/levels 1 1 E3 NX > "$L/matches.be"
    echo $? > "$W/matches.rc"
  ) &
  # The committed levels and routes are what the tools make.
  (
    mkdir "$W/levels" && bash ports/capture/make-levels.sh "$W/levels" > "$L/levels.log" 2>&1 &&
      diff -r "$W/levels" ports/capture/levels >> "$L/levels.log" 2>&1
    echo $? > "$W/levels.rc"
  ) &
  # The package under make -j3, as tools/package.sh builds it: a warning of the inner make ends that build (053).
  (
    mkdir -p "$W/j/capture" && echo "include $PWD/apps/capture/Makefile" > "$W/j/capture/Makefile" && source tools/ps3dev-env.sh &&
      make -C "$W/j/capture" -j3 pkg > "$L/make-j3.log" 2>&1 && test -s "$W/j/capture/capture.pkg"
    echo $? > "$W/j.rc"
  ) &
  # The counted program.
  (
    mkdir "$W/gen" "$W/src" && bash tests/switch-host/xlat_capture/generate.sh --count "$W/gen" > "$L/count.log" 2>&1 &&
      cp -R translator apps engine "$W/src/" && mkdir -p "$W/src/tests/switch-host" &&
      cp -R tests/switch-host/xlat_sdlaudio "$W/src/tests/switch-host/" &&
      (cd "$W/src" && git apply -p1 "$OLDPWD/$T/count/pixels.patch") >> "$L/count.log" 2>&1 &&
      gcc -std=c11 -O1 -w -DRT_COUNTING=1 -I"$W/src" -I"$W/src/engine/include" -I"$W/gen" -o "$W/count" "$T/count/count.c" -lm \
        >> "$L/count.log" 2>&1
    echo $? > "$W/count.rc"
  ) &
  wait
  test "$(cat "$W/be.rc")" = 0 && cmp "$L/be.out" tests/switch-host/xlat_capture_replays.expected || bad "the replays on a big-endian CPU (059/be.log)"
  test "$(cat "$W/matches.rc")" = 0 && cmp "$L/matches.le" "$L/matches.be" || bad "the matches on a big-endian CPU (059/levels-build.log)"
  test "$(cat "$W/j.rc")" = 0 || bad "the package does not build under make -j3 (059/make-j3.log)"
  test "$(cat "$W/levels.rc")" = 0 || bad "the levels or routes are not what the tools make (059/levels.log)"
  test "$(cat "$W/count.rc")" = 0 || { bad "the counted program does not build (059/count.log)"; rm -rf "$W"; return 0; }

  # The strength, 14 matches on each of six stages (Forest has Arena's routes), with a seed that the tuning did not use. The table is
  # in docs/capture.md. Two jobs of these run beside four of the speed's.
  (
    printf '%s\n' E3 E6 N3 H3 EN EH NH E- N- | W=$W L=$L xargs -P 2 -I{} bash -c \
      'STAGES=6 "$W/levels059/matches" ports/capture/levels 14 7000 "$1" > "$L/levels.$1"' _ {}
    STAGES=6 "$W/levels059/upstream" ports/capture/levels 14 7000 H3 > "$L/levels.upstream"
  ) &
  # The time of a picture, estimated, on each stage: one player on all levels, four with pads pulled out, and won rounds.
  for r in 'one E' 'one N' 'one H' 'four H' 'four E' 'won H' 'won E'; do for n in 0 1 2 3 4 5 6; do echo "$r $n"; done; done |
    ROMFS=$W/gen/romfs W=$W L=$L xargs -P 4 -L 1 bash -c \
      'RUN=$0 SKILL=$1 STAGE=$2 timeout 60 "$W/count" > "$L/speed.$0.$1.$2" 2>&1; echo $? > "$W/speed.$0.$1.$2"'
  wait
  for r in one.E one.N one.H four.H four.E won.H won.E; do
    for n in 0 1 2 3 4 5 6; do
      tail -n 1 "$L/speed.$r.$n"
      test "$(cat "$W/speed.$r.$n")" = 0 || bad "a picture is too slow (059/speed.$r.$n)"
    done
  done
  cmp "$L/levels.H3" "$L/levels.upstream" || bad "HARD is not upstream's computer"
  # The other side's share of the rounds, in percent.
  cat "$L"/levels.?? > "$L/levels"
  test "$(wc -l < "$L/levels")" -eq 54 || bad "the table of the levels is not whole"
  share() { # <pair> <least> <most>
    awk -v p="$1" '$1 == p { split($4, r, ":"); a += r[1]; b += r[2] } END { print a + b ? int(100 * b / (a + b)) : -1 }' "$L/levels" > "$W/share"
    echo "$1: the other side wins $(cat "$W/share")%"
    test "$(cat "$W/share")" -ge "$2" && test "$(cat "$W/share")" -le "$3" || bad "$1 is not $2 to $3% (059/levels.$1)"
  }
  share E3 75 100
  share E6 40 100
  share N3 10 40
  share H3 0 2
  # On every stage the stronger level wins more rounds. Alone each scores there, never stands over 5 s, and at most 10% of the time.
  awk '{ split($4, r, ":") } $1 ~ /^(EN|EH|NH)$/ && r[2] <= r[1] { print; n = 1 }
    $1 ~ /-$/ && (r[1] == 0 || r[2] || $14 > 5 || $12 + 0 > 10) { print; n = 1 } END { exit n }' "$L/levels" ||
    bad "a level is out of order, or does nothing alone (the lines above)"

  # The sheets, sounds and tunes are the committed list's, all of them and no other.
  (cd "$W/gen/romfs" && find sheets audio music -type f | LC_ALL=C sort | xargs sha256sum) > "$L/romfs.sha256"
  diff ports/capture/romfs.sha256 "$L/romfs.sha256" > "$L/sheets.log" ||
    bad "the sheets, sounds or tunes are not those of ports/capture/romfs.sha256 (059/sheets.log)"

  # A missing file, a short one, and routes of another level end the program with a message.
  stops() { # <stage> <message>
    ROMFS=$W/bad RUN=one SKILL=E STAGE=$1 timeout 60 "$W/count" > "$L/stop.log" 2>&1
    test $? = 1 && grep -q "^capture: $2" "$L/stop.log" || bad "the game does not stop with 'capture: $2'"
    rm -rf "$W/bad"
  }
  cp -R "$W/gen/romfs" "$W/bad" && rm "$W/bad/sheets/font.rgba" && stops 0 'cannot read romfs:/sheets/font.rgba'
  cp -R "$W/gen/romfs" "$W/bad" && head -c 900 "$W/gen/romfs/sheets/p1.rgba" > "$W/bad/sheets/p1.rgba" && stops 0 'not a sheet: p1'
  cp -R "$W/gen/romfs" "$W/bad" && cp "$W/bad/levels/snow.nav" "$W/bad/levels/forest.nav" && stops 1 'the routes do not fit the level forest.lvl'
  cp -R "$W/gen/romfs" "$W/bad" && head -c 100 "$W/gen/romfs/levels/forest.lvl" > "$W/bad/levels/forest.lvl" && stops 1 'not a level: forest.lvl'

  cp -R "$W/gen/romfs" "$W/bad" && rm "$W/bad/music/menu.adp" && stops 0 'cannot read romfs:/music/menu.adp'
  cp -R "$W/gen/romfs" "$W/bad" && head -c 90000 "$W/gen/romfs/music/match.adp" > "$W/bad/music/match.adp" && stops 0 'not a tune: match'

  # The package itself, unpacked, has every file of a second build, byte for byte, and with them the credits.
  mkdir "$W/unpacked"
  (source tools/ps3dev-env.sh && cd "$W/unpacked" && pkg -x "$PACKAGE_DIR/capture/capture.pkg") > "$L/unpack.log" 2>&1 ||
    bad "the package cannot be unpacked (059/unpack.log)"
  n=$(echo "$W"/unpacked/*/USRDIR/romfs)
  diff -r "$W/gen/romfs" "$n" > "$L/romfs.log" 2>&1 || bad "the package's files are not those of another build (059/romfs.log)"
  test "$(ls "$n/music" | tr '\n' ' ')" = 'match.adp menu.adp ' || bad "the package does not have the two tunes"
  cmp ports/capture/CREDITS.txt "$n/CREDITS.txt" || bad "the package has no CREDITS.txt"
  rm -rf "$W"
  return 0
}
