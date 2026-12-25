// simd4: the forms ticket 051 added (translator test, written for this project; see docs/translator.md, "SIMD forms
// (051)"). Each instruction runs with its result in a register of its own, then in its first source, then in its second, and
// with one register for all three: code that writes one half before it reads the other fails there. No byte of an old
// result is 0, so bits that are not cleared show. FPCR stays 0, the only value the translator runs with.
#include "print.inc"

        // Print v\r as two lines: bits 0-63, then bits 64-127
        .macro PQ label, r
        fmov    x13, d\r
        CHECK   "\label", x13
        fmov    x13, v\r\().d[1]
        CHECK   "\label+", x13
        .endm

        // The start and the end of a loop over the \n rows of 32 bytes at \table. x26 is at the old result
        .macro EACH table, n
        adrp    x19, \table
        add     x19, x19, :lo12:\table
        mov     x20, #\n
1:      ldr     q29, [x26]
        ldp     q30, q31, [x19], #32
        .endm
        .macro NEXT
        subs    x20, x20, #1
        b.ne    1b
        .endm

        // \op of three registers written \p\()0\s: v0.2s, or d0 with an empty \s
        .macro THREE op, p, s, table, n
        EACH    \table, \n
        \op     \p\()29\s, \p\()30\s, \p\()31\s
        PQ      "\op\().\p\s", 29
        ldp     q1, q2, [x19, #-32]
        \op     \p\()1\s, \p\()1\s, \p\()2\s
        PQ      "\op\().\p\s\().n", 1
        ldp     q1, q2, [x19, #-32]
        \op     \p\()2\s, \p\()1\s, \p\()2\s
        PQ      "\op\().\p\s\().m", 2
        \op     \p\()30\s, \p\()30\s, \p\()30\s
        PQ      "\op\().\p\s\().nm", 30
        NEXT
        .endm

        // \op of two registers, the result written \d\()0\ds and the source \p\()0\s, with \last after them
        .macro TWO op, d, ds, p, s, table, n, last:vararg
        EACH    \table, \n
        \op     \d\()29\ds, \p\()30\s \last
        PQ      "\op\().\p\s", 29
        \op     \d\()31\ds, \p\()31\s \last
        PQ      "\op\().\p\s\().n", 31
        NEXT
        .endm

        .macro SHIFT op, p, s, sh
        ldp     q0, q1, [x26]
        ldr     q30, [x26, #32]
        \op     \p\()0\s, \p\()1\s, #\sh
        PQ      "\op\().\p\s\().\sh", 0
        \op     \p\()30\s, \p\()30\s, #\sh
        PQ      "\op\().\p\s\().\sh\().n", 30
        .endm

        // Element \i of size \t, to a W register whose 64 bits are all ones before
        .macro ELEMENT t, i
        ldp     q1, q31, [x26, #16]
        mvn     x13, xzr
        umov    w13, v1.\t[\i]
        CHECK   "umov.\t\().\i", x13
        mvn     x28, xzr
        umov    w28, v31.\t[\i]
        CHECK   "umov.\t\().\i\().31", x28
        .endm

        .macro IMMEDIATE op, arr, imm:vararg
        ldr     q30, [x26]
        \op     v30.\arr, \imm
        PQ      "\op\().\arr", 30
        .endm

        .text
        .globl  _start
_start:
        adrp    x26, old
        add     x26, x26, :lo12:old
        THREE   add, d, , ints, 14
        THREE   sub, d, , ints, 14
        THREE   add, v, .2s, ints, 14
        THREE   sub, v, .2s, ints, 14
        THREE   umaxp, v, .4s, ints, 14
        THREE   uqsub, h, , ints, 14
        .irp    op, and, bic, orr, orn, eor, bsl, bit, bif
        THREE   \op, v, .8b, ints, 4
        .endr
        THREE   fabd, s, , fps_s, 14
        THREE   fabd, d, , fps_d, 14

        TWO     neg, v, .2s, v, .2s, ints, 14
        TWO     cnt, v, .8b, v, .8b, ints, 14
        TWO     addv, b, , v, .8b, ints, 14
        TWO     fcmlt, s, , s, , fps_s, 14, , #0.0

        .irp    sh, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
        SHIFT   shl, v, .2s, \sh
        SHIFT   shl, d, , \sh
        .endr
        .irp    sh, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31
        SHIFT   shl, v, .2s, \sh
        SHIFT   shl, d, , \sh
        .endr
        .irp    sh, 32, 33, 40, 47, 48, 49, 62, 63
        SHIFT   shl, d, , \sh
        .endr
        .irp    sh, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16
        SHIFT   ushr, v, .2s, \sh
        SHIFT   ushr, d, , \sh
        .endr
        .irp    sh, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32
        SHIFT   ushr, v, .2s, \sh
        SHIFT   ushr, d, , \sh
        .endr
        .irp    sh, 33, 40, 47, 48, 49, 62, 63, 64
        SHIFT   ushr, d, , \sh
        .endr

        .irp    i, 0, 1, 2, 3
        ELEMENT s, \i
        .endr
        .irp    i, 0, 1, 2, 3, 4, 5, 6, 7
        ELEMENT h, \i
        .endr
        .irp    i, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
        ELEMENT b, \i
        .endr

        .irp    arr, 2s, 4s
        .irp    imm, 0, 0x81, 0xff
        IMMEDIATE mvni, \arr, #\imm
        IMMEDIATE mvni, \arr, #\imm, lsl #8
        IMMEDIATE mvni, \arr, #\imm, lsl #16
        IMMEDIATE mvni, \arr, #\imm, lsl #24
        IMMEDIATE mvni, \arr, #\imm, msl #8
        IMMEDIATE mvni, \arr, #\imm, msl #16
        .endr
        .endr
        .irp    imm, 0, 0xff, 0xff00000000000000, 0xff00ff0000ffff00, 0x00ff00ffff0000ff, 0xffffffffffffffff
        IMMEDIATE movi, 2d, #\imm
        .endr
        EXIT0

        .section .rodata
        .balign 16
        // The old result, then the values of the shifts and the elements: every byte differs
old:    .quad   0xa53cc35a96699669, 0x5ac33ca569966996
        .quad   0xf1e2d3c4b5a69788, 0x8f7e6d5c4b3a2918
        .quad   0x7081929394a5b6c9, 0x9b0c1d2e3f405162
        // Pairs of integers: carries out of and into each element, either sign, 16-bit values equal and either side
ints:   .quad   0xf0f0ccccaaaa5533, 0x1122334455667788, 0xff00f0f0cccc6655, 0x99aabbccddeeff01
        .quad   0x00000000ffffffff, 0xffffffff00000000, 0x0000000000000001, 0x0000000100000000
        .quad   0xffffffffffffffff, 0xffffffffffffffff, 0x0000000100000001, 0x8000000080000000
        .quad   0x0123456789abcdef, 0xfedcba9876543210, 0x8421842184218421, 0x1248124812481248
        .quad   0x7fffffff80000000, 0x800000007fffffff, 0x800000007fffffff, 0x7fffffff80000000
        .quad   0x0000000000000000, 0x0000000000000000, 0xffffffffffffffff, 0x0000000000000000
        .quad   0x8000000000000000, 0x0000000000000001, 0x8000000000000000, 0x0000000100000000
        .quad   0x0000000180000001, 0x8000000100000001, 0x0000000200000002, 0x0000000280000002
        .quad   0x123400000000ffff, 0x0000000000000000, 0x432100000001fffe, 0x0000000000000000
        .quad   0x123400000001fffe, 0x7fffffffffffffff, 0x432100000000ffff, 0xffffffff7fffffff
        .quad   0x1234000000008000, 0x0000000500000005, 0x4321000000007fff, 0x0000000600000004
        .quad   0x1234000000007fff, 0x0000000400000005, 0x4321000000008000, 0x8000000000000006
        .quad   0x123400000001abcd, 0x1111111122222222, 0x432100000002abcd, 0x4444444433333333
        .quad   0x8040201008040201, 0xffffffffffffffff, 0x7f3f1f0f07030100, 0xffffffffffffffff
        // Pairs of floats under other upper bits: zeros, infinities and NaNs in either place, subnormals, rounding
fps_s:  .quad   0x555555553fc00000, 0x1111111111111111, 0xaaaaaaaa40200000, 0x2222222222222222 // 1.5, 2.5
        .quad   0x5555555540200000, 0x1111111111111111, 0xaaaaaaaa3fc00000, 0x2222222222222222
        .quad   0x5555555500000000, 0x1111111111111111, 0xaaaaaaaa80000000, 0x2222222222222222
        .quad   0x5555555580000000, 0x1111111111111111, 0xaaaaaaaa00000000, 0x2222222222222222
        .quad   0x555555557f800000, 0x1111111111111111, 0xaaaaaaaaff800000, 0x2222222222222222
        .quad   0x55555555ff800000, 0x1111111111111111, 0xaaaaaaaaff800000, 0x2222222222222222 // the default NaN
        .quad   0x55555555ffc12345, 0x1111111111111111, 0xaaaaaaaaff812346, 0x2222222222222222 // the signalling one wins
        .quad   0x555555557f812345, 0x1111111111111111, 0xaaaaaaaaffc12346, 0x2222222222222222
        .quad   0x55555555ffc12345, 0x1111111111111111, 0xaaaaaaaabf800000, 0x2222222222222222
        .quad   0x55555555bf800000, 0x1111111111111111, 0xaaaaaaaaffc12346, 0x2222222222222222
        .quad   0x5555555580000001, 0x1111111111111111, 0xaaaaaaaa00000001, 0x2222222222222222
        .quad   0x555555557f7fffff, 0x1111111111111111, 0xaaaaaaaaff7fffff, 0x2222222222222222 // overflows
        .quad   0x55555555ff7fffff, 0x1111111111111111, 0xaaaaaaaaff800001, 0x2222222222222222
        .quad   0x555555554b800000, 0x1111111111111111, 0xaaaaaaaabf800001, 0x2222222222222222 // rounds
        // the same in double precision
fps_d:  .quad   0x3ff8000000000000, 0x1111111111111111, 0x4004000000000000, 0x2222222222222222
        .quad   0x4004000000000000, 0x1111111111111111, 0x3ff8000000000000, 0x2222222222222222
        .quad   0x0000000000000000, 0x1111111111111111, 0x8000000000000000, 0x2222222222222222
        .quad   0x8000000000000000, 0x1111111111111111, 0x0000000000000000, 0x2222222222222222
        .quad   0x7ff0000000000000, 0x1111111111111111, 0xfff0000000000000, 0x2222222222222222
        .quad   0xfff0000000000000, 0x1111111111111111, 0xfff0000000000000, 0x2222222222222222
        .quad   0xfff8000012345678, 0x1111111111111111, 0xfff0000012345679, 0x2222222222222222
        .quad   0x7ff0000012345678, 0x1111111111111111, 0xfff8000012345679, 0x2222222222222222
        .quad   0xfff8000012345678, 0x1111111111111111, 0xbff0000000000000, 0x2222222222222222
        .quad   0xbff0000000000000, 0x1111111111111111, 0xfff8000012345679, 0x2222222222222222
        .quad   0x8000000000000001, 0x1111111111111111, 0x0000000000000001, 0x2222222222222222
        .quad   0x7fefffffffffffff, 0x1111111111111111, 0xffefffffffffffff, 0x2222222222222222
        .quad   0xffefffffffffffff, 0x1111111111111111, 0xfff0000000000001, 0x2222222222222222
        .quad   0x4340000000000000, 0x1111111111111111, 0xbff0000000000001, 0x2222222222222222
