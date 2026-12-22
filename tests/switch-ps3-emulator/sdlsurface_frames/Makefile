# The SDL2 surface test program (ticket 036) built to print its frame hashes (see apps/sdlrender/Makefile), for the
# switch-ps3-emulator lane (PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh, in the lanes
# container with ps3dev-opt at /opt and the devkitpro-opt volume at /opt/devkitpro). sdlsurface_frames.expected is the
# same file as tests/switch-host/xlat_sdlsurface.expected: x86-64 and the PS3 must agree bit for bit. The lane copies
# this folder and builds the copy, so the program's own folder comes from PS3_REPO, which tools/ps3-emulator-lane.sh
# sets; the generated C stays in the copy's build/gen.
ifeq ($(strip $(PS3_REPO)),)
$(error "PS3_REPO is not set: run this through tools/ps3-emulator-lane.sh, or set PS3_REPO to the repo's folder")
endif

SDLRENDER_TEST_FRAMES := 120
export SDLRENDER_TEST_FRAMES
SDLRENDER_PROGRAM := sdlsurface
export SDLRENDER_PROGRAM

include $(PS3_REPO)/apps/sdlrender/Makefile
