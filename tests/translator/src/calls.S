// calls: calls, returns and indirect branches (translator test, written for this project; see docs/translator.md).
// Nested BL/RET with frame records on the stack, a recursive function, BLR through a table of function addresses,
// a BR tail call, RET through a register other than x30, BLR x30, and a jump table (ADR, LDRB, ADD ... LSL #2, BR).
// Prints values only, never an address.
#include "print.inc"

        .text
        .globl  _start
        .type   _start, %function
_start:
        mov     x29, #0

        // Nested calls: outer calls middle calls leaf; each saves a frame record
        mov     x13, #3
        bl      outer
        CHECK   nested, x13

        // Recursion: sum of 1..n and the factorial of 12, each through its own frame
        mov     x0, #100
        bl      sum_to
        mov     x13, x0
        CHECK   sum_to_100, x13
        mov     x0, #12
        bl      fact
        mov     x13, x0
        CHECK   fact_12, x13

        // BLR through a table of function addresses in .data: x13 = op_i(x13) for i = 0..3
        adrp    x19, op_table
        add     x19, x19, :lo12:op_table
        mov     x13, #5
        mov     x20, #0
1:      ldr     x16, [x19, x20, lsl #3]
        mov     x0, x13
        blr     x16
        mov     x13, x0
        CHECK   blr_table, x13
        add     x20, x20, #1
        cmp     x20, #4
        b.ne    1b

        // BR tail call: tail_entry adds 1000, then branches to op_double, which returns to us
        mov     x0, #7
        bl      tail_entry
        mov     x13, x0
        CHECK   tail_call, x13

        // RET through another register: x9 holds the return address
        adr     x9, 2f
        mov     x0, #11
        b       ret_via_x9
2:      mov     x13, x0
        CHECK   ret_x9, x13

        // BLR x30: the target is read before x30 is written
        adr     x30, op_square
        mov     x0, #9
        blr     x30
        mov     x13, x0
        CHECK   blr_x30, x13

        // A jump table: for x20 = 0..5, dispatch on a byte table of offsets in units of 4 bytes
        mov     x20, #0
3:      mov     x0, x20
        bl      classify
        mov     x13, x0
        CHECK   jump_table, x13
        add     x20, x20, #1
        cmp     x20, #6
        b.ne    3b

        // A computed return: RET to an address that is not after a BL
        adr     x30, 4f
        ret
        PRINT_STR "not reached\n"
4:      PRINT_STR "computed return\n"

        EXIT0
        .size   _start, . - _start

// outer, middle, leaf: x13 = ((x13 * 2) + 1) * 3 + 4, each through its own call with a frame record
        .type   outer, %function
outer:
        stp     x29, x30, [sp, #-16]!
        mov     x29, sp
        lsl     x13, x13, #1
        bl      middle
        add     x13, x13, #4
        ldp     x29, x30, [sp], #16
        ret
        .size   outer, . - outer

        .type   middle, %function
middle:
        stp     x29, x30, [sp, #-32]!
        mov     x29, sp
        str     x13, [sp, #16]
        bl      leaf
        ldr     x14, [sp, #16]
        add     x13, x13, x14, lsl #1           // x13 = (x13 + 1) + 2 * x13 = 3 * x13 + 1
        ldp     x29, x30, [sp], #32
        ret
        .size   middle, . - middle

        .type   leaf, %function
leaf:
        add     x13, x13, #1
        ret
        .size   leaf, . - leaf

// sum_to(n) = n + sum_to(n - 1), sum_to(0) = 0
        .type   sum_to, %function
sum_to:
        cbz     x0, 1f
        stp     x29, x30, [sp, #-32]!
        mov     x29, sp
        str     x0, [sp, #16]
        sub     x0, x0, #1
        bl      sum_to
        ldr     x1, [sp, #16]
        add     x0, x0, x1
        ldp     x29, x30, [sp], #32
1:      ret
        .size   sum_to, . - sum_to

// fact(n) = n * fact(n - 1), fact(0) = 1
        .type   fact, %function
fact:
        stp     x29, x30, [sp, #-32]!
        mov     x29, sp
        str     x19, [sp, #16]
        mov     x19, x0
        mov     x0, #1
        cbz     x19, 1f
        sub     x0, x19, #1
        bl      fact
        mul     x0, x0, x19
1:      ldr     x19, [sp, #16]
        ldp     x29, x30, [sp], #32
        ret
        .size   fact, . - fact

        .type   op_double, %function
op_double:
        lsl     x0, x0, #1
        ret
        .size   op_double, . - op_double

        .type   op_square, %function
op_square:
        mul     x0, x0, x0
        ret
        .size   op_square, . - op_square

        .type   op_neg, %function
op_neg:
        neg     x0, x0
        ret
        .size   op_neg, . - op_neg

        .type   op_add7, %function
op_add7:
        add     x0, x0, #7
        ret
        .size   op_add7, . - op_add7

        .type   tail_entry, %function
tail_entry:
        add     x0, x0, #1000
        adrp    x16, op_double
        add     x16, x16, :lo12:op_double
        br      x16
        .size   tail_entry, . - tail_entry

        .type   ret_via_x9, %function
ret_via_x9:
        add     x0, x0, #100
        ret     x9
        .size   ret_via_x9, . - ret_via_x9

// classify(x0): a jump table on x0 (0..5) with byte offsets from .Lcases in units of 4 bytes
        .type   classify, %function
classify:
        adr     x1, .Lcase_offsets
        ldrb    w2, [x1, x0]
        adr     x3, .Lcases
        add     x3, x3, x2, lsl #2
        br      x3
.Lcases:
        mov     x0, #0x10
        ret
        mov     x0, #0x21
        ret
        mov     x0, #0x32
        b       .Lcase_join
        mov     x0, #0x43
.Lcase_join:
        add     x0, x0, #0x100
        ret
        .size   classify, . - classify

        .section .rodata
.Lcase_offsets:
        .byte   0, 2, 4, 7, 6, 2

        .data
        .balign 8
op_table:
        .quad   op_double, op_square, op_neg, op_add7
