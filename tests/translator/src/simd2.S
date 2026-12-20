// simd2: the Advanced SIMD forms ticket 030 added, the ones GCC's vectoriser makes in switch-breakout (translator
// test, written for this project; see docs/translator.md, "SIMD forms (030)"): INS from a general register (.S
// element), UMOV to X (.D element), ZIP1 .4S and LD1 to one .S lane. Every lane index, both register halves, a
// destination whose other elements must stay, all-ones and sign-bit patterns, register 31 (WZR, SP) and high vector
// registers. LD1 reads a .data buffer of distinct bytes, so the little-endian element layout shows on the
// big-endian lane.
#include "print.inc"

        // Print v\r as two lines: bits 0-63, then bits 64-127
        .macro PQ label, r=0
        fmov    x13, d\r
        CHECK   "\label", x13
        fmov    x13, v\r\().d[1]
        CHECK   "\label+", x13
        .endm

        // v\r = the 128 bits at \sym
        .macro LQ r, sym
        adrp    x23, \sym
        add     x23, x23, :lo12:\sym
        ldr     q\r, [x23]
        .endm

        // \insn on v\r loaded from old, print v\r
        .macro VINS label, r, insn:vararg
        LQ      \r, old
        \insn
        PQ      "\label", \r
        .endm

        .text
        .globl  _start
_start:
        // ---- INS (general register), .S element: every index, from values whose upper 32 bits are garbage
        MOV64   x14, 0x5555aaaa12345678
        MOV64   x15, 0xdeadbeefffffffff
        MOV64   x16, 0x0123456780000000
        MOV64   x17, 0xffffffff00000001
        .irp    i, 0, 1, 2, 3
        VINS    "ins.s\i\().w14", 0, mov v0.s[\i], w14
        VINS    "ins.s\i\().ones", 0, mov v0.s[\i], w15
        VINS    "ins.s\i\().sign", 0, mov v0.s[\i], w16
        VINS    "ins.s\i\().one", 0, mov v0.s[\i], w17
        VINS    "ins.s\i\().wzr", 0, mov v0.s[\i], wzr
        VINS    "ins.s\i\().v31", 31, mov v31.s[\i], w14
        .endr
        // two inserts into one register, as Breakout does
        LQ      30, old
        mov     v30.s[1], w15
        mov     v30.s[2], w16
        PQ      "ins.s1s2.v30", 30

        // ---- UMOV to X, .D element (mov xN, vM.d[i])
        LQ      1, old
        mov     x18, v1.d[0]
        CHECK   "umov.d0", x18
        mov     x18, v1.d[1]
        CHECK   "umov.d1", x18
        LQ      31, ones
        mov     x19, v31.d[0]
        CHECK   "umov.v31.d0", x19
        mov     x19, v31.d[1]
        CHECK   "umov.v31.d1", x19
        LQ      20, sign
        mov     x20, v20.d[1]
        CHECK   "umov.v20.d1", x20
        mov     x20, v20.d[0]
        CHECK   "umov.v20.d0", x20
        // the destination register 31 is XZR: nothing is written, the vector is unchanged
        umov    xzr, v20.d[1]
        PQ      "umov.xzr", 20

        // ---- ZIP1 .4S: (n, m) pairs, and the destination equal to a source
        adrp    x26, zset
        add     x26, x26, :lo12:zset
        mov     x21, #4
1:      ldr     q1, [x26]
        ldr     q2, [x26, #16]
        LQ      0, old
        zip1    v0.4s, v1.4s, v2.4s
        PQ      "zip1"
        zip1    v3.4s, v2.4s, v1.4s
        PQ      "zip1.rev", 3
        ldr     q4, [x26]
        zip1    v4.4s, v4.4s, v2.4s
        PQ      "zip1.d=n", 4
        ldr     q4, [x26, #16]
        zip1    v4.4s, v1.4s, v4.4s
        PQ      "zip1.d=m", 4
        zip1    v5.4s, v1.4s, v1.4s
        PQ      "zip1.n=m", 5
        add     x26, x26, #32
        subs    x21, x21, #1
        b.ne    1b
        LQ      30, ones
        LQ      31, sign
        zip1    v31.4s, v31.4s, v30.4s
        PQ      "zip1.v31", 31

        // ---- LD1 to one .S lane, no writeback: every lane, from aligned and unaligned addresses
        adrp    x19, buf
        add     x19, x19, :lo12:buf
        add     x22, x19, #7
        .irp    i, 0, 1, 2, 3
        VINS    "ld1.s\i", 0, ld1 {v0.s}[\i], [x19]
        VINS    "ld1.s\i\().unal", 0, ld1 {v0.s}[\i], [x22]
        VINS    "ld1.s\i\().v31", 31, ld1 {v31.s}[\i], [x19]
        .endr
        add     x24, x19, #16
        LQ      7, ones
        ld1     {v7.s}[1], [x24]
        ld1     {v7.s}[2], [x22]
        PQ      "ld1.s1s2", 7
        // SP as the base
        mov     x25, sp
        sub     sp, sp, #16
        MOV64   x13, 0x89abcdef80000000
        str     x13, [sp]
        LQ      6, old
        ld1     {v6.s}[3], [sp]
        PQ      "ld1.sp", 6
        mov     x13, sp
        add     sp, sp, #16
        sub     x13, x25, x13
        CHECK   "ld1.sp nowb", x13
        EXIT0

        .section .rodata
        .balign 16
        // the old destination: every byte differs
old:    .quad   0x28b03d5ee40c7c47, 0x0a18dc5ba3198976
ones:   .quad   0xffffffffffffffff, 0xffffffffffffffff
sign:   .quad   0x8000000080000000, 0x8000000080000000
        // ZIP1 operand pairs (n, m)
zset:   .quad   0xa71f395c61d79f87, 0xdd8a8f48c95e84ab
        .quad   0xcbd19180d610af19, 0x2ddadd980cbf9d5e
        .quad   0x7fffffff80000000, 0x00000001fffffffe
        .quad   0xffffffff00000000, 0x80000000ffffffff
        .quad   0x0000000000000000, 0xffffffffffffffff
        .quad   0xffffffffffffffff, 0x0000000000000000
        .quad   0x641dcedd32b6e32e, 0x0f5763ea3103cd7a
        .quad   0x12e361b6a85bb2c0, 0x3ed2631a33674420

        .data
        .balign 16
buf:    .quad   0x8f8e8d8c8b8a8988, 0x0706050403020100
        .quad   0x9796959493929190, 0x1f1e1d1c1b1a1918
