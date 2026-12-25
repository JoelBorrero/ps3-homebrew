# The checks of ticket 048, read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 048-sdl2-windows'

SCOPE=(translator/recomp.py translator/runtime/guest.h translator/runtime/sdl.c
  apps/sdlrender/Makefile apps/sdlrender/source/main.c apps/sdlrender/source/guest.c
  apps/sdlrender/source/picture.c apps/sdlrender/source/picture.h
  apps/breakout/source/frame.c apps/breakout/source/frame.h
  'tests/switch/sdlwindow/*' 'tests/switch-host/xlat_sdlwindow*' 'tests/switch-ps3-emulator/sdlwindow_frames*'
  'tests/host/sdl_window_test*' 'tests/big-endian/sdl_window_test*'
  docs/translator.md docs/sdlrender.md apps/versions.txt)
REMOVED_TESTS=()
NO_EXPECTED=()
CHANGED_EXPECTED=()
PACKAGES=('sdlwindow:HSDL00048:SDL2 window test' 'starfall:HSTF00040:Starfall')
# All: they compile the runtime, sdl.c included.
PS3_TESTS=()

ticket_before() {
  # The list in the docs is the translator's, with the 8 calls of 048.
  python3 translator/recomp.py --sdl-list > "$LOGS/sdl-list.txt" || bad "recomp.py --sdl-list fails"
  sed -n '/<!-- sdl-list -->/,/<!-- \/sdl-list -->/p' docs/translator.md | grep '^SDL_' | cmp -s - "$LOGS/sdl-list.txt" ||
    bad "docs/translator.md does not have the SDL list of recomp.py"
  [ "$(wc -l < "$LOGS/sdl-list.txt")" -eq 150 ] || bad "the SDL list does not have 150 calls"
  # x86-64 and the PS3, and the two CPUs of the unit test, are held to the same output.
  cmp -s tests/switch-host/xlat_sdlwindow.expected tests/switch-ps3-emulator/sdlwindow_frames.expected ||
    bad "the two expected files of sdlwindow differ"
  cmp -s tests/host/sdl_window_test.expected tests/big-endian/sdl_window_test.expected ||
    bad "the two expected files of sdl_window_test differ"
  return 0
}
ticket_after() {
  return 0
}
