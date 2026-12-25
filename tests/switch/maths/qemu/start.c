/* The start of the maths program under qemu-aarch64 (ticket 051): what libnx and the C library's streams give it on a
 * console, by Linux system calls. Everything else it calls is devkitA64's own libm.a and libc.a. Written for this project;
 * linked by tests/switch-host/xlat_maths/generate.sh. */
#include <reent.h>
#include <string.h>

int main(void);
void start(void);

static long call(long number, long a, long b, long c)
{
  register long x8 __asm__("x8") = number, x0 __asm__("x0") = a, x1 __asm__("x1") = b, x2 __asm__("x2") = c;
  __asm__ volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2) : "memory");
  return x0;
}

_Noreturn static void leave(int status)
{
  for (;;)
    call(94, status, 0, 0); /* exit_group */
}

struct _reent *__getreent(void) { return _impure_ptr; }

int puts(const char *s)
{
  call(64, 1, (long)s, (long)strlen(s)); /* write */
  return (int)call(64, 1, (long)"\n", 1);
}

_Noreturn void __assert_func(const char *file, int at, const char *function, const char *text)
{
  (void)file, (void)at, (void)function;
  puts(text);
  leave(3);
}

void start(void) { leave(main()); }
__asm__(".globl _start\n_start: mov x29, #0\n bl start\n");
