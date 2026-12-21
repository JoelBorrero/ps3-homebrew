/* xlat_cthreads (ticket 033): 031's cthreads, translated, on the PS3 thread backend (translator/runtime/
 * thread_ps3.c). The runtime with RT_THREADS, then the generated C, whose main runs the program and ends it with
 * exit(). The Makefile puts translator/runtime and the generated C's folder on the include path. Built with
 * XLAT_CTHREADS_FILE (the owner's store-buffering package only), everything the guest prints also goes to
 * /dev_hdd0/tmp/xlat_cthreads.txt, since a real PS3 shows no TTY. */
#define RT_THREADS 1
#include "runtime.c"

#ifdef XLAT_CTHREADS_FILE
static FILE *xlat_file;

static void xlat_copy(const unsigned char *bytes, size_t len)
{
  if (xlat_file) {
    fwrite(bytes, 1, len, xlat_file);
    fflush(xlat_file);
  }
}

__attribute__((constructor)) static void xlat_open(void)
{
  xlat_file = fopen("/dev_hdd0/tmp/xlat_cthreads.txt", "w");
  rt_out_hook = xlat_copy;
}
#endif

#include "cthreads.c"
