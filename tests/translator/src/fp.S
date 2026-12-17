// fp: every scalar floating-point instruction of ticket 022 in single and double precision (translator test, written
// for this project; see docs/translator.md). Operands come from tables in .rodata: zeros of both signs, infinities,
// the largest and smallest normals, the smallest subnormal, quiet and signalling NaNs with payloads, halfway cases
// for each rounding, conversion boundaries (2^31, 2^32, 2^63, 2^64, -1) and integers that would round twice through
// double precision. Each loop prints one line per case: the result's 64 bits (so the zeroed upper half of an S
// result shows), the general register a conversion writes, or the NZCV of a compare.
#include "print.inc"

        // x23 = \tbl
        .macro TABLE tbl
        adrp    x23, \tbl
        add     x23, x23, :lo12:\tbl
        .endm

        // \op on every pair of the \n entries of \tbl (entries of 1 << \sh bytes): \op \sz0, \sz1, \sz2
        .macro PAIRS op, sz, sh, tbl, n, label
        TABLE   \tbl
        mov     x21, #0
1:      mov     x22, #0
2:      ldr     \sz\()1, [x23, x21, lsl #\sh]
        ldr     \sz\()2, [x23, x22, lsl #\sh]
        \op     \sz\()0, \sz\()1, \sz\()2
        fmov    x13, d0
        CHECK   "\label", x13
        add     x22, x22, #1
        cmp     x22, #\n
        b.lo    2b
        add     x21, x21, #1
        cmp     x21, #\n
        b.lo    1b
        .endm

        // A compare on every pair: prints NZCV
        .macro CMPS op, sz, sh, tbl, n, label
        TABLE   \tbl
        mov     x21, #0
1:      mov     x22, #0
2:      ldr     \sz\()1, [x23, x21, lsl #\sh]
        ldr     \sz\()2, [x23, x22, lsl #\sh]
        \op     \sz\()1, \sz\()2
        CHECKF  "\label", xzr
        add     x22, x22, #1
        cmp     x22, #\n
        b.lo    2b
        add     x21, x21, #1
        cmp     x21, #\n
        b.lo    1b
        .endm

        // A conditional compare or select on every pair, after cmp x21, x22 (so the condition holds for some)
        .macro CONDS op, sz, sh, tbl, n, label, args:vararg
        TABLE   \tbl
        mov     x21, #0
1:      mov     x22, #0
2:      ldr     \sz\()1, [x23, x21, lsl #\sh]
        ldr     \sz\()2, [x23, x22, lsl #\sh]
        movi    d0, #0
        cmp     x21, x22
        \op     \args
        SAVE_FLAGS
        PRINT_STR "\label "
        fmov    x9, d0
        bl      print_hexf
        add     x22, x22, #1
        cmp     x22, #\n
        b.lo    2b
        add     x21, x21, #1
        cmp     x21, #\n
        b.lo    1b
        .endm

        // \op \sz0, \sz1, \sz2, \sz3 on every triple of \tbl
        .macro TRIPLES op, sz, sh, tbl, n, label
        TABLE   \tbl
        mov     x21, #0
1:      mov     x22, #0
2:      mov     x24, #0
3:      ldr     \sz\()1, [x23, x21, lsl #\sh]
        ldr     \sz\()2, [x23, x22, lsl #\sh]
        ldr     \sz\()3, [x23, x24, lsl #\sh]
        \op     \sz\()0, \sz\()1, \sz\()2, \sz\()3
        fmov    x13, d0
        CHECK   "\label", x13
        add     x24, x24, #1
        cmp     x24, #\n
        b.lo    3b
        add     x22, x22, #1
        cmp     x22, #\n
        b.lo    2b
        add     x21, x21, #1
        cmp     x21, #\n
        b.lo    1b
        .endm

        // \op \sz0, \sz1, \sz2, \sz3 on the \n listed triples of \tbl (3 entries each, post-indexed loads)
        .macro LISTED op, sz, tbl, n, label
        TABLE   \tbl
        mov     x21, #\n
1:      ldr     \sz\()1, [x23], #8
        ldr     \sz\()2, [x23], #8
        ldr     \sz\()3, [x23], #8
        \op     \sz\()0, \sz\()1, \sz\()2, \sz\()3
        fmov    x13, d0
        CHECK   "\label", x13
        subs    x21, x21, #1
        b.ne    1b
        .endm

        // \op \dst0, \src1 on every entry: the result's 64 bits
        .macro UNARY op, dst, src, sh, tbl, n, label, args:vararg
        TABLE   \tbl
        mov     x21, #0
1:      ldr     \src\()1, [x23, x21, lsl #\sh]
        movi    d0, #0
        \op     \dst\()0, \src\()1 \args
        fmov    x13, d0
        CHECK   "\label", x13
        add     x21, x21, #1
        cmp     x21, #\n
        b.lo    1b
        .endm

        // \op \sz1 (compare with zero) on every entry: NZCV
        .macro CMPZ op, sz, sh, tbl, n, label
        TABLE   \tbl
        mov     x21, #0
1:      ldr     \sz\()1, [x23, x21, lsl #\sh]
        \op     \sz\()1, #0.0
        CHECKF  "\label", xzr
        add     x21, x21, #1
        cmp     x21, #\n
        b.lo    1b
        .endm

        // A conversion to a general register: \op \g13, \sz1 [, #fbits]
        .macro TOINT op, g, sz, sh, tbl, n, label, args:vararg
        TABLE   \tbl
        mov     x21, #0
1:      ldr     \sz\()1, [x23, x21, lsl #\sh]
        mov     x13, #-1
        \op     \g\()13, \sz\()1 \args
        CHECK   "\label", x13
        add     x21, x21, #1
        cmp     x21, #\n
        b.lo    1b
        .endm

        // A conversion from a general register: \op \sz0, \g14 [, #fbits], over the integer table
        .macro FROMINT op, sz, g, label, args:vararg
        TABLE   ints
        mov     x21, #0
1:      ldr     x14, [x23, x21, lsl #3]
        mvn     x13, xzr
        fmov    d0, x13
        \op     \sz\()0, \g\()14 \args
        fmov    x13, d0
        CHECK   "\label", x13
        add     x21, x21, #1
        cmp     x21, #NINTS
        b.lo    1b
        .endm

        // Every scalar instruction in size \sz (s or d), table entries of 1 << \sh bytes
        .macro ALL sz, sh
        PAIRS   fadd, \sz, \sh, bin_\sz, NBIN, "fadd.\sz"
        PAIRS   fsub, \sz, \sh, bin_\sz, NBIN, "fsub.\sz"
        PAIRS   fmul, \sz, \sh, bin_\sz, NBIN, "fmul.\sz"
        PAIRS   fdiv, \sz, \sh, bin_\sz, NBIN, "fdiv.\sz"
        PAIRS   fnmul, \sz, \sh, bin_\sz, NBIN, "fnmul.\sz"
        PAIRS   fmax, \sz, \sh, bin_\sz, NBIN, "fmax.\sz"
        PAIRS   fmin, \sz, \sh, bin_\sz, NBIN, "fmin.\sz"
        PAIRS   fmaxnm, \sz, \sh, bin_\sz, NBIN, "fmaxnm.\sz"
        PAIRS   fminnm, \sz, \sh, bin_\sz, NBIN, "fminnm.\sz"
        TRIPLES fmadd, \sz, \sh, tri_\sz, NTRI, "fmadd.\sz"
        TRIPLES fmsub, \sz, \sh, tri_\sz, NTRI, "fmsub.\sz"
        TRIPLES fnmadd, \sz, \sh, tri_\sz, NTRI, "fnmadd.\sz"
        TRIPLES fnmsub, \sz, \sh, tri_\sz, NTRI, "fnmsub.\sz"
        LISTED  fmadd, \sz, fma_\sz, NFMA, "fmadd.list.\sz"
        LISTED  fnmsub, \sz, fma_\sz, NFMA, "fnmsub.list.\sz"
        CMPS    fcmp, \sz, \sh, bin_\sz, NBIN, "fcmp.\sz"
        CMPS    fcmpe, \sz, \sh, bin_\sz, NBIN, "fcmpe.\sz"
        CMPZ    fcmp, \sz, \sh, un_\sz, NUN, "fcmp0.\sz"
        CMPZ    fcmpe, \sz, \sh, un_\sz, NUN, "fcmpe0.\sz"
        CONDS   fccmp, \sz, \sh, bin_\sz, NBIN, "fccmp.\sz", \sz\()1, \sz\()2, #0b1001, gt
        CONDS   fccmpe, \sz, \sh, bin_\sz, NBIN, "fccmpe.\sz", \sz\()2, \sz\()1, #0b0100, ls
        CONDS   fcsel, \sz, \sh, bin_\sz, NBIN, "fcsel.\sz", \sz\()0, \sz\()1, \sz\()2, lt
        UNARY   fmov, \sz, \sz, \sh, un_\sz, NUN, "fmov.\sz"
        UNARY   fabs, \sz, \sz, \sh, un_\sz, NUN, "fabs.\sz"
        UNARY   fneg, \sz, \sz, \sh, un_\sz, NUN, "fneg.\sz"
        UNARY   fsqrt, \sz, \sz, \sh, un_\sz, NUN, "fsqrt.\sz"
        UNARY   frintn, \sz, \sz, \sh, un_\sz, NUN, "frintn.\sz"
        UNARY   frinta, \sz, \sz, \sh, un_\sz, NUN, "frinta.\sz"
        UNARY   frintp, \sz, \sz, \sh, un_\sz, NUN, "frintp.\sz"
        UNARY   frintm, \sz, \sz, \sh, un_\sz, NUN, "frintm.\sz"
        UNARY   frintz, \sz, \sz, \sh, un_\sz, NUN, "frintz.\sz"
        UNARY   frintx, \sz, \sz, \sh, un_\sz, NUN, "frintx.\sz"
        UNARY   frinti, \sz, \sz, \sh, un_\sz, NUN, "frinti.\sz"
        .irp    op, fcvtns, fcvtnu, fcvtas, fcvtau, fcvtps, fcvtpu, fcvtms, fcvtmu, fcvtzs, fcvtzu
        TOINT   \op, w, \sz, \sh, un_\sz, NUN, "\op\().w.\sz"
        TOINT   \op, x, \sz, \sh, un_\sz, NUN, "\op\().x.\sz"
        .endr
        .irp    op, fcvtzs, fcvtzu
        .irp    fb, 1, 16, 32
        TOINT   \op, w, \sz, \sh, un_\sz, NUN, "\op\().w.\sz\().\fb", , #\fb
        .endr
        .irp    fb, 1, 16, 32, 64
        TOINT   \op, x, \sz, \sh, un_\sz, NUN, "\op\().x.\sz\().\fb", , #\fb
        .endr
        .endr
        .irp    op, scvtf, ucvtf
        FROMINT \op, \sz, w, "\op\().\sz\().w"
        FROMINT \op, \sz, x, "\op\().\sz\().x"
        .irp    fb, 1, 16, 32
        FROMINT \op, \sz, w, "\op\().\sz\().w.\fb", , #\fb
        .endr
        .irp    fb, 1, 16, 32, 64
        FROMINT \op, \sz, x, "\op\().\sz\().x.\fb", , #\fb
        .endr
        .endr
        .irp    v, 1.0, -2.5, 0.125, 31.0, -0.2421875, 2.0, 0.5, -1.0
        movi    d0, #0
        fmov    \sz\()0, #\v
        fmov    x13, d0
        CHECK   "fmovi.\sz \v", x13
        .endr
        .endm

        .text
        .globl  _start
_start:
        ALL     d, 3
        ALL     s, 2
        UNARY   fcvt, s, d, 3, un_d, NUN, "fcvt.ds"
        UNARY   fcvt, d, s, 2, un_s, NUN, "fcvt.sd"

        // FMOV to and from general registers, and the upper half V.D[1]
        MOV64   x15, 0x0123456789abcdef
        MOV64   x16, 0xfedcba9876543210
        mvn     x13, xzr
        fmov    d0, x13
        fmov    v0.d[1], x13
        fmov    s0, w15
        fmov    x13, d0
        CHECK   "fmov.from.w", x13
        fmov    x13, v0.d[1]
        CHECK   "fmov.from.w+", x13
        fmov    v0.d[1], x16
        fmov    d1, x16
        fmov    w13, s1
        CHECK   "fmov.to.w", x13
        fmov    x13, d0
        CHECK   "fmov.from.d1.low", x13
        fmov    x13, v0.d[1]
        CHECK   "fmov.from.d1", x13
        fmov    d0, x15
        fmov    x13, v0.d[1]
        CHECK   "fmov.from.x+", x13
        fmov    x13, d0
        CHECK   "fmov.to.x", x13
        fmov    v0.d[1], x15
        fmov    x13, v0.d[1]
        CHECK   "fmov.to.d1", x13
        fmov    s2, wzr
        fmov    x13, d2
        CHECK   "fmov.from.wzr", x13
        EXIT0

        .section .rodata
        .balign 8
        .set    NBIN, 15
bin_d:  .quad   0x0000000000000000, 0x8000000000000000, 0x3ff0000000000000, 0xc004000000000000
        .quad   0x7ff0000000000000, 0xfff0000000000000, 0x7fefffffffffffff, 0x0010000000000000
        .quad   0x8000000000000001, 0x3fb999999999999a, 0x7ff8000000000123, 0xfff800000000abcd
        .quad   0x7ff0000000000456, 0xfff4000000000789, 0x000fffffffffffff
        .set    NTRI, 7
tri_d:  .quad   0x0000000000000000, 0x8000000000000000, 0x3ff0000000000000, 0xbff8000000000000
        .quad   0x7ff0000000000000, 0x7ff8000000000123, 0xfff0000000000456
        .set    NFMA, 8
        // n, m, a: products that cancel exactly or nearly, a halfway product, an underflowing product, overflow
fma_d:  .quad   0x3ff0000000000001, 0x3fefffffffffffff, 0xbff0000000000000
        .quad   0x3ff0000000000001, 0x3ff0000000000001, 0xbff0000000000000
        .quad   0x3ff8000000000000, 0x4000000000000000, 0xc008000000000000
        .quad   0x3ff0000000000001, 0x3ca0000000000000, 0x3ff0000000000000
        .quad   0x0010000000000000, 0x3cb0000000000000, 0x8000000000000000
        .quad   0x0010000000000000, 0xbcb0000000000000, 0x0000000000000000
        .quad   0x7fefffffffffffff, 0x4000000000000000, 0xffefffffffffffff
        .quad   0x0000000000000003, 0x3fe0000000000000, 0x8000000000000001
        .set    NUN, 38
un_d:   .quad   0x0000000000000000, 0x8000000000000000, 0x3fe0000000000000, 0x3ff8000000000000
        .quad   0x4004000000000000, 0xc004000000000000, 0xbfe0000000000000, 0xbfd999999999999a
        .quad   0x3fdfffffffffffff, 0x432fffffffffffff, 0x4330000000000001, 0x7e37e43c8800759c
        .quad   0x81a56e1fc2f8f359, 0x0000000000000001, 0x8000000000000001, 0x7fefffffffffffff
        .quad   0xffefffffffffffff, 0x7ff0000000000000, 0xfff0000000000000, 0x7ff8000000000123
        .quad   0xfff0000000000456, 0x43e0000000000000, 0xc3e0000000000000, 0x43f0000000000000
        .quad   0xbff0000000000000, 0x41e0000000000000, 0xc1e0000000200000, 0xc1e0000000100000
        .quad   0x41dfffffffe00000, 0x41effffffff00000, 0x41f0000000000000, 0x43dfffffffffffff
        .quad   0xc3e0000000000001, 0x43efffffffffffff, 0x400d99999999999a, 0xc01e000000000000
        .quad   0x3ff0000000000000, 0xbfefffffffffffff

        .balign 4
bin_s:  .word   0x00000000, 0x80000000, 0x3f800000, 0xc0200000, 0x7f800000, 0xff800000, 0x7f7fffff, 0x00800000
        .word   0x80000001, 0x3dcccccd, 0x7fc00123, 0xffc0abcd, 0x7f800456, 0xffa00789, 0x007fffff
tri_s:  .word   0x00000000, 0x80000000, 0x3f800000, 0xbfc00000, 0x7f800000, 0x7fc00123, 0xff800456
        .balign 8
fma_s:  .quad   0x3f800001, 0x3f7fffff, 0xbf800000
        .quad   0x3f800001, 0x3f800001, 0xbf800000
        .quad   0x3fc00000, 0x40000000, 0xc0400000
        .quad   0x3f800001, 0x33800000, 0x3f800000
        .quad   0x00800000, 0x34000000, 0x80000000
        .quad   0x00800000, 0xb4000000, 0x00000000
        .quad   0x7f7fffff, 0x40000000, 0xff7fffff
        .quad   0x00000003, 0x3f000000, 0x80000001
un_s:   .word   0x00000000, 0x80000000, 0x3f000000, 0x3fc00000, 0x40200000, 0xc0200000, 0xbf000000, 0xbecccccd
        .word   0x3effffff, 0x4affffff, 0x4b000001, 0x7e967699, 0x8a2c3e5f, 0x00000001, 0x80000001, 0x7f7fffff
        .word   0xff7fffff, 0x7f800000, 0xff800000, 0x7fc00123, 0xff800456, 0x5f000000, 0xdf000000, 0x5f800000
        .word   0xbf800000, 0x4f000000, 0xcf000001, 0xcf000000, 0x4effffff, 0x4f7fffff, 0x4f800000, 0x5effffff
        .word   0xdf000001, 0x5f7fffff, 0x406ccccd, 0xc0f00000, 0x3f800000, 0xbf7fffff

        .balign 8
        .set    NINTS, 17
ints:   .quad   0x0000000000000000, 0x0000000000000001, 0xffffffffffffffff, 0x7fffffffffffffff
        .quad   0x8000000000000000, 0x00000000ffffffff, 0x0000000080000000, 0x0020000000000001
        .quad   0x0020000000000003, 0x1000001000000001, 0x8000008000000001, 0xfffffe8000000001
        .quad   0x0000000001000001, 0x0000000081000001, 0x00000000ffffff81, 0xffffffff80000001
        .quad   0x123456789abcdef0
