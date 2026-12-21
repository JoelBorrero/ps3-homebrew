/* xlat_cthreads_lse (ticket 033): 031's cthreads built for LSE, translated, on the PS3 thread backend
 * (translator/runtime/thread_ps3.c). The runtime with RT_THREADS, then the generated C, whose main runs the program
 * and ends it with exit(). The Makefile puts translator/runtime and tests/translator/generated on the include path. */
#define RT_THREADS 1
#include "runtime.c"
#include "cthreads_lse.c"
