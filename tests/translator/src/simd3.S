// simd3: the forms ticket 040 added, the ones GCC makes in Starfall (translator test, written for this project; see
// docs/translator.md, "SIMD forms (040)"): SCVTF, UCVTF, FCVTZS and FCVTZU between SIMD&FP registers, S and D, and
// SSHR by immediate, .2S (and .4S again, on the same inputs) at every shift. The integer operands round both ways, to even on
// a tie, and up into the next power of two; the FP ones are NaNs, infinities, both zeros, subnormals and each side of
// every bound where the result saturates. FPCR stays 0 (round to nearest even), the only value the translator runs with. The
// destination is all ones before each instruction, or the source itself, so bits that are not cleared show.
#include "print.inc"

        // Print v\r as two lines: bits 0-63, then bits 64-127
        .macro PQ label, r=0
        fmov    x13, d\r
        CHECK   "\label", x13
        fmov    x13, v\r\().d[1]
        CHECK   "\label+", x13
        .endm

        // \op \sz\()0, \sz\()1 for each of the \n doublewords at \table, whose bits above S are not clean
        .macro CONVERT op, sz, table, n
        adrp    x19, \table
        add     x19, x19, :lo12:\table
        mov     x20, #\n
1:      ldr     x21, [x19], #8
        mvn     x22, xzr
        fmov    d1, x21
        fmov    v1.d[1], x22
        fmov    d0, x22
        fmov    v0.d[1], x22
        \op     \sz\()0, \sz\()1
        PQ      "\op\().\sz"
        subs    x20, x20, #1
        b.ne    1b
        // the destination is the source, and register 31
        fmov    v31.d[1], x22
        fmov    d31, x21
        \op     \sz\()31, \sz\()31
        PQ      "\op\().\sz\().v31", 31
        .endm

        .macro SHIFTS arr, sh
        ldr     q1, [x26]
        ldr     q0, [x26, #32]
        sshr    v0.\arr, v1.\arr, #\sh
        PQ      "sshr.\arr\().\sh"
        ldr     q30, [x26, #16]
        sshr    v30.\arr, v30.\arr, #\sh
        PQ      "sshr.\arr\().\sh\().v30", 30
        .endm

        .text
        .globl  _start
_start:
        .irp    op, scvtf, ucvtf
        CONVERT \op, s, ints_s, 24
        CONVERT \op, d, ints_d, 22
        .endr
        .irp    op, fcvtzs, fcvtzu
        CONVERT \op, s, fps_s, 34
        CONVERT \op, d, fps_d, 34
        .endr
        adrp    x26, lanes
        add     x26, x26, :lo12:lanes
        .irp    arr, 2s, 4s
        .irp    sh, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16
        SHIFTS  \arr, \sh
        .endr
        .irp    sh, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32
        SHIFTS  \arr, \sh
        .endr
        .endr
        EXIT0

        .section .rodata
        .balign 16
        // 32-bit integers under other upper bits; 24 bits fit a float exactly
ints_s: .quad   0xffffffff00000000, 0x5555555500000001, 0xaaaaaaaaffffffff, 0x000000007fffffff
        .quad   0xdeadbeef80000000, 0x0000000180000001, 0x1234567800ffffff, 0xffffffff01000000
        .quad   0x0000000001000001, 0x0000000001000002, 0x0000000001000003, 0x0000000001000005 // ties: even, exact, up, even
        .quad   0x00000000feffffff, 0x00000000fefffffd, 0x00000000fefffffb, 0x0000000002000003 // the same, negative; up
        .quad   0x0000000002000002, 0x0000000002000006, 0x000000007fffffbf, 0x000000007fffffc0 // tie to 2^31
        .quad   0x00000000ffffff7f, 0x00000000ffffff80, 0x00000000ffffff81, 0x0000000080000080 // UCVTF: tie to 2^32
        // 64-bit integers; 53 bits fit a double exactly
ints_d: .quad   0x0000000000000000, 0x0000000000000001, 0xffffffffffffffff, 0x7fffffffffffffff
        .quad   0x8000000000000000, 0x8000000000000001, 0x001fffffffffffff, 0x0020000000000000
        .quad   0x0020000000000001, 0x0020000000000002, 0x0020000000000003, 0xffdfffffffffffff // ties, and one negative
        .quad   0xffdffffffffffffd, 0x0040000000000003, 0x0040000000000006, 0x7ffffffffffffdff
        .quad   0x7ffffffffffffe00, 0xfffffffffffffbff, 0xfffffffffffffc00, 0xfffffffffffffc01
        .quad   0x8000000000000400, 0x8000000000000c00
        // single precision under other upper bits: zeros, NaNs, infinities, small values and both sides of each bound
fps_s:  .quad   0xffffffff00000000, 0x5555555580000000, 0xaaaaaaaa7fc00000, 0x00000000ffc12345
        .quad   0x000000007f800001, 0x00000000ff812345, 0x000000007f800000, 0x00000000ff800000
        .quad   0x0000000000000001, 0x00000000807fffff, 0x000000003f7fffff, 0x00000000bf7fffff // subnormals, +-(1 - ulp)
        .quad   0x000000003f800000, 0x00000000bf800000, 0x000000003fffffff, 0x00000000bfffffff
        .quad   0x00000000402df854, 0x00000000c02df854, 0x000000004effffff, 0x000000004f000000 // e; 2^31 - 128, 2^31
        .quad   0x000000004f000001, 0x00000000ceffffff, 0x00000000cf000000, 0x00000000cf000001 // and negative
        .quad   0x000000004f7fffff, 0x000000004f800000, 0x000000004f800001, 0x000000005f000000 // 2^32 - 256, 2^32; 2^63
        .quad   0x000000007f7fffff, 0x00000000ff7fffff, 0x000000004b7fffff, 0x00000000cb000001
        .quad   0x000000003f000000, 0x00000000bf000000
        // the same in double precision
fps_d:  .quad   0x0000000000000000, 0x8000000000000000, 0x7ff8000000000000, 0xfff8000012345678
        .quad   0x7ff0000000000001, 0xfff0000012345678, 0x7ff0000000000000, 0xfff0000000000000
        .quad   0x0000000000000001, 0x800fffffffffffff, 0x3fefffffffffffff, 0xbfefffffffffffff
        .quad   0x3ff0000000000000, 0xbff0000000000000, 0x3fffffffffffffff, 0xbfffffffffffffff
        .quad   0x4005bf0a8b145769, 0xc005bf0a8b145769, 0x43dfffffffffffff, 0x43e0000000000000 // e; 2^63 - 1024, 2^63
        .quad   0x43e0000000000001, 0xc3dfffffffffffff, 0xc3e0000000000000, 0xc3e0000000000001
        .quad   0x43efffffffffffff, 0x43f0000000000000, 0x43f0000000000001, 0x41dfffffffffffff // 2^64; near 2^31
        .quad   0x7fefffffffffffff, 0xffefffffffffffff, 0x432fffffffffffff, 0xc330000000000001
        .quad   0x3fe0000000000000, 0xbfe0000000000000
        .balign 16
lanes:  .quad   0x7fffffff80000001, 0x8000000000000001
        .quad   0xc1e0a55a3e1f5aa5, 0xffffffff7e81c3b7
        .quad   0xffffffffffffffff, 0xffffffffffffffff // the old destination
