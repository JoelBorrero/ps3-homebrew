/* xlat_refused (ticket 051; docs/translator.md, "SIMD forms (051)"): prints what refused.py says of the words beside the new
 * instruction forms (refused_result.h, made by generate.sh). */
#include <stdio.h>

int main(void)
{
  static const char result[] =
#include "refused_result.h"
      ;
  fputs(result, stdout);
  return 0;
}
