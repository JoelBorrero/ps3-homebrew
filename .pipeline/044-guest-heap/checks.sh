# The checks of ticket 044 (a guest heap for larger games), read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 044-guest-heap'

SCOPE=('translator/runtime/libc.c' 'translator/runtime/nx.c' 'translator/runtime/pthread.c' 'translator/runtime/files.c' 'translator/runtime/guest.h'
  'engine/ps3/video.c' 'docs/translator.md'
  'tests/host/heap_test.*' 'tests/big-endian/heap_test.*'
  'tests/host/xlat_cheapbig/main.c' 'tests/host/xlat_cheapbig.expected' 'tests/big-endian/xlat_cheapbig/main.c' 'tests/big-endian/xlat_cheapbig.expected'
  'tests/ps3-emulator/heap_budget/*' 'tests/ps3-emulator/heap_budget.expected'
  'tests/host/sdl_surface_test.*' 'tests/big-endian/sdl_surface_test.expected' 'tests/host/sdl_files_test.c' 'tests/host/sdl_audio_test.c'
  'tests/translator/regenerate.sh' 'tests/translator/*/cheapbig.*')
REMOVED_TESTS=()
NO_EXPECTED=()
# Four lines state the size of the heap; ticket_before compares them by their text.
CHANGED_EXPECTED=('tests/host/sdl_surface_test.expected' 'tests/big-endian/sdl_surface_test.expected')
PACKAGES=()
PS3_TESTS=()

ticket_before() {
  local d hits lane w
  w=$(mktemp -d) || { bad "cannot make a temporary folder"; return 0; }

  # The two sizes, and nothing left of the old allocator and its numbers.
  grep -qE '^#define RT_HEAP_SIZE \(UINT64_C\(96\) \* 1024 \* 1024\)' translator/runtime/libc.c || bad "RT_HEAP_SIZE is not 96 MiB"
  grep -qE '^#define HOST_BUFFER_SIZE \(1024 \* 1024\)' engine/ps3/video.c || bad "HOST_BUFFER_SIZE is not 1 MiB"
  hits=$(grep -rnE 'c_heap_cls|c_free_head|C_CLASSES|C_FREE\b|\bc_block\(' translator tests --include='*.[ch]' --exclude-dir=generated | tr '\n' ' ')
  test -z "$hits" || bad "the old allocator is still named: $hits"
  hits=$(grep -nE '32 MiB (guest )?heap|34 MiB|about 120|largest block is 16 MiB|213 MiB|never split or joined' docs/translator.md | tr '\n' ' ')
  test -z "$hits" || bad "docs/translator.md still has the old heap: $hits"
  grep -q '^## Memory on the PS3 (044)$' docs/translator.md || bad "docs/translator.md has no section on the PS3's memory"

  # What the expected files say.
  ! grep -l '^FAIL' tests/{host,big-endian}/heap_test.expected tests/{host,big-endian}/sdl_surface_test.expected tests/ps3-emulator/heap_budget.expected \
    || bad "an expected file has a failed check"
  ! grep -q 'did not fit' tests/translator/expected/cheapbig.txt || bad "cheapbig's expected output has a level that did not fit"
  cat > "$w/lines" <<'END'
-ok   8 surfaces of 1280x720: stops
-ok   4 surfaces of 1920x1080: stops
-ok   a surface over 16 MiB: stops
+ok   28 surfaces of 1280x720: stops
+ok   13 surfaces of 1920x1080: stops
+ok   a surface of 4096x6144, as large as the heap: stops
-ok   7 surfaces of 1280x720, 3 of 1920x1080 and one of 2048x2048 fit in the heap
+ok   27 surfaces of 1280x720, 12 of 1920x1080, one over 16 MiB and one of 4096x6128 fit in the heap
END
  for lane in host big-endian; do
    git diff --no-ext-diff --no-color -U0 "$BASE" -- "tests/$lane/sdl_surface_test.expected" > "$w/diff" || bad "git diff failed"
    grep -E '^[-+]' "$w/diff" | grep -vE '^(---|\+\+\+) ' | cmp -s - "$w/lines" \
      || bad "tests/$lane/sdl_surface_test.expected changed in other lines than the four of the heap's size"
  done

  # On the base's runtime cheapbig does not fit: it says so and ends normally.
  d=$w/base
  mkdir -p "$d/tests/host/x" "$d/tests/translator"
  git archive -o "$w/base.tar" "$BASE" translator/runtime && tar -xf "$w/base.tar" -C "$d" || bad "cannot get the base's runtime"
  cp -r tests/translator/generated "$d/tests/translator/" && cp tests/host/xlat_cheapbig/main.c "$d/tests/host/x/" || bad "cannot copy cheapbig"
  if ! gcc -std=c11 -O2 "$d/tests/host/x/main.c" -lm -o "$d/cheapbig"; then bad "cheapbig does not build on the base's runtime"
  elif ! "$d/cheapbig" > "$d/out" 2>&1; then bad "cheapbig does not end normally on the base's runtime: $(tail -n 1 "$d/out")"
  elif ! grep -qx 'race: block 1 of 3, 8294400 bytes, did not fit' "$d/out"; then bad "cheapbig does not show the base's heap as too small"; fi
  rm -rf "$w"
  return 0
}

# The common checks see a deleted test only if the base has it, so the new ones are named here.
ticket_after() {
  local t
  for t in host/heap_test.c big-endian/heap_test.c host/xlat_cheapbig big-endian/xlat_cheapbig ps3-emulator/heap_budget; do
    grep -qx "PASS tests/$t" "$LOGS/${t//\//.}.log" || bad "the ticket's test did not pass: tests/$t"
  done
  return 0
}
