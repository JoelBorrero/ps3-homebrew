/* tests/host/files_test.c on a big-endian CPU (ticket 041): the same checks and the same expected output, so the flags in the
 * guest's FILEs are little-endian there too, and a file's bytes are never swapped. */
#include "../host/files_test.c"
