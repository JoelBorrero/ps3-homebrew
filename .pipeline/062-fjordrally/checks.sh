# The checks of ticket 062, read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 062-fjordrally'

SCOPE=('third_party/fjordrally/*' 'ports/fjordrally/*' apps/fjordrally/Makefile apps/sdlrender/Makefile apps/sdlrender/source/main.c
  .gitignore docs/fjordrally.md docs/sdlrender.md docs/third-party.md 'tests/host/fjordrally_rules*' 'tests/switch-host/xlat_fjordrally*'
  'tests/switch-ps3-emulator/fjordrally_frames*')
REMOVED_TESTS=()
NO_EXPECTED=()
CHANGED_EXPECTED=()
PACKAGES=('fjordrally:HFJR00062:Fjordrally')
PS3_TESTS=()

ticket_before() {
  local L=$LOGS/062 p=third_party/fjordrally
  mkdir -p "$L"
  cmp tests/switch-host/xlat_fjordrally.expected tests/switch-ps3-emulator/fjordrally_frames.expected || bad "the two expected files of the scripted game differ"
  git diff --quiet "$BASE" -- translator engine || bad "a file in translator/ or engine/ changed: the lanes of the plan are too few"
  # Upstream's files are upstream's (upstream.blobs has the ids that git gives them at the commit), all of them and no other but UPSTREAM.md.
  (cd $p && find . -type f ! -name UPSTREAM.md | sed 's|^\./||' | LC_ALL=C sort | while read -r f; do echo "$(git hash-object --no-filters "$f") $f"; done) > "$L/blobs"
  LC_ALL=C sort -k 2 "$T/upstream.blobs" | diff - "$L/blobs" > "$L/blobs.log" || bad "third_party/fjordrally is not upstream's files (062/blobs.log)"
  return 0
}

ticket_after() {
  local L=$LOGS/062 W n r x f
  W=$(mktemp -d)

  # The rules: all of the lane's test on a big-endian CPU and with the sanitizers, and decision 9's levels. They share the game's files.
  (
    mkdir "$W/rules" && bash tests/host/fjordrally_rules/generate.sh "$W/rules" > "$L/rules.log" 2>&1 &&
      { warn=(-std=c11 -Wall -Wextra -Werror -I"$W/rules" tests/host/fjordrally_rules/main.c -lm)
        printf '%s\n' "powerpc64-linux-gnu-gcc -O2 -static -o $W/rules/be" "gcc -O2 -o $W/rules/x" \
          "gcc -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -o $W/rules/san" |
          xargs -P 3 -I{} bash -c '$1 "${@:2}"' _ {} "${warn[@]}" >> "$L/rules.log" 2>&1; } &&
      { { for r in 0 1 2 3 4; do echo "qemu-ppc64 $W/rules/be part $r > $W/be.$r 2>&1"; done
          for r in 0 1 2 3 4; do echo "$W/rules/san part $r > $W/san.$r 2>&1"; done
          for r in 1 2 3 4; do echo "$W/rules/x strength 10 $r > $W/strength.$r 2>&1"; done; } | xargs -P 3 -I{} bash -c '{}'; }
    echo $? > "$W/rules.rc"
  ) &
  # The files are the committed list's when they are made again, all of them and no other. generate.sh makes and compares them too.
  (
    mkdir "$W/files" && bash ports/fjordrally/make-files.sh "$W/files" > "$L/files.log" 2>&1 &&
      (cd "$W/files" && find . -type f | sed 's|^\./||' | LC_ALL=C sort | xargs sha256sum) | diff ports/fjordrally/romfs.sha256 - >> "$L/files.log" 2>&1
    echo $? > "$W/files.rc"
  ) &
  # The counted program, in which the computer steers for the people, and whole races with it: 1 to 4 views, 4 tracks, 2 line-ups.
  (
    mkdir "$W/gen" && bash tests/switch-host/xlat_fjordrally/generate.sh --count --drive "$W/gen" > "$L/count.log" 2>&1 &&
      gcc -std=c11 -O1 -w -DRT_COUNTING=1 -I. -Iengine/include -I"$W/gen" -o "$W/count" "$T/count/count.c" -lm >> "$L/count.log" 2>&1
    echo $? > "$W/count.rc"
    { echo cup; echo time
      for r in {4..1}' '{0..3}' '{0,1}; do echo "$r"; done; } | ROMFS=$W/gen/romfs W=$W L=$L xargs -P 4 -I{} bash -c \
      'n="{}"; n=${n// /-}; timeout 300 "$W/count" {} > "$L/race.$n" 2>&1; echo $? > "$W/race.$n"'
  ) &
  wait
  test "$(cat "$W/rules.rc")" = 0 || bad "the rules do not build, or one of their runs fails (062/rules.log)"
  for f in be san; do
    cat "$W/$f".? > "$L/$f.out" 2> /dev/null
    cmp "$L/$f.out" tests/host/fjordrally_rules.expected || bad "the rules: $f (be: a big-endian CPU, san: the address and undefined-behaviour sanitizers; 062/$f.out)"
  done
  # Decision 9's targets, in 40 races on each of the four tracks.
  cat "$W"/strength.? 2> /dev/null | tee "$L/strength" | awk '
    { k = $1 " " $2; won[k] += $4; two[k] += $6; road[k] += $8; of[k] += $10; n++ }
    function part(what, k) { return of[k] ? 100 * what[k] / of[k] : -1 }
    END { for (k in of) printf "%s: won %.0f %%, first or second %.0f %%, on the first track %.0f %%\n", k, part(won, k), part(two, k), 4 * part(road, k)
      exit !(n == 36 && part(two, "EASY slow") >= 75 && 4 * part(road, "EASY slow") >= 95 && part(won, "NORMAL slow") <= 15 &&
             part(won, "NORMAL average") >= 40 && part(won, "NORMAL average") <= 70 && part(won, "HARD good") >= 10 && part(won, "HARD good") <= 50) }' ||
    bad "the rivals are too strong or too weak (062/strength)"
  test "$(cat "$W/files.rc")" = 0 || bad "the pictures, tracks or tunes are not those of ports/fjordrally/romfs.sha256 (062/files.log)"
  test "$(cat "$W/count.rc")" = 0 || { bad "the counted program does not build (062/count.log)"; rm -rf "$W"; return 0; }
  n=0
  for r in "$L"/race.*; do
    cat "$r"
    test "$(cat "$W/${r##*/}")" = 0 && n=$((n + 1)) || bad "a whole race (062/${r##*/})"
  done
  test "$n" -eq 34 || bad "$n of 34 whole races are right"

  # A missing file and a short one end the program with a message.
  stops() { # <message>
    ROMFS=$W/bad timeout 60 "$W/count" stop > "$L/stop.log" 2>&1
    test $? = 1 && grep -q "fjordrally: $1\$" "$L/stop.log" || bad "the game does not stop with 'fjordrally: $1'"
    rm -rf "$W/bad"
  }
  short() { # <file> <bytes>
    cp -R "$x" "$W/bad" && head -c "$2" "$x/$1" > "$W/bad/$1"
  }
  x=$W/gen/romfs
  ROMFS=$x timeout 60 "$W/count" stop > "$L/stop.log" 2>&1 || bad "the game does not start (062/stop.log)"
  for f in sprites.bin track2.bin song0.adp song4f.adp; do
    cp -R "$x" "$W/bad" && rm "$W/bad/$f" && stops "cannot read romfs:/$f"
  done
  short sprites.bin 3000000 && stops 'not the sprites: romfs:/sprites.bin'
  short track0.bin 5060179 && stops 'not a track: romfs:/track0.bin'
  short song3.adp 900000 && stops 'not a tune: romfs:/song3.adp'
  short song1f.adp 3 && stops 'not a tune: romfs:/song1f.adp'

  # The package itself, unpacked, has every file of a second build, byte for byte, and with them the credits and the licence.
  mkdir "$W/unpacked"
  (source tools/ps3dev-env.sh && cd "$W/unpacked" && pkg -x "$PACKAGE_DIR/fjordrally/fjordrally.pkg") > "$L/unpack.log" 2>&1 ||
    bad "the package cannot be unpacked (062/unpack.log)"
  n=$(echo "$W"/unpacked/*/USRDIR/romfs)
  diff -r "$x" "$n" > "$L/romfs.log" 2>&1 || bad "the package's files are not those of another build (062/romfs.log)"
  cmp ports/fjordrally/CREDITS.txt "$n/CREDITS.txt" || bad "the package has no CREDITS.txt"
  sed -n '/^MIT License$/,$p' "$n/CREDITS.txt" | cmp - third_party/fjordrally/LICENSE || bad "CREDITS.txt does not end with upstream's licence"
  rm -rf "$W"
  return 0
}
