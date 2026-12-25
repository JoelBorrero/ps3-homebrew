/* Big-endian test for the computer's drivers: the host test tests/host/kart_bot_test.c built for the PS3's byte order
 * (64-bit big-endian PowerPC under QEMU), so the whole races must end with the same hashes as on the host. Short: most
 * other races are left out, since QEMU is slow. */
#define KART_BOT_SHORT 1
#include "../host/kart_bot_test.c"
