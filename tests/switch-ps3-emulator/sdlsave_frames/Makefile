# The SDL2 save test program (ticket 041) built to print its frame hashes (see apps/sdlrender/Makefile), for the
# switch-ps3-emulator lane (PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh, in the lanes
# container with ps3dev-opt at /opt and the devkitpro-opt volume at /opt/devkitpro). sdlsave_frames.expected is the
# same file as tests/switch-host/xlat_sdlsave.expected: x86-64 and the PS3 must agree bit for bit. The lane copies
# this folder and builds the copy, so the program's own folder comes from PS3_REPO, which tools/ps3-emulator-lane.sh
# sets; the generated C stays in the copy's build/gen, and what the program saves goes to the copy's save/, next to the
# .self, on RPCS3's disk. So the lane's run is a first run. Ticket 041's checks.sh builds the folder once more, and runs the
# program twice: the second run must find what the first one saved.
ifeq ($(strip $(PS3_REPO)),)
$(error "PS3_REPO is not set: run this through tools/ps3-emulator-lane.sh, or set PS3_REPO to the repo's folder")
endif

SDLRENDER_TEST_FRAMES := 120
export SDLRENDER_TEST_FRAMES
SDLRENDER_PROGRAM := sdlsave
export SDLRENDER_PROGRAM

include $(PS3_REPO)/apps/sdlrender/Makefile
