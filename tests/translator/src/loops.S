// loops: backward-branch loops (translator test, written for this project; see docs/translator.md).
// Collatz step counts for 1 to 30, then the GCD of 10 pairs by repeated subtraction, then a summed count.
#include "print.inc"

        .text
        .globl  _start
_start:
        // Collatz: x13 = n (1..30), x14 = value, x15 = steps
        mov     x13, #1
collatz_next:
        mov     x14, x13
        mov     x15, #0
collatz_loop:
        cmp     x14, #1
        b.eq    collatz_done
        tbnz    x14, #0, collatz_odd
        lsr     x14, x14, #1
        b       collatz_step
collatz_odd:
        add     x14, x14, x14, lsl #1
        add     x14, x14, #1
collatz_step:
        add     x15, x15, #1
        b       collatz_loop
collatz_done:
        PRINT_STR "collatz "
        mov     x16, x13
        PRINT_HEX x16
        CHECK "steps", x15
        add     x13, x13, #1
        cmp     x13, #30
        b.ls    collatz_next

        // GCD by subtraction of 10 pairs; x20 counts pairs down
        mov     x20, #10
        MOV64   x21, 1071
        MOV64   x22, 462
gcd_pair:
        mov     x13, x21
        mov     x14, x22
gcd_loop:
        cmp     x13, x14
        b.eq    gcd_done
        b.hi    gcd_a_bigger
        sub     x14, x14, x13
        b       gcd_loop
gcd_a_bigger:
        sub     x13, x13, x14
        b       gcd_loop
gcd_done:
        CHECK "gcd_a", x21
        CHECK "gcd_b", x22
        CHECK "gcd", x13
        // next pair: a = a * 3 + 12, b = b * 2 + 18 (keeps them positive and varied)
        add     x21, x21, x21, lsl #1
        add     x21, x21, #12
        add     x22, x22, x22
        add     x22, x22, #18
        subs    x20, x20, #1
        b.ne    gcd_pair

        // A counting loop with a 32-bit counter that wraps: w23 starts at 0xfffffff0 and counts 40 times
        mov     w23, #0xfffffff0
        mov     x24, #40
        mov     x25, #0
count_loop:
        add     w23, w23, #1
        add     x25, x25, x23
        subs    x24, x24, #1
        b.ne    count_loop
        CHECK "count_w", x23
        CHECK "count_sum", x25

        EXIT0
