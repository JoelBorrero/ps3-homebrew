// simd: every entry of the vector list and the FP and SIMD loads and stores in every form (translator test, written
// for this project; see docs/translator.md). Each list entry runs on three operand sets whose lanes all differ (and
// once with the destination equal to a source); FP lanes include zeros, infinities, subnormals and NaNs. The loads
// read a .data buffer of distinct bytes, so the little-endian element layout shows on the big-endian lane; the
// stores write a second buffer that is then printed. Writeback values are printed as offsets from the buffers.
#include "print.inc"

        // Print v\r as two lines: bits 0-63, then bits 64-127
        .macro PQ label, r=0
        fmov    x13, d\r
        CHECK   "\label", x13
        fmov    x13, v\r\().d[1]
        CHECK   "\label+", x13
        .endm

        // \insn on the three operand sets of \tbl (q1 = n, q2 = m, q0 = the old destination), printing v0
        .macro VOP tbl, label, insn:vararg
        adrp    x23, \tbl
        add     x23, x23, :lo12:\tbl
        mov     x21, #3
1:      ldr     q1, [x23]
        ldr     q2, [x23, #16]
        ldr     q0, [x23, #32]
        \insn
        PQ      "\label"
        add     x23, x23, #48
        subs    x21, x21, #1
        b.ne    1b
        .endm

        // Zero the 64 bytes of wbuf (x20)
        .macro CLEAR
        stp     xzr, xzr, [x20]
        stp     xzr, xzr, [x20, #16]
        stp     xzr, xzr, [x20, #32]
        stp     xzr, xzr, [x20, #48]
        .endm

        // Print wbuf as 8 little-endian doublewords, then clear it
        .macro DUMP label
        mov     x22, #0
1:      ldr     x14, [x20, x22, lsl #3]
        CHECK   "\label", x14
        add     x22, x22, #1
        cmp     x22, #8
        b.lo    1b
        CLEAR
        .endm

        // \insn loads v0 (old value all ones); print it
        .macro LD label, insn:vararg
        mvn     x13, xzr
        fmov    d0, x13
        fmov    v0.d[1], x13
        \insn
        PQ      "\label"
        .endm

        // x21 = buf + 32; \insn loads with writeback of x21; print v0 and x21 - buf
        .macro LDWB label, insn:vararg
        add     x21, x19, #32
        LD      "\label", \insn
        sub     x14, x21, x19
        CHECK   "\label wb", x14
        .endm

        // x21 = wbuf + 32; \insn stores with writeback of x21; print x21 - wbuf and wbuf
        .macro STWB label, insn:vararg
        add     x21, x20, #32
        \insn
        sub     x14, x21, x20
        CHECK   "\label wb", x14
        DUMP    "\label"
        .endm

        .text
        .globl  _start
_start:
        // ---- the vector list
        VOP     iset, "add.16b", add v0.16b, v1.16b, v2.16b
        VOP     iset, "add.4s", add v0.4s, v1.4s, v2.4s
        VOP     iset, "sub.4s", sub v0.4s, v1.4s, v2.4s
        VOP     iset, "mul.4s", mul v0.4s, v1.4s, v2.4s
        VOP     iset, "and.16b", and v0.16b, v1.16b, v2.16b
        VOP     iset, "eor.16b", eor v0.16b, v1.16b, v2.16b
        VOP     iset, "orn.16b", orn v0.16b, v1.16b, v2.16b
        VOP     iset, "bit.16b", bit v0.16b, v1.16b, v2.16b
        VOP     iset, "bsl.16b", bsl v0.16b, v1.16b, v2.16b
        VOP     iset, "cmgt.4s", cmgt v0.4s, v1.4s, v2.4s
        VOP     iset, "cmgt.4s.rev", cmgt v0.4s, v2.4s, v1.4s
        VOP     iset, "umax.16b", umax v0.16b, v1.16b, v2.16b
        VOP     iset, "shl.4s.0", shl v0.4s, v1.4s, #0
        VOP     iset, "shl.4s.5", shl v0.4s, v1.4s, #5
        VOP     iset, "shl.4s.31", shl v0.4s, v1.4s, #31
        VOP     iset, "sshr.4s.1", sshr v0.4s, v1.4s, #1
        VOP     iset, "sshr.4s.7", sshr v0.4s, v1.4s, #7
        VOP     iset, "sshr.4s.32", sshr v0.4s, v1.4s, #32
        VOP     iset, "addv.4s", addv s0, v1.4s
        VOP     fset, "fadd.4s", fadd v0.4s, v1.4s, v2.4s
        VOP     fset, "fmul.4s", fmul v0.4s, v1.4s, v2.4s
        VOP     fset, "fmul.4s.s0", fmul v0.4s, v1.4s, v2.s[0]
        VOP     fset, "fmul.4s.s1", fmul v0.4s, v1.4s, v2.s[1]
        VOP     fset, "fmul.4s.s2", fmul v0.4s, v1.4s, v2.s[2]
        VOP     fset, "fmul.4s.s3", fmul v0.4s, v1.4s, v2.s[3]
        // the destination is also a source
        VOP     iset, "add.4s.alias", add v1.4s, v1.4s, v1.4s
        PQ      "add.4s.alias.v1", 1
        VOP     iset, "add.16b.alias", add v2.16b, v1.16b, v2.16b
        PQ      "add.16b.alias.v2", 2
        VOP     iset, "bsl.16b.alias", bsl v1.16b, v1.16b, v2.16b
        PQ      "bsl.16b.alias.v1", 1
        VOP     fset, "fmul.4s.alias", fmul v2.4s, v1.4s, v2.s[3]
        PQ      "fmul.4s.alias.v2", 2
        VOP     iset, "addv.4s.alias", addv s1, v1.4s
        PQ      "addv.4s.alias.v1", 1
        // a high register for the by-element form (M = 1)
        adrp    x23, fset
        add     x23, x23, :lo12:fset
        ldr     q1, [x23]
        ldr     q22, [x23, #16]
        fmul    v0.4s, v1.4s, v22.s[2]
        PQ      "fmul.4s.v22"
        // MOVI: each destination's old value is all ones
        .irp    imm, "#0x1", "#0xff, lsl #8", "#0xa5, lsl #16", "#0x80, lsl #24", "#0x5a, msl #8", "#0x3c, msl #16"
        LD      "movi.4s \imm", movi v0.4s, \imm
        LD      "movi.2s \imm", movi v0.2s, \imm
        .endr
        LD      "movi.1d 0", movi d0, #0
        LD      "movi.1d ff00", movi d0, #0xff00ff0000ffff00
        LD      "movi.1d all", movi d0, #0xffffffffffffffff

        // ---- FP and SIMD loads and stores
        adrp    x19, buf
        add     x19, x19, :lo12:buf
        adrp    x20, wbuf
        add     x20, x20, :lo12:wbuf
        mov     x15, #3
        mov     x16, #-2
        mov     w17, #-1
        // unsigned offset
        LD      "ldr b uoff", ldr b0, [x19, #5]
        LD      "ldr h uoff", ldr h0, [x19, #6]
        LD      "ldr s uoff", ldr s0, [x19, #12]
        LD      "ldr d uoff", ldr d0, [x19, #16]
        LD      "ldr q uoff", ldr q0, [x19, #32]
        // unscaled
        LD      "ldr b unsc", ldur b0, [x19]
        LD      "ldr h unsc", ldur h0, [x19, #3]
        LD      "ldr s unsc", ldur s0, [x19, #7]
        LD      "ldr d unsc", ldur d0, [x19, #9]
        LD      "ldr q unsc", ldur q0, [x19, #1]
        // pre- and post-index
        LDWB    "ldr b pre", ldr b0, [x21, #-3]!
        LDWB    "ldr h pre", ldr h0, [x21, #2]!
        LDWB    "ldr s pre", ldr s0, [x21, #-4]!
        LDWB    "ldr d pre", ldr d0, [x21, #8]!
        LDWB    "ldr q pre", ldr q0, [x21, #-16]!
        LDWB    "ldr b post", ldr b0, [x21], #1
        LDWB    "ldr h post", ldr h0, [x21], #-2
        LDWB    "ldr s post", ldr s0, [x21], #4
        LDWB    "ldr d post", ldr d0, [x21], #-8
        LDWB    "ldr q post", ldr q0, [x21], #16
        // register offset: lsl scaled, uxtw, sxtw scaled (a negative index), sxtx
        LD      "ldr b reg-lsl-s", ldr b0, [x19, x15, lsl #0]
        LD      "ldr h reg-lsl-s", ldr h0, [x19, x15, lsl #1]
        LD      "ldr s reg-lsl-s", ldr s0, [x19, x15, lsl #2]
        LD      "ldr d reg-lsl-s", ldr d0, [x19, x15, lsl #3]
        LD      "ldr q reg-lsl-s", ldr q0, [x19, x15, lsl #4]
        LD      "ldr b reg-uxtw", ldr b0, [x19, w15, uxtw]
        LD      "ldr h reg-uxtw", ldr h0, [x19, w15, uxtw]
        LD      "ldr s reg-uxtw", ldr s0, [x19, w15, uxtw]
        LD      "ldr d reg-uxtw", ldr d0, [x19, w15, uxtw]
        LD      "ldr q reg-uxtw", ldr q0, [x19, w15, uxtw]
        add     x21, x19, #48
        LD      "ldr b reg-sxtw-s", ldr b0, [x21, w17, sxtw #0]
        LD      "ldr h reg-sxtw-s", ldr h0, [x21, w17, sxtw #1]
        LD      "ldr s reg-sxtw-s", ldr s0, [x21, w17, sxtw #2]
        LD      "ldr d reg-sxtw-s", ldr d0, [x21, w17, sxtw #3]
        LD      "ldr q reg-sxtw-s", ldr q0, [x21, w17, sxtw #4]
        LD      "ldr b reg-sxtx", ldr b0, [x21, x16, sxtx]
        LD      "ldr h reg-sxtx", ldr h0, [x21, x16, sxtx]
        LD      "ldr s reg-sxtx", ldr s0, [x21, x16, sxtx]
        LD      "ldr d reg-sxtx", ldr d0, [x21, x16, sxtx]
        LD      "ldr q reg-sxtx", ldr q0, [x21, x16, sxtx]
        // literals
        LD      "ldr s lit", ldr s0, lit_s
        LD      "ldr d lit", ldr d0, lit_d
        LD      "ldr q lit", ldr q0, lit_q
        // pairs: offset, pre, post and no-allocate
        LD      "ldp s off", ldp s0, s1, [x19]
        PQ      "ldp s off 2", 1
        LD      "ldp d off", ldp d1, d0, [x19, #8]
        PQ      "ldp d off 2", 1
        LD      "ldp q off", ldp q0, q1, [x19, #16]
        PQ      "ldp q off 2", 1
        LDWB    "ldp s pre", ldp s0, s1, [x21, #-8]!
        PQ      "ldp s pre 2", 1
        LDWB    "ldp d post", ldp d0, d1, [x21], #-16
        PQ      "ldp d post 2", 1
        LDWB    "ldp q pre", ldp q0, q1, [x21, #-32]!
        PQ      "ldp q pre 2", 1
        LDWB    "ldp s post", ldp s0, s1, [x21], #4
        LDWB    "ldp d pre", ldp d0, d1, [x21, #-24]!
        LDWB    "ldp q post", ldp q0, q1, [x21], #-32
        LD      "ldnp s", ldnp s0, s1, [x19, #4]
        PQ      "ldnp s 2", 1
        LD      "ldnp d", ldnp d0, d1, [x19, #24]
        PQ      "ldnp d 2", 1
        LD      "ldnp q", ldnp q0, q1, [x19]
        PQ      "ldnp q 2", 1
        // writeback with Rt numbered like Rn (x3 is the base, v3 the data): valid for V registers
        add     x3, x19, #16
        ldr     q3, [x3], #16
        PQ      "ldr q3 x3 post", 3
        sub     x14, x3, x19
        CHECK   "ldr q3 x3 post wb", x14
        ldp     d3, d4, [x3, #-16]!
        PQ      "ldp d3 x3 pre", 3
        PQ      "ldp d3 x3 pre 2", 4
        sub     x14, x3, x19
        CHECK   "ldp d3 x3 pre wb", x14
        add     x4, x20, #8
        str     q4, [x4, #8]!
        sub     x14, x4, x20
        CHECK   "str q4 x4 pre wb", x14
        DUMP    "str q4 x4 pre"
        add     x4, x20, #8
        stp     s4, s3, [x4], #-8
        sub     x14, x4, x20
        CHECK   "stp s4 x4 post wb", x14
        DUMP    "stp s4 x4 post"

        // stores: q1 = the data
        adrp    x23, iset
        add     x23, x23, :lo12:iset
        ldr     q1, [x23]
        ldr     q2, [x23, #16]
        CLEAR
        str     b1, [x20, #1]
        str     h1, [x20, #2]
        str     s1, [x20, #4]
        str     d1, [x20, #8]
        str     q1, [x20, #16]
        DUMP    "str uoff"
        stur    b1, [x20, #33]
        stur    h1, [x20, #35]
        stur    s1, [x20, #37]
        stur    d1, [x20, #41]
        stur    q1, [x20]
        DUMP    "str unsc"
        STWB    "str b pre", str b1, [x21, #-1]!
        STWB    "str h pre", str h1, [x21, #2]!
        STWB    "str s pre", str s1, [x21, #-4]!
        STWB    "str d pre", str d1, [x21, #8]!
        STWB    "str q pre", str q1, [x21, #-32]!
        STWB    "str b post", str b1, [x21], #3
        STWB    "str h post", str h1, [x21], #-2
        STWB    "str s post", str s1, [x21], #4
        STWB    "str d post", str d1, [x21], #-8
        STWB    "str q post", str q1, [x21], #16
        str     b1, [x20, x15, lsl #0]
        str     h1, [x20, x15, lsl #1]
        str     s1, [x20, w15, uxtw #2]
        add     x21, x20, #48
        str     d1, [x21, w17, sxtw #3]
        str     q1, [x21, x16, sxtx]
        DUMP    "str reg"
        str     q1, [x20, x15, lsl #4]
        DUMP    "str q reg"
        stp     s1, s2, [x20, #4]
        stp     d2, d1, [x20, #16]
        stp     q1, q2, [x20, #32]
        DUMP    "stp off"
        STWB    "stp s pre", stp s1, s2, [x21, #-8]!
        STWB    "stp d post", stp d1, d2, [x21], #16
        STWB    "stp q pre", stp q2, q1, [x21, #-32]!
        STWB    "stp s post", stp s2, s1, [x21], #-4
        STWB    "stp d pre", stp d2, d1, [x21, #8]!
        STWB    "stp q post", stp q1, q2, [x21], #-16
        stnp    s1, s2, [x20]
        stnp    d1, d2, [x20, #8]
        stnp    q2, q1, [x20, #32]
        DUMP    "stnp"
        // the stack as a base
        mov     x14, sp
        sub     sp, sp, #64
        stp     q1, q2, [sp, #-32]!
        ldr     q0, [sp, #16]
        ldr     d3, [sp], #96
        PQ      "sp q"
        PQ      "sp d", 3
        mov     x13, sp
        sub     x13, x13, x14
        CHECK   "sp wb", x13
        EXIT0

        .section .rodata
        .balign 16
        // three operand sets of (n, m, old destination); the bytes of each vector all differ
iset:   .quad   0x28b03d5ee40c7c47, 0x0a18dc5ba3198976
        .quad   0xa71f395c61d79f87, 0xdd8a8f48c95e84ab
        .quad   0xcbd19180d610af19, 0x2ddadd980cbf9d5e
        .quad   0x641dcedd32b6e32e, 0x0f5763ea3103cd7a
        .quad   0x12e361b6a85bb2c0, 0x3ed2631a33674420
        .quad   0xf29145ff3d16eb4b, 0xb35f098438b521f3
        .quad   0x7fffffff80000000, 0x00000001fffffffe
        .quad   0x7ffffffe80000001, 0xfffffffffffffff0
        .quad   0xb0ce6af0318d0b5c, 0xfa686910c179133c
        // FP lanes: n, m, old destination
fset:   .quad   0x800000003fc00000, 0x7fc001237f800000
        .quad   0x4050000040000000, 0x7f800456ff800000
        .quad   0x39767f81edd619c3, 0xff0f1da35b502188
        .quad   0x7f7fffff00000001, 0x3dcccccdc0200000
        .quad   0x7f7fffff80000001, 0xffc0abcd40200000
        .quad   0x155a89de5731ae20, 0x22f9826e3cb46127
        .quad   0x0080000000000000, 0x7fa00001bf800000
        .quad   0x3f00000080000000, 0x7f8000007fc00002
        .quad   0x641dcedd32b6e32e, 0x0f5763ea3103cd7a
lit_s:  .word   0x3fc00001
        .balign 8
lit_d:  .quad   0x400921fb54442d18
        .balign 16
lit_q:  .quad   0x0123456789abcdef, 0xfedcba9876543210

        .data
        .balign 16
buf:    .quad   0x8f8e8d8c8b8a8988, 0x0706050403020100
        .quad   0x9796959493929190, 0x1f1e1d1c1b1a1918
        .quad   0xa7a6a5a4a3a2a1a0, 0x2f2e2d2c2b2a2928
        .quad   0xb7b6b5b4b3b2b1b0, 0x3f3e3d3c3b3a3938
wbuf:   .zero   64
