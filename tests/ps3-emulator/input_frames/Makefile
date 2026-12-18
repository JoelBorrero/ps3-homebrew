# The Input and Sound program built to stop after 300 frames, with a simulated audio port (see apps/input/Makefile).
# The lane copies this folder and builds the copy, so the program's own folder comes from PS3_REPO, which
# tools/ps3-emulator-lane.sh sets.
ifeq ($(strip $(PS3_REPO)),)
$(error "PS3_REPO is not set: run this through tools/ps3-emulator-lane.sh, or set PS3_REPO to the repo's folder")
endif

INPUT_TEST_FRAMES := 300
export INPUT_TEST_FRAMES

include $(PS3_REPO)/apps/input/Makefile
