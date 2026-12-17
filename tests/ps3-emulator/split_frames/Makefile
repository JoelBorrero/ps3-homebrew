# The Split-Screen program built to stop after 300 frames with 4 viewports (see apps/split/Makefile). The lane copies
# this folder and builds the copy, so the program's own folder comes from PS3_REPO, which tools/ps3-emulator-lane.sh
# sets.
ifeq ($(strip $(PS3_REPO)),)
$(error "PS3_REPO is not set: run this through tools/ps3-emulator-lane.sh, or set PS3_REPO to the repo's folder")
endif

SPLIT_TEST_FRAMES := 300
SPLIT_TEST_VIEWPORTS := 4
export SPLIT_TEST_FRAMES SPLIT_TEST_VIEWPORTS

include $(PS3_REPO)/apps/split/Makefile
