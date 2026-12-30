# The checks of ticket 061, read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 061-hydra-match'

SCOPE=('ports/hydra/*' apps/sdlrender/Makefile 'tests/host/hydra_match*' 'tests/host/hydra_rules*' 'tests/switch-host/xlat_hydra*'
  tests/switch-ps3-emulator/hydra_frames.expected docs/hydra.md docs/third-party.md .pipeline/summaries/060-hydra-harmonics.md)
REMOVED_TESTS=()
NO_EXPECTED=()
# The marks, the signs and the texts are in nearly every picture; the rules have new lines only (ticket_before looks).
CHANGED_EXPECTED=(tests/switch-host/xlat_hydra.expected tests/switch-ps3-emulator/hydra_frames.expected tests/host/hydra_rules.expected)
PACKAGES=('hydra:HHYD00060:Hydra Harmonics')
PS3_TESTS=()

ticket_before() {
  local L=$LOGS/061 p=third_party/hydra
  mkdir -p "$L"
  cmp tests/switch-host/xlat_hydra.expected tests/switch-ps3-emulator/hydra_frames.expected || bad "the two expected files of the scripted game differ"
  git diff --quiet "$BASE" -- translator engine || bad "a file in translator/ or engine/ changed: the lanes of the plan are too few"
  # The rules' old lines are all there, in their order: a match adds lines and changes none.
  git show "$BASE:tests/host/hydra_rules.expected" | diff - tests/host/hydra_rules.expected | grep -q '^<' && bad "hydra_rules.expected lost or changed a line"
  # Only the notes with marks and the floor's strips are other files than before, and the marks are new.
  git show "$BASE:ports/hydra/romfs.sha256" | diff - ports/hydra/romfs.sha256 | sed -n 's/^> [0-9a-f]*  //p' | diff - <(printf 'sheets/%s.rgba\n' floor-bottom floor-light marks note-0 note-1 note-2 note-3) ||
    bad "other files of the game changed than the plan says"
  # Upstream's files are upstream's (upstream.blobs has the ids that git gives them at the commit), all of them and no other but UPSTREAM.md.
  (cd $p && find . -type f ! -name UPSTREAM.md | sed 's|^\./||' | LC_ALL=C sort | while read -r f; do echo "$(git hash-object --no-filters "$f") $f"; done) > "$L/blobs"
  LC_ALL=C sort -k 2 "$T/upstream.blobs" | diff - "$L/blobs" > "$L/blobs.log" || bad "third_party/hydra is not upstream's files (061/blobs.log)"
  # What the plan leaves out is not there.
  find $p ports/hydra ports/libdragon | grep -iE '\.(xm|xm64|wav|wav64|ttf|font64|ogg|mp3)$|button|(intro|outro|audio|hydraharmonics)\.c$|readme' |
    grep -vE '^ports/(hydra|libdragon)/README\.md$' && bad "a file that the plan leaves out is there"
  test "$(find $p -name '*.png' | wc -l)" -eq 59 || bad "third_party/hydra does not have its 59 pictures"
  return 0
}

ticket_after() {
  local L=$LOGS/061 W n r x
  W=$(mktemp -d)

  # The rules: rounds with five other seeds, and all of the lane's test on a big-endian CPU, which that lane cannot do with generated files.
  (
    mkdir "$W/rules" && bash tests/host/hydra_rules/generate.sh "$W/rules" > "$L/rules.log" 2>&1 &&
      powerpc64-linux-gnu-gcc -std=c11 -O2 -static -Wall -Wextra -Werror -Iengine/include -I"$W/rules" -o "$W/rules/be" \
        tests/host/hydra_rules/main.c -lm >> "$L/rules.log" 2>&1 &&
      gcc -std=c11 -O2 -Wall -Wextra -Werror -Iengine/include -I"$W/rules" -o "$W/rules/x" tests/host/hydra_rules/main.c -lm >> "$L/rules.log" 2>&1 &&
      { seq 0 8 | xargs -P 4 -I{} bash -c 'qemu-ppc64 "$0/be" part {} > "$0/be.{}" 2>&1' "$W/rules" &&
        seq 1 5 | xargs -P 2 -I{} bash -c '"$0/x" strength 300 {} > "$0/seed.{}" 2>&1' "$W/rules"; }
    echo $? > "$W/rules.rc"
  ) &
  # The same on x86-64 with the sanitizers: a note used after it was freed changes no line there (review of round 1).
  (
    mkdir "$W/san" && bash tests/host/hydra_rules/generate.sh "$W/san" > "$L/sanitizers.log" 2>&1 &&
      gcc -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror -Iengine/include -I"$W/san" -o "$W/san/x" \
        tests/host/hydra_rules/main.c -lm >> "$L/sanitizers.log" 2>&1 &&
      { seq 0 8 | xargs -P 2 -I{} bash -c '"$0/x" part {} > "$0/out.{}" 2> "$0/err.{}"' "$W/san"; }
    echo $? > "$W/san.rc"
  ) &
  # The matches with the sanitizers.
  (
    mkdir "$W/match" && bash tests/host/hydra_match/generate.sh "$W/match" > "$L/match.log" 2>&1 &&
      gcc -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Werror -Iengine/include -I"$W/match" -o "$W/match/x" \
        tests/host/hydra_match/main.c tests/host/hydra_match/sdl.c -lm >> "$L/match.log" 2>&1 &&
      ASAN_OPTIONS=detect_leaks=0 "$W/match/x" > "$L/match.out" 2>> "$L/match.log" && cmp tests/host/hydra_match.expected "$L/match.out" >> "$L/match.log" 2>&1
    echo $? > "$W/match.rc"
  ) &
  # The files are the committed list's when they are made again, all of them and no other.
  (
    mkdir "$W/files" && bash ports/hydra/make-files.sh "$W/files" > "$L/files.log" 2>&1 &&
      (cd "$W/files" && find . -type f | sed 's|^\./||' | LC_ALL=C sort | xargs sha256sum) | diff ports/hydra/romfs.sha256 - >> "$L/files.log" 2>&1
    echo $? > "$W/files.rc"
  ) &
  # The counted program, and then whole rounds with it.
  (
    mkdir "$W/gen" "$W/src" && bash tests/switch-host/xlat_hydra/generate.sh --count "$W/gen" > "$L/count.log" 2>&1 &&
      cp -R translator apps engine ports "$W/src/" && mkdir -p "$W/src/tests/switch-host" &&
      cp -R tests/switch-host/xlat_sdlaudio "$W/src/tests/switch-host/" &&
      (cd "$W/src" && git apply -p1 "$OLDPWD/$T/count/pixels.patch") >> "$L/count.log" 2>&1 &&
      gcc -std=c11 -O1 -w -DRT_COUNTING=1 -I"$W/src" -I"$W/src/engine/include" -I"$W/gen" -o "$W/count" "$T/count/count.c" -lm \
        >> "$L/count.log" 2>&1
    echo $? > "$W/count.rc"
    printf '%s\n' match easy normal hard four | ROMFS=$W/gen/romfs W=$W L=$L xargs -P 4 -I{} bash -c \
      'RUN={} timeout 180 "$W/count" > "$L/round.{}" 2>&1; echo $? > "$W/round.{}"'
  ) &
  wait
  cat "$W"/rules/be.? 2> /dev/null > "$L/be.out"
  test "$(cat "$W/rules.rc")" = 0 && sed '$d' tests/host/hydra_rules.expected | cmp - "$L/be.out" || bad "the rules on a big-endian CPU (061/rules.log, 061/be.out)"
  cat "$W"/san/out.? > "$L/sanitizers.out" 2> /dev/null; cat "$W"/san/err.? >> "$L/sanitizers.log" 2> /dev/null
  test "$(cat "$W/san.rc")" = 0 && sed '$d' tests/host/hydra_rules.expected | cmp - "$L/sanitizers.out" ||
    bad "the rules with the address and undefined-behaviour sanitizers (061/sanitizers.log)"
  test "$(cat "$W/match.rc")" = 0 || bad "the matches with the address and undefined-behaviour sanitizers (061/match.log)"
  # Decision 9's targets of 060, in percent.
  cat "$W"/rules/seed.? 2> /dev/null | tee "$L/strength" | awk '
    { level = $1; sub(",", "", level); for (i = 1; i < NF; i++) if ($(i + 1) == "first") p[$i] = $(i + 2) + 0; n++
      if (level == "EASY" && (p["clumsy"] < 55 || p["clumsy"] > 75)) wrong = 1
      if (level == "NORMAL" && (p["clumsy"] < 15 || p["clumsy"] > 30 || p["average"] < 50 || p["average"] > 70)) wrong = 1
      if (level == "HARD" && p["good"] >= 50) wrong = 1 }
    END { exit wrong || n != 15 }' || bad "the computer players are too strong or too weak (061/strength)"
  cat "$L/strength"
  test "$(cat "$W/files.rc")" = 0 || bad "the sprites, tunes or sounds are not those of ports/hydra/romfs.sha256 (061/files.log)"
  test "$(cat "$W/count.rc")" = 0 || { bad "the counted program does not build (061/count.log)"; rm -rf "$W"; return 0; }
  for r in match easy normal hard four; do
    cat "$L/round.$r"
    test "$(cat "$W/round.$r")" = 0 || bad "a whole round or match (061/round.$r)"
  done

  # A missing file and a short one end the program with a message. So does the tune of another score.
  stops() { # <message>
    ROMFS=$W/bad RUN=stop timeout 60 "$W/count" > "$L/stop.log" 2>&1
    test $? = 1 && grep -q "^hydra: $1" "$L/stop.log" || bad "the game does not stop with 'hydra: $1'"
    rm -rf "$W/bad"
  }
  x=$W/gen/romfs
  ROMFS=$x RUN=stop timeout 60 "$W/count" > "$L/stop.log" 2>&1 || bad "the game does not start (061/stop.log)"
  cp -R "$x" "$W/bad" && rm "$W/bad/sheets/note-4.rgba" && stops 'cannot read romfs:/sheets/note-4.rgba'
  cp -R "$x" "$W/bad" && head -c 900 "$x/sheets/hats.rgba" > "$W/bad/sheets/hats.rgba" && stops 'not a sprite: hats'
  cp -R "$x" "$W/bad" && rm "$W/bad/audio/win.wav" && stops 'cannot read romfs:/audio/win.wav'
  cp -R "$x" "$W/bad" && head -c 9000 "$x/audio/menu.wav" > "$W/bad/audio/menu.wav" && stops 'not a sound: menu'
  cp -R "$x" "$W/bad" && cp "$x/audio/menu.wav" "$W/bad/audio/round.wav" && stops 'not the tune of the notes: round'

  # The package itself, unpacked, has every file of a second build, byte for byte, and with them the credits and the licence.
  mkdir "$W/unpacked"
  (source tools/ps3dev-env.sh && cd "$W/unpacked" && pkg -x "$PACKAGE_DIR/hydra/hydra.pkg") > "$L/unpack.log" 2>&1 ||
    bad "the package cannot be unpacked (061/unpack.log)"
  n=$(echo "$W"/unpacked/*/USRDIR/romfs)
  diff -r "$x" "$n" > "$L/romfs.log" 2>&1 || bad "the package's files are not those of another build (061/romfs.log)"
  cmp ports/hydra/ICON0.PNG "$(echo "$W"/unpacked/*/ICON0.PNG)" || bad "the package does not have our icon"
  cmp ports/hydra/CREDITS.txt "$n/CREDITS.txt" || bad "the package has no CREDITS.txt"
  grep -q 'by the team Catch-64' "$n/CREDITS.txt" && sed -n '/^Copyright (c) 2024 N64brew$/,$p' "$n/CREDITS.txt" | cmp - <(cat third_party/hydra/LICENSE && echo) ||
    bad "CREDITS.txt does not name the team or does not end with upstream's licence"
  rm -rf "$W"
  return 0
}
