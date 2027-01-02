# Mallard on the PS3 (ticket 063; docs/mallard.md): third_party/mallard with ports/mallard, built for the Switch,
# translated and run by apps/sdlrender's program. Everything is in apps/sdlrender/Makefile; this folder only names the
# game. Needs PSL1GHT (source tools/ps3dev-env.sh first) and devkitPro, as that file says.
#   make            mallard.self, and its files in romfs
#   make pkg        mallard.pkg and mallard.gnpdrm.pkg (title "Mallard", APPID HMAL00063)
#   make clean
SDLRENDER_PROGRAM := mallard
export SDLRENDER_PROGRAM

include $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../sdlrender)/Makefile
