/* capture_levels (ticket 059): how Capture the Flag's computer plays on EASY, NORMAL and HARD, on every stage. Upstream's rules are
 * C23, and the lane builds C11, so generate.sh builds and plays the matches (program/matches.c says what a line holds), and this only
 * prints them for the lane to compare. generate.sh fails by itself when HARD is not upstream's computer.
 * Two matches a stage show only that nothing changed, not that a level is right: docs/capture.md has the numbers for that. */
#include <stdio.h>

int main(void)
{
  fputs(
#include "matches.inc"
      , stdout);
  return 0;
}
