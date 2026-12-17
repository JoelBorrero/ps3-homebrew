/* cexit: exit with a status from a nested function, after output on stdout and stderr (ticket 023; checks only, not
 * a lane test). Written for this project. */
#include <stdio.h>
#include <stdlib.h>

static volatile int status = 3;

__attribute__((noinline)) static void stop(int code)
{
  fprintf(stderr, "error line\n"); /* GCC makes this fwrite */
  fprintf(stderr, "exiting with %d\n", code);
  exit(code);
}

int main(void)
{
  int i;
  for (i = 0; i < 3; i++)
    printf("line %d on stdout\n", i);
  fflush(stdout);
  stop(status);
  return 0;
}
