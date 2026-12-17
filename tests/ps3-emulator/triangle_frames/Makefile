# The First Triangle program built to stop after 300 frames (see apps/triangle/Makefile). The lane copies this
# folder and builds the copy, so the program's own folder comes from PS3_REPO, which tools/ps3-emulator-lane.sh sets.
ifeq ($(strip $(PS3_REPO)),)
$(error "PS3_REPO is not set: run this through tools/ps3-emulator-lane.sh, or set PS3_REPO to the repo's folder")
endif

TRIANGLE_TEST_FRAMES := 300
export TRIANGLE_TEST_FRAMES

include $(PS3_REPO)/apps/triangle/Makefile
