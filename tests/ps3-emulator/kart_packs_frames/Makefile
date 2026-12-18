# Kart Racer's packs test (see apps/kart/Makefile and docs/packs.md): the normal program built with KART_PACKS_TEST,
# which makes its own pack folders under /dev_hdd0/game (KPAK90001 good, KPAK90002 empty file, KPAK90003 no file,
# KPAK90004 damaged, KPAK90005 over 2 MiB, KPKX90006 not a pack folder), scans them, prints the packs and a skip
# line per bad folder, draws the select screen, confirms the first driver for 4 players, draws a few race frames,
# removes its folders and exits. The lane copies this folder and builds the copy, so the program's own folder comes
# from PS3_REPO, which tools/ps3-emulator-lane.sh sets.
ifeq ($(strip $(PS3_REPO)),)
$(error "PS3_REPO is not set: run this through tools/ps3-emulator-lane.sh, or set PS3_REPO to the repo's folder")
endif

KART_PACKS_TEST := 1
export KART_PACKS_TEST

include $(PS3_REPO)/apps/kart/Makefile
