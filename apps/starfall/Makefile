# Starfall on the PS3 (ticket 040; docs/starfall.md): third_party/starfall with ports/starfall's patch, built for the
# Switch, translated and run by apps/sdlrender's program. Everything is in apps/sdlrender/Makefile; this folder only names
# the game. Needs PSL1GHT (source tools/ps3dev-env.sh first) and devkitPro, as that file says.
#   make            starfall.self
#   make pkg        starfall.pkg and starfall.gnpdrm.pkg (title "Starfall", APPID HSTF00040)
#   make clean
SDLRENDER_PROGRAM := starfall
export SDLRENDER_PROGRAM

include $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../sdlrender)/Makefile
