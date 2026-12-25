/* xlat_capture_replays (ticket 053): Capture the Flag's rules play upstream's 33 recorded matches (62,594 steps), built with
 * devkitA64 and translated by generate.sh into replays.c. The program is program/replays.c. It needs no files, pads or
 * pictures. The PS3's test (tests/switch-ps3-emulator/capture_replays) includes this file too, and the ticket's checks build
 * it for a big-endian CPU: all print the same. */
#include "../../../translator/runtime/runtime.c"

#include "replays.c"
