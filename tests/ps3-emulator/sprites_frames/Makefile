# The Sprites and Text program built to stop after 300 frames, with a frame-time window of 120 frames (see
# apps/sprites/Makefile). The lane copies this folder and builds the copy, so the program's own folder comes from
# PS3_REPO, which tools/ps3-emulator-lane.sh sets.
ifeq ($(strip $(PS3_REPO)),)
$(error "PS3_REPO is not set: run this through tools/ps3-emulator-lane.sh, or set PS3_REPO to the repo's folder")
endif

SPRITES_TEST_FRAMES := 300
export SPRITES_TEST_FRAMES
SPRITES_TIME_WINDOW := 120
export SPRITES_TIME_WINDOW

include $(PS3_REPO)/apps/sprites/Makefile
