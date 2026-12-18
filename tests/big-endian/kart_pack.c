/* Big-endian test for Kart Racer's pack reader: the host test tests/host/kart_pack_test.c built for the PS3's byte
 * order (64-bit big-endian PowerPC under QEMU), so the same pack opens to the same fields and every damage is refused
 * with the same code on both byte orders. */
#include "../host/kart_pack_test.c"
