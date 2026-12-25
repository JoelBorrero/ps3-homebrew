/* C23's <stdckdint.h>, as far as libxm uses it, for compilers without it (GCC before 14), written for ticket 056.
 * make-music.sh adds this folder with -idirafter, so a compiler's own header comes first. */
#define ckd_add(r, a, b) __builtin_add_overflow(a, b, r)
#define ckd_sub(r, a, b) __builtin_sub_overflow(a, b, r)
#define ckd_mul(r, a, b) __builtin_mul_overflow(a, b, r)
