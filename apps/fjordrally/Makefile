# Fjordrally on the PS3 (ticket 062; docs/fjordrally.md): third_party/fjordrally with ports/fjordrally, built for the Switch,
# translated and run by apps/sdlrender's program. Everything is in apps/sdlrender/Makefile; this folder only names the
# game. Needs PSL1GHT (source tools/ps3dev-env.sh first) and devkitPro, as that file says.
#   make            fjordrally.self, and its files in romfs
#   make pkg        fjordrally.pkg and fjordrally.gnpdrm.pkg (title "Fjordrally", APPID HFJR00062)
#   make clean
SDLRENDER_PROGRAM := fjordrally
export SDLRENDER_PROGRAM

include $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../sdlrender)/Makefile
