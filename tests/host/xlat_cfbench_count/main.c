/* xlat_cfbench_count (ticket 032): tests/translator/libsrc/cfbench.c translated with recomp.py --count
 * (tests/translator/generated/cfbench_count.c, written by tests/translator/regenerate.sh). After the program's own
 * output it prints the counts, as xlat_breakout_count does for Breakout: the guest instructions run in each object
 * file, the chunk dispatches, and the calls to each runtime wrapper and out-of-line helper that were made. Since 032
 * the inline FP forms of guest.h (g_fadd_s and the others) are not helper calls, so FADD, FSUB, FMUL, FDIV and
 * FCMP do not appear; FSQRT, FCVT and SCVTF/UCVTF still do (docs/translator.md, "Floating-point speed (032)").
 * Every number is a count, so the output is the same on every run and host. */
#include <stdio.h>
#include <stdlib.h>

#include "../../../translator/runtime/runtime.c"
#include "../../../tests/translator/generated/cfbench_count.c"

static void report(void)
{
  fflush(stdout);
  printf("insns by object:");
  for (unsigned i = 0; i < rt_count_nobjects; i++)
    printf(" %s %llu", rt_count_objects[i], (unsigned long long)rt_guest_insns[i]);
  printf("\ndispatches %llu\ncalls:", (unsigned long long)rt_count_dispatches);
  for (unsigned i = 0; i < rt_count_ncalls; i++)
    if (rt_count_calls[i])
      printf(" %s %llu", rt_count_call_names[i], (unsigned long long)rt_count_calls[i]);
  printf("\n");
}

/* The generated C owns main and ends the run with the guest's exit system call, which calls exit(): report runs
 * then, after the guest's output. */
__attribute__((constructor)) static void count_at_exit(void)
{
  atexit(report);
}
