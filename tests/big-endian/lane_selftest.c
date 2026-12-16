/* Lane self-test: exits 0 only on a big-endian machine with LP64 types, like the PS3's PPU.
   Built for x86-64 or ARM64 it fails and prints the "byte order:" line, which shows the lane really runs big-endian.
   Bytes are read through memcpy into an unsigned char array, never through a pointer cast. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
  int failed = 0;

  volatile uint32_t word = 0x12345678u;
  uint32_t copy = word;
  unsigned char bytes[4];
  memcpy(bytes, &copy, sizeof bytes);
  if (bytes[0] != 0x12 || bytes[1] != 0x34 || bytes[2] != 0x56 || bytes[3] != 0x78) {
    printf("byte order: 0x12345678 is stored as %02x %02x %02x %02x, expected 12 34 56 78 (big-endian)\n", bytes[0],
           bytes[1], bytes[2], bytes[3]);
    failed = 1;
  }

  if (sizeof(void *) != 8 || sizeof(long) != 8 || sizeof(size_t) != 8 || sizeof(int) != 4) {
    printf("sizes: pointer %zu, long %zu, size_t %zu, int %zu; expected 8, 8, 8, 4\n", sizeof(void *), sizeof(long),
           sizeof(size_t), sizeof(int));
    failed = 1;
  }

  volatile char c = (char)-1;
  int widened = c;
  if (widened < 0) {
    printf("char: char is signed; expected unsigned\n");
    failed = 1;
  }

  return failed;
}
