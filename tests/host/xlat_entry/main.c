/* xlat_entry (ticket 028; docs/translator.md, "Entry points (028)"): generate.sh translates gen.py's guest program,
 * runs it and checks that it entered code through every kind of entry point and stopped with exit 3 at the jump
 * into the middle of a function; this prints what it saw (entry_result.h). */
#include <stdio.h>

#include "entry_result.h"

int main(void)
{
  fputs(XLAT_ENTRY_RESULT, stdout);
  return 0;
}
