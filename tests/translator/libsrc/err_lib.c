/* err_lib: calls fopen, which is not on the wrapper list, so translation stops (ticket 023; checks only). Written
 * for this project. */
#include <stdio.h>

static const char *volatile name = "missing.txt";

int main(void)
{
  FILE *f = fopen(name, "r");
  printf("%d\n", f != NULL);
  return 0;
}
