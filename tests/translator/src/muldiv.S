// muldiv: multiplies and divides (translator test, written for this project; see docs/translator.md).
// W and X, signed and unsigned, high halves, divide by zero and the most negative value divided by -1.
#include "print.inc"

        .text
        .globl  _start
_start:
        mov     x19, #0
        mov     x20, #1
        mov     x21, #-1
        MOV64   x22, 0x8000000000000000
        MOV64   x23, 0x7fffffffffffffff
        MOV64   x24, 0x7fffffff
        MOV64   x25, 0x80000000
        MOV64   x26, 0xffffffff
        MOV64   x27, 0x123456789abcdef0
        MOV64   x28, 0xf0e1d2c3b4a59687
        mov     x17, #7
        mov     x18, #-7

        // Multiply-add and multiply-subtract
        madd    x13, x27, x28, x20
        CHECK   "madd_x", x13
        madd    x13, x22, x21, x19
        CHECK   "madd_x_min_m1", x13
        madd    w13, w27, w28, w26
        CHECK   "madd_w", x13
        madd    w13, w26, w26, w19
        CHECK   "madd_w_ff_ff", x13
        msub    x13, x27, x28, x19
        CHECK   "msub_x", x13
        msub    x13, x23, x23, x20
        CHECK   "msub_x_max", x13
        msub    w13, w27, w28, w24
        CHECK   "msub_w", x13
        mul     x13, x23, x17
        CHECK   "mul_x", x13
        mul     w13, w24, w18
        CHECK   "mul_w", x13
        mneg    x13, x27, x18
        CHECK   "mneg_x", x13

        // Long multiplies
        smaddl  x13, w28, w27, x20
        CHECK   "smaddl", x13
        smaddl  x13, w25, w25, x19
        CHECK   "smaddl_min_min", x13
        smsubl  x13, w28, w18, x27
        CHECK   "smsubl", x13
        smull   x13, w26, w26
        CHECK   "smull_m1_m1", x13
        umaddl  x13, w28, w27, x20
        CHECK   "umaddl", x13
        umaddl  x13, w26, w26, x26
        CHECK   "umaddl_ff_ff", x13
        umsubl  x13, w28, w18, x27
        CHECK   "umsubl", x13
        umull   x13, w25, w25
        CHECK   "umull_min_min", x13

        // High halves
        smulh   x13, x27, x28
        CHECK   "smulh", x13
        smulh   x13, x22, x22
        CHECK   "smulh_min_min", x13
        smulh   x13, x21, x21
        CHECK   "smulh_m1_m1", x13
        smulh   x13, x22, x23
        CHECK   "smulh_min_max", x13
        smulh   x13, x18, x27
        CHECK   "smulh_m7", x13
        umulh   x13, x27, x28
        CHECK   "umulh", x13
        umulh   x13, x21, x21
        CHECK   "umulh_m1_m1", x13
        umulh   x13, x22, x17
        CHECK   "umulh_min_7", x13

        // Divides: rounding toward zero, by zero, the most negative value by -1
        udiv    x13, x27, x17
        CHECK   "udiv_x", x13
        udiv    x13, x21, x17
        CHECK   "udiv_x_m1", x13
        udiv    x13, x27, x19
        CHECK   "udiv_x_by0", x13
        udiv    w13, w28, w17
        CHECK   "udiv_w", x13
        udiv    w13, w26, w19
        CHECK   "udiv_w_by0", x13
        udiv    w13, w27, w21
        CHECK   "udiv_w_by_ffffffff", x13
        sdiv    x13, x27, x18
        CHECK   "sdiv_x_pos_neg", x13
        sdiv    x13, x28, x17
        CHECK   "sdiv_x_neg_pos", x13
        sdiv    x13, x28, x18
        CHECK   "sdiv_x_neg_neg", x13
        sdiv    x13, x22, x21
        CHECK   "sdiv_x_min_m1", x13
        sdiv    x13, x22, x19
        CHECK   "sdiv_x_by0", x13
        sdiv    x13, x22, x22
        CHECK   "sdiv_x_min_min", x13
        sdiv    x13, x23, x22
        CHECK   "sdiv_x_max_min", x13
        sdiv    w13, w28, w17
        CHECK   "sdiv_w_neg_pos", x13
        sdiv    w13, w27, w18
        CHECK   "sdiv_w_neg_neg", x13
        sdiv    w13, w25, w21
        CHECK   "sdiv_w_min_m1", x13
        sdiv    w13, w25, w19
        CHECK   "sdiv_w_by0", x13
        sdiv    w13, w24, w18
        CHECK   "sdiv_w_max_m7", x13
        // the upper halves of W operands are ignored
        MOV64   x14, 0xffffffff00000007
        sdiv    w13, w18, w14
        CHECK   "sdiv_w_hi_ignored", x13

        EXIT0
