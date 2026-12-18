# Kart Racer's replay program (see apps/kart/Makefile): it plays the committed replay tests/kart/replay1.h with 4
# players at 8 ticks a frame, prints the race hash and exits. The lane copies this folder and builds the copy, so
# the program's own folder comes from PS3_REPO, which tools/ps3-emulator-lane.sh sets.
ifeq ($(strip $(PS3_REPO)),)
$(error "PS3_REPO is not set: run this through tools/ps3-emulator-lane.sh, or set PS3_REPO to the repo's folder")
endif

KART_REPLAY := 1
export KART_REPLAY

include $(PS3_REPO)/apps/kart/Makefile
