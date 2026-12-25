/* xlat_capture_match (ticket 053): Capture the Flag plays this folder's script.h: a whole match, which the computer wins
 * by three rounds against a player who stands still, the winner's screen and the match menu again. Everything else is
 * ../xlat_capture/main.c. Only the pictures up to a checkpoint are drawn in full (script.h, capture_drawn), so that it stays far
 * from the lane's time limit; every step of the game runs, with its sound. Its files come slowly, and it
 * prints how many gaps the sound had. It runs on x86-64 only: the PS3's emulator would
 * take too long. */
#define CAPTURE_SCRIPT "../xlat_capture_match/script.h"
#include "../xlat_capture/main.c"
