# Capture the Flag on the PS3 (ticket 053; docs/capture.md): third_party/capture with ports/capture, built for the Switch,
# translated and run by apps/sdlrender's program. Everything is in apps/sdlrender/Makefile; this folder only names the
# game. Needs PSL1GHT (source tools/ps3dev-env.sh first) and devkitPro, as that file says.
#   make            capture.self, and its files in romfs
#   make pkg        capture.pkg and capture.gnpdrm.pkg (title "Capture the Flag", APPID HCTF00053)
#   make clean
SDLRENDER_PROGRAM := capture
export SDLRENDER_PROGRAM

include $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../sdlrender)/Makefile
