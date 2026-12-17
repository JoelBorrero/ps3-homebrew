/* clib: the printf family and the other stdio wrappers (ticket 023). Written for this project. It prints only values
 * that are the same under qemu-aarch64 and translated: no heap or stack address. The values come through volatile
 * objects and noinline functions, so GCC folds no call away. */
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static volatile int vi[8] = {0, 1, -1, 42, -42, INT_MAX, INT_MIN, 300};
static volatile long long vll[4] = {0, LLONG_MAX, LLONG_MIN, -1234567890123LL};
static volatile unsigned long long vull[2] = {ULLONG_MAX, 0x0123456789abcdefULL};
static volatile double vd[10] = {0.0, 1.0, -2.5, 3.14159265358979, 1e300, 1e-300, 5e-324, 1.7976931348623157e308,
                                 123456.789, 0.000012345};
static volatile uint64_t vbits[6] = {0x8000000000000000ULL, 0x7ff0000000000000ULL, 0xfff0000000000000ULL,
                                     0x7ff8000000000000ULL, 0xfff8000000000001ULL, 0x7ff4000000000000ULL};
static volatile float vf = 1.5f;
static int marker;
static char text[32] = "hello, world";

__attribute__((noinline)) static double from_bits(uint64_t b)
{
  double d;
  memcpy(&d, &b, sizeof d);
  return d;
}

__attribute__((noinline)) static const char *str(int i)
{
  static const char *const s[4] = {"alpha", "", "a much longer string", "x"};
  return s[i & 3];
}

int main(void)
{
  char buf[64];
  int n, i;

  /* integers: conversions, flags, width and precision */
  n = printf("d: [%d] [%i] [%5d] [%-5d] [%05d] [%+d] [% d] [%.3d] [%.0d] [%+.0d]\n", vi[3], vi[4], vi[3], vi[3], vi[4],
             vi[3], vi[3], vi[4], vi[0], vi[0]);
  printf("returned %d\n", n);
  printf("ext: [%d] [%d] [%u] [%u] [%x] [%X] [%o]\n", vi[5], vi[6], vi[2], (unsigned)vi[5], (unsigned)vi[2],
         (unsigned)vi[5], (unsigned)vi[3]);
  printf("alt: [%#x] [%#X] [%#o] [%#x] [%#o] [%#.0o] [%#8x] [%#08x] [%-#8o|]\n", (unsigned)vi[3], (unsigned)vi[3],
         (unsigned)vi[3], (unsigned)vi[0], (unsigned)vi[0], (unsigned)vi[0], (unsigned)vi[7], (unsigned)vi[7],
         (unsigned)vi[7]);
  printf("star: [%*d] [%-*d] [%*d] [%.*d] [%.*d] [%*.*d]\n", 6, vi[3], 6, vi[3], vi[4], vi[3], 4, vi[3], vi[2], vi[3],
         7, 4, vi[4]);
  printf("hh h: [%hhd] [%hhu] [%hhx] [%hd] [%hu] [%hx]\n", (signed char)vi[7], (unsigned char)vi[7],
         (unsigned char)vi[2], (short)(vi[5] - 70000), (unsigned short)vi[2], (unsigned short)vi[7]);
  printf("l ll: [%ld] [%lu] [%lx] [%lld] [%lld] [%llu] [%llx] [%#llo] [%lld]\n", (long)vll[3], (unsigned long)vll[1],
         (unsigned long)vull[1], vll[1], vll[2], vull[0], vull[1], vull[1], vll[0]);
  printf("z t j: [%zu] [%zd] [%zx] [%td] [%jd] [%ju] [%jx]\n", (size_t)vull[0], (ptrdiff_t)vi[4], (size_t)vi[3],
         (ptrdiff_t)vll[3], (intmax_t)vll[2], (uintmax_t)vull[0], (uintmax_t)vull[1]);

  /* characters, strings, pointers, percent */
  printf("c: [%c] [%3c] [%-3c|] [%c]\n", 'A' + vi[1], 'z', 'q', vi[3]);
  printf("s: [%s] [%10s] [%-10s|] [%.3s] [%.0s] [%8.2s] [%s] [%s]\n", str(0), str(0), str(0), str(2), str(2), str(2),
         str(1), text);
  printf("p: [%p] [%12p|] [%-8p|] [%p] [%20p]\n", (void *)0, (void *)0, (void *)0, (void *)text, (void *)&marker);
  printf("pct: [%%] [%5d%%]\n", vi[3]);

  /* floating point */
  printf("f: [%f] [%f] [%f] [%.2f] [%10.3f] [%-10.1f|] [%+f] [% f] [%010.2f] [%.0f] [%#.0f]\n", vd[0], vd[1], vd[2],
         vd[3], vd[3], vd[2], vd[1], vd[1], vd[2], vd[8], vd[1]);
  printf("e: [%e] [%E] [%.3e] [%.0e] [%#.0e] [%12.4e] [%e] [%e] [%e]\n", vd[3], vd[8], vd[9], vd[3], vd[1], vd[2], vd[4],
         vd[5], vd[6]);
  printf("g: [%g] [%G] [%g] [%g] [%g] [%.3g] [%#g] [%g] [%.17g] [%g]\n", vd[3], vd[9], vd[8], vd[4], vd[0], vd[3], vd[1],
         vd[6], vd[7], 100000.0 * vd[1]);
  printf("F: [%F] [%.1F] [%F] [%F]\n", vd[3], vd[2], from_bits(vbits[1]), from_bits(vbits[3]));
  printf("zero: [%f] [%f] [%5.0f] [%+.1e] [%g] [%g]\n", vd[0], from_bits(vbits[0]), from_bits(vbits[0]), vd[0],
         from_bits(vbits[0]), vd[0]);
  printf("inf nan: [%f] [%f] [%e] [%g] [%E] [%G] [%f] [%f] [%8f] [%-8f|] [%+f] [%08f]\n", from_bits(vbits[1]),
         from_bits(vbits[2]), from_bits(vbits[3]), from_bits(vbits[4]), from_bits(vbits[2]), from_bits(vbits[3]),
         from_bits(vbits[5]), from_bits(vbits[4]), from_bits(vbits[1]), from_bits(vbits[3]), from_bits(vbits[1]),
         from_bits(vbits[2]));
  printf("f digits: [%.20f] [%f] [%.30e]\n", vd[3], vd[4], vd[5]);
  printf("float arg: [%f] [%g]\n", vf, vf * 3.0f);

  /* more than eight arguments of each kind: some come from the stack */
  printf("ints: %d %d %d %d %d %d %d %d %d %d %d\n", vi[0], vi[1], vi[2], vi[3], vi[4], vi[5], vi[6], vi[7], 9, 10,
         vi[3] + 11);
  printf("doubles: %g %g %g %g %g %g %g %g %g %g %g\n", vd[0], vd[1], vd[2], vd[3], vd[4], vd[5], vd[6], vd[7], vd[8],
         vd[9], vd[1] + 10.0);
  printf("mixed: %d %g %lld %g %s %g %c %g %u %g %x %g %d %g %ld %g %d %g %s %g\n", vi[1], vd[1], vll[3], vd[2], str(0),
         vd[3], 'm', vd[8], (unsigned)vi[3], vd[9], (unsigned)vi[7], vd[1] * 2.0, vi[4], vd[2] * 2.0, (long)vll[2],
         vd[3] * 2.0, vi[6], vd[8] * 2.0, str(2), vd[9] * 2.0);

  /* snprintf and sprintf */
  n = snprintf(buf, 8, "%s-%d", str(0), vi[5]);
  printf("snprintf: [%s] %d\n", buf, n);
  n = snprintf(buf, sizeof buf, "%08.3f|%-6s|%x", vd[2], str(3), (unsigned)vi[7]);
  printf("snprintf: [%s] %d\n", buf, n);
  n = snprintf((char *)0, 0, "%d %s", vi[5], str(2));
  printf("snprintf size 0: %d\n", n);
  n = snprintf(buf, 1 + (size_t)vi[0], "%d", vi[3]);
  printf("snprintf size 1: [%s] %d\n", buf, n);
  n = sprintf(buf, "%d:%s:%c:%.2f", vi[4], str(0), 'k', vd[3]);
  printf("sprintf: [%s] %d\n", buf, n);

  /* puts, putchar, fputs, fputc, fprintf, fwrite, fflush on stdout */
  n = puts(str(2));
  printf("puts returned %d\n", n);
  /* glibc's <stdio.h> makes a putchar call putc at -O2 (an extern inline); GCC makes printf of one character
   * putchar. */
  for (i = 0; i < 5; i++)
    printf("%c", 'a' + vi[1] * i);
  printf("\n");
  n = fputs(str(0), stdout);
  fputc(':' + vi[0], stdout);
  n += fputc('\n' + vi[0], stdout);
  printf("fputs and fputc returned %d\n", n);
  fputs("a constant line through fwrite\n", stdout);
  fprintf(stdout, "fprintf: %d %s %g\n", vi[4], str(3), vd[3]);
  fprintf(stdout, "fprintf of a literal\n");
  n = (int)fwrite(text, 1, 5, stdout);
  printf("\n");
  printf("fwrite returned %d\n", n);
  fflush(stdout);
  printf("done\n");
  return 0;
}
