# Kart Racer's rivals test (see apps/kart/Makefile): three races with 1, 2 and 3 scripted players against easy, normal and
# hard rivals, and the second one again on the second track, at 48 ticks a frame; it prints each race's hash, which must
# be those of tests/host/kart_bot_test.c and the second one of kart_bot_track2_test.c, and exits. The lane copies this
# folder and builds the copy, so the program's own folder comes from PS3_REPO, which tools/ps3-emulator-lane.sh sets.
ifeq ($(strip $(PS3_REPO)),)
$(error "PS3_REPO is not set: run this through tools/ps3-emulator-lane.sh, or set PS3_REPO to the repo's folder")
endif

KART_RIVALS_TEST := 1
export KART_RIVALS_TEST

include $(PS3_REPO)/apps/kart/Makefile
