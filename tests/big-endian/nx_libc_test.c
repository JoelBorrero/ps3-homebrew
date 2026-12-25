/* tests/host/nx_libc_test.c on a big-endian CPU (ticket 051): the same checks and the same expected output, so the errno word
 * a program reads is little-endian there too. */
#include "../host/nx_libc_test.c"
