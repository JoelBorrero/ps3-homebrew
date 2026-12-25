# The checks of ticket 053, read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 053-capture-the-flag'

SCOPE=('third_party/capture/*' 'ports/capture/*' apps/capture/Makefile .gitignore
  apps/sdlrender/Makefile apps/sdlrender/source/main.c translator/runtime/sdl.c
  docs/translator.md docs/capture.md docs/sdlrender.md docs/third-party.md
  'tests/switch-host/xlat_capture*' 'tests/switch-ps3-emulator/capture_*'
  'tests/switch/sdlinput/*' 'tests/host/sdl_input_test*' 'tests/big-endian/sdl_input_test*'
  tests/switch-host/xlat_sdlinput.expected tests/switch-ps3-emulator/sdlinput_frames.expected)
REMOVED_TESTS=()
NO_EXPECTED=()
# A pad that is pulled out is no longer attached (the plan, decision 8).
CHANGED_EXPECTED=(tests/host/sdl_input_test.expected tests/big-endian/sdl_input_test.expected
  tests/switch-host/xlat_sdlinput.expected tests/switch-ps3-emulator/sdlinput_frames.expected)
PACKAGES=('capture:HCTF00053:Capture the Flag' 'starfall:HSTF00040:Starfall')
# All: they compile the runtime, sdl.c included.
PS3_TESTS=()

ticket_before() {
  cmp tests/switch-host/xlat_capture.expected tests/switch-ps3-emulator/capture_frames.expected ||
    bad "the two expected files of the scripted game differ"
  cmp tests/switch-host/xlat_capture_replays.expected tests/switch-ps3-emulator/capture_replays.expected ||
    bad "the two expected files of the replays differ"
  grep -qx '33 of 33 replays passed' tests/switch-host/xlat_capture_replays.expected || bad "not all 33 replays are expected to pass"
  test "$(find third_party/capture/tests/replays -name '*.rpl' | wc -l)" -eq 33 || bad "there are not 33 replays"
  # What the plan leaves out is not there.
  find third_party/capture ports/capture | grep -iE 'roundabout|\.ttf|parallax|tendo|forest_tiles|arena\.png|\.xm$|makefile.*n64|libxm' &&
    bad "a file that the plan leaves out is there"
  test "$(find third_party/capture -name '*.png' | wc -l)" -eq 19 || bad "third_party/capture does not have its 19 pictures"
  # No N64 button in the game's texts.
  git apply --numstat ports/capture/capture.patch > /dev/null || bad "the patch cannot be read"
  mkdir "$LOGS/053" && cp -R third_party/capture "$LOGS/053/src" && (cd "$LOGS/053/src" && git apply -p1 "$OLDPWD/ports/capture/capture.patch") ||
    bad "the patch does not apply"
  grep -nE '"([^"]*[^A-Z0-9"])?(A|B|Z|L|C)( (BACK|IN|AGAINST|:)[^"]*)?"|(DOWN|UP) \+ [ABZ]\b' "$LOGS/053/src/platform/common/scene.c" &&
    bad "a text of the game names an N64 button"
  rm -rf "$LOGS/053/src"
  return 0
}

ticket_after() {
  local L=$LOGS/053 W n r
  W=$(mktemp -d)

  # The replays on a big-endian CPU: the lane takes only committed C.
  (
    mkdir "$W/be" && bash tests/switch-host/xlat_capture_replays/generate.sh "$W/be" > "$L/be.log" 2>&1 &&
      powerpc64-linux-gnu-gcc -std=c11 -O2 -static -Wall -Wextra -Werror -Iengine/include -I"$W/be" -o "$W/be/x" \
        tests/switch-host/xlat_capture_replays/main.c -lm >> "$L/be.log" 2>&1 &&
      qemu-ppc64 "$W/be/x" > "$L/be.out" 2>> "$L/be.log"
    echo $? > "$W/be.rc"
  ) &
  # The committed levels and routes are what the tools make.
  (
    mkdir "$W/levels" && bash ports/capture/make-levels.sh "$W/levels" > "$L/levels.log" 2>&1 &&
      diff -r "$W/levels" ports/capture/levels >> "$L/levels.log" 2>&1
    echo $? > "$W/levels.rc"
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
  test "$(cat "$W/be.rc")" = 0 && cmp "$L/be.out" tests/switch-host/xlat_capture_replays.expected || bad "the replays on a big-endian CPU (053/be.log)"
  test "$(cat "$W/levels.rc")" = 0 || bad "the levels or routes are not what the tools make (053/levels.log)"
  test "$(cat "$W/count.rc")" = 0 || { bad "the counted program does not build (053/count.log)"; rm -rf "$W"; return 0; }

  # The time of a picture, estimated, on each stage: one player, four with pads pulled out, and won rounds.
  for r in one four won; do for n in 0 1 2 3 4 5 6; do echo "$r $n"; done; done |
    ROMFS=$W/gen/romfs W=$W L=$L xargs -P 4 -L 1 bash -c \
      'RUN=$0 STAGE=$1 timeout 60 "$W/count" > "$L/speed.$0.$1" 2>&1; echo $? > "$W/speed.$0.$1"'
  for r in one four won; do
    for n in 0 1 2 3 4 5 6; do
      tail -n 1 "$L/speed.$r.$n"
      test "$(cat "$W/speed.$r.$n")" = 0 || bad "a picture is too slow (053/speed.$r.$n)"
    done
  done

  # The sheets and sounds are the committed list's, all of them and no other.
  (cd "$W/gen/romfs" && find sheets audio -type f | LC_ALL=C sort | xargs sha256sum) > "$L/romfs.sha256"
  diff ports/capture/romfs.sha256 "$L/romfs.sha256" > "$L/sheets.log" ||
    bad "the sheets or sounds are not those of ports/capture/romfs.sha256 (053/sheets.log)"

  # A missing file, a short one, and routes of another level end the program with a message.
  stops() { # <stage> <message>
    ROMFS=$W/bad RUN=one STAGE=$1 timeout 60 "$W/count" > "$L/stop.log" 2>&1
    test $? = 1 && grep -q "^capture: $2" "$L/stop.log" || bad "the game does not stop with 'capture: $2'"
    rm -rf "$W/bad"
  }
  cp -R "$W/gen/romfs" "$W/bad" && rm "$W/bad/sheets/font.rgba" && stops 0 'cannot read romfs:/sheets/font.rgba'
  cp -R "$W/gen/romfs" "$W/bad" && head -c 900 "$W/gen/romfs/sheets/p1.rgba" > "$W/bad/sheets/p1.rgba" && stops 0 'not a sheet: p1'
  cp -R "$W/gen/romfs" "$W/bad" && cp "$W/bad/levels/snow.nav" "$W/bad/levels/forest.nav" && stops 1 'the routes do not fit the level forest.lvl'
  cp -R "$W/gen/romfs" "$W/bad" && head -c 100 "$W/gen/romfs/levels/forest.lvl" > "$W/bad/levels/forest.lvl" && stops 1 'not a level: forest.lvl'

  # The package itself, unpacked, has every file of a second build, byte for byte, and with them the credits.
  mkdir "$W/unpacked"
  (source tools/ps3dev-env.sh && cd "$W/unpacked" && pkg -x "$PACKAGE_DIR/capture/capture.pkg") > "$L/unpack.log" 2>&1 ||
    bad "the package cannot be unpacked (053/unpack.log)"
  n=$(echo "$W"/unpacked/*/USRDIR/romfs)
  diff -r "$W/gen/romfs" "$n" > "$L/romfs.log" 2>&1 || bad "the package's files are not those of another build (053/romfs.log)"
  cmp ports/capture/CREDITS.txt "$n/CREDITS.txt" || bad "the package has no CREDITS.txt"
  rm -rf "$W"
  return 0
}
