/* A program that takes the address of three maths functions (ticket 051). sinf is a wrapper and tanhf is also called by name, so
 * both work through the table. expf is not translated: the translator must say so. tests/switch-host/xlat_maths/generate.sh
 * translates it and reads the note; it is never run. */
#include <math.h>
#include <stdio.h>

static float (*const table[])(float) = {expf, tanhf, sinf};

int main(int argc, char **argv)
{
  (void)argv;
  puts(tanhf((float)argc) > table[argc & 1](1) ? "yes" : "no");
  return 0;
}
