/* Big-endian test for the kart race: the host test tests/host/kart_replay_test.c built for the PS3's byte order
 * (64-bit big-endian PowerPC under QEMU), so the committed replay must end with the same race_hash as on the host. */
#include "../host/kart_replay_test.c"
