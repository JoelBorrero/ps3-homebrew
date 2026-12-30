# Hydra Harmonics on the PS3 (ticket 060; docs/hydra.md): third_party/hydra with ports/hydra, built for the Switch,
# translated and run by apps/sdlrender's program. Everything is in apps/sdlrender/Makefile; this folder only names the
# game. Needs PSL1GHT (source tools/ps3dev-env.sh first) and devkitPro, as that file says.
#   make            hydra.self, and its files in romfs
#   make pkg        hydra.pkg and hydra.gnpdrm.pkg (title "Hydra Harmonics", APPID HHYD00060)
#   make clean
SDLRENDER_PROGRAM := hydra
export SDLRENDER_PROGRAM

include $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../sdlrender)/Makefile
