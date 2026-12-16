/* PS3 emulator lane self-test: prints facts about the PS3's CPU (big-endian, ppu-gcc type sizes) and exits.
 * The lane compares this output with ../lane_selftest.expected. Single-threaded, so the output order is fixed. */
#include <stdint.h>
#include <stdio.h>
#include <sys/process.h>

int main(void)
{
	volatile uint32_t word = 0x01020304u;
	const volatile unsigned char *bytes = (const volatile unsigned char *)&word;
	char c = (char)-1;

	printf("lane_selftest: bytes of 0x01020304: %02x %02x %02x %02x\n", bytes[0], bytes[1], bytes[2], bytes[3]);
	printf("lane_selftest: byte order: %s\n", bytes[0] == 0x01 ? "big-endian" : "little-endian");
	printf("lane_selftest: sizeof char=%u short=%u int=%u long=%u long long=%u pointer=%u long double=%u\n",
	       (unsigned)sizeof(char), (unsigned)sizeof(short), (unsigned)sizeof(int), (unsigned)sizeof(long),
	       (unsigned)sizeof(long long), (unsigned)sizeof(void *), (unsigned)sizeof(long double));
	printf("lane_selftest: char is %s\n", c < 0 ? "signed" : "unsigned");
	printf("lane_selftest: done\n");
	fflush(stdout);
	sysProcessExit(0);
	return 0;
}
