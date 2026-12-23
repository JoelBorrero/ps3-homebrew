/* tests/host/libm_test.c on a big-endian CPU (ticket 040): the same checks and the same expected output, so sin, sinf
 * and cosf give the same bits on both, without a maths library and without a fused multiply-add. */
#include "../host/libm_test.c"
