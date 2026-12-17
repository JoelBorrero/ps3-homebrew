/* err_free: frees a pointer into the middle of a block, so the translated program stops with "bad free" (ticket 023;
 * checks only, never run natively: the free is undefined behaviour in C, which is what the runtime must catch).
 * Written for this project. */
#include <stdio.h>
#include <stdlib.h>

static volatile size_t offset = 16;

int main(void)
{
  char *p = malloc(64);
  printf("allocated: %d\n", p != NULL);
  free(p + offset);
  return 0;
}
