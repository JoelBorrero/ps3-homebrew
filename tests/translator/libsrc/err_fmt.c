/* err_fmt: prints with %a, which the runtime does not support, so the translated program stops (ticket 023; checks
 * only). Written for this project. */
#include <stdio.h>

static volatile double x = 1.5;

int main(void)
{
  printf("before\n");
  printf("%a\n", x);
  return 0;
}
