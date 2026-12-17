// memory: loads and stores of every size and addressing form (translator test, written for this project; see
// docs/translator.md). Reads a .data buffer whose bytes have the top bit set or clear, so sign and zero extension
// show; writes a second buffer and the stack, then reads them back with other sizes, which shows the little-endian
// layout on a big-endian host. Prints values and offsets from the buffers or the start SP, never an address.
#include "print.inc"

        // \insn loads x13 (or w13); print x13
        .macro LD label, insn:vararg
        \insn
        CHECK   "\label", x13
        .endm

        // x21 = buf + 32; \insn loads x13 with writeback of x21; print x13 and x21 - buf
        .macro LDWB label, insn:vararg
        add     x21, x19, #32
        \insn
        CHECK   "\label", x13
        sub     x14, x21, x19
        CHECK   "\label wb", x14
        .endm

        // x21 = wbuf + 32; \insn stores x15 (or w15) with writeback of x21; print x21 - wbuf
        .macro STWB label, insn:vararg
        add     x21, x20, #32
        \insn
        sub     x14, x21, x20
        CHECK   "\label wb", x14
        .endm

        // Zero the 64 bytes of wbuf
        .macro CLEAR
        stp     xzr, xzr, [x20]
        stp     xzr, xzr, [x20, #16]
        stp     xzr, xzr, [x20, #32]
        stp     xzr, xzr, [x20, #48]
        .endm

        // Print the 64 bytes of wbuf as 8 little-endian doublewords
        .macro DUMP label
        ldr     x14, [x20]
        CHECK   "\label 0", x14
        ldr     x14, [x20, #8]
        CHECK   "\label 1", x14
        ldr     x14, [x20, #16]
        CHECK   "\label 2", x14
        ldr     x14, [x20, #24]
        CHECK   "\label 3", x14
        ldr     x14, [x20, #32]
        CHECK   "\label 4", x14
        ldr     x14, [x20, #40]
        CHECK   "\label 5", x14
        ldr     x14, [x20, #48]
        CHECK   "\label 6", x14
        ldr     x14, [x20, #56]
        CHECK   "\label 7", x14
        .endm

        .data
        .balign 16
buf:    .quad   0x8182838485868788, 0xf1f2f3f4f5f6f7f8, 0x0102030405060708, 0x7f7e7d7c7b7a7978
        .quad   0x90a0b0c0d0e0f000, 0x1121314151617181, 0xfedcba9876543210, 0x0f1e2d3c4b5a6978
wbuf:   .space  64

        .section .rodata
        .balign 8
lit_q:  .quad   0x8badf00dcafe1234
lit_w:  .word   0x9abcdef0
        .word   0

        .text
        .globl  _start
        .type   _start, %function
_start:
        adrp    x19, buf
        add     x19, x19, :lo12:buf
        adrp    x20, wbuf
        add     x20, x20, :lo12:wbuf
        mov     x26, sp                         // the start SP; only differences from it are printed
        mov     x22, #2
        MOV64   x23, 0xffffffff00000010         // w23 = 16, upper bits ignored by UXTW/SXTW
        mov     x24, #-2                        // w24 = -2 for SXTW
        mov     x25, #-8
        mov     x28, #3                         // an odd index for unaligned accesses

        // Unsigned offset (uoff)
        LD      ldr_x_uoff, ldr x13, [x19, #8]
        LD      ldr_w_uoff, ldr w13, [x19, #4]
        LD      ldrb_uoff, ldrb w13, [x19, #1]
        LD      ldrh_uoff, ldrh w13, [x19, #2]
        LD      ldrsb_w_uoff, ldrsb w13, [x19]
        LD      ldrsb_x_uoff, ldrsb x13, [x19]
        LD      ldrsb_x_uoff_pos, ldrsb x13, [x19, #16]
        LD      ldrsh_w_uoff, ldrsh w13, [x19, #2]
        LD      ldrsh_x_uoff, ldrsh x13, [x19, #2]
        LD      ldrsh_w_uoff_pos, ldrsh w13, [x19, #24]
        LD      ldrsw_uoff, ldrsw x13, [x19, #4]
        LD      ldrsw_uoff_pos, ldrsw x13, [x19, #16]
        LD      ldr_x_uoff_max, ldr x13, [x19, #56]

        // Unscaled (LDUR family), unaligned and negative offsets
        add     x21, x19, #32
        LD      ldur_x, ldur x13, [x19, #3]
        LD      ldur_x_neg, ldur x13, [x21, #-5]
        LD      ldur_w, ldur w13, [x21, #-1]
        LD      ldurb, ldurb w13, [x21, #-32]
        LD      ldurh, ldurh w13, [x19, #61]
        LD      ldursb_w, ldursb w13, [x21, #-25]
        LD      ldursb_x, ldursb x13, [x19, #9]
        LD      ldursh_w, ldursh w13, [x19, #1]
        LD      ldursh_x, ldursh x13, [x21, #-31]
        LD      ldursw, ldursw x13, [x19, #3]

        // Pre-index and post-index loads: the value and the base after writeback
        LDWB    ldr_x_pre, ldr x13, [x21, #8]!
        LDWB    ldr_x_pre_neg, ldr x13, [x21, #-24]!
        LDWB    ldr_x_post, ldr x13, [x21], #-16
        LDWB    ldr_w_pre, ldr w13, [x21, #-3]!
        LDWB    ldr_w_post, ldr w13, [x21], #5
        LDWB    ldrb_pre, ldrb w13, [x21, #-32]!
        LDWB    ldrb_post, ldrb w13, [x21], #255
        LDWB    ldrh_pre, ldrh w13, [x21, #7]!
        LDWB    ldrh_post, ldrh w13, [x21], #-256
        LDWB    ldrsb_w_pre, ldrsb w13, [x21, #-31]!
        LDWB    ldrsb_w_post, ldrsb w13, [x21], #1
        LDWB    ldrsb_x_pre, ldrsb x13, [x21, #1]!
        LDWB    ldrsb_x_post, ldrsb x13, [x21], #2
        LDWB    ldrsh_w_pre, ldrsh w13, [x21, #-2]!
        LDWB    ldrsh_w_post, ldrsh w13, [x21], #2
        LDWB    ldrsh_x_pre, ldrsh x13, [x21, #-26]!
        LDWB    ldrsh_x_post, ldrsh x13, [x21], #-2
        LDWB    ldrsw_pre, ldrsw x13, [x21, #-28]!
        LDWB    ldrsw_post, ldrsw x13, [x21], #4

        // Register offset: each extend, with and without scaling
        add     x21, x19, #32
        LD      ldr_x_reg_lsl, ldr x13, [x19, x28]
        LD      ldr_x_reg_lsl_s, ldr x13, [x19, x22, lsl #3]
        LD      ldr_x_reg_uxtw, ldr x13, [x19, w23, uxtw]
        LD      ldr_x_reg_uxtw_s, ldr x13, [x19, w22, uxtw #3]
        LD      ldr_x_reg_sxtw, ldr x13, [x21, w24, sxtw]
        LD      ldr_x_reg_sxtw_s, ldr x13, [x21, w24, sxtw #3]
        LD      ldr_x_reg_sxtx, ldr x13, [x21, x25, sxtx]
        LD      ldr_x_reg_sxtx_s, ldr x13, [x21, x24, sxtx #3]
        LD      ldr_w_reg_lsl, ldr w13, [x19, x28]
        LD      ldr_w_reg_lsl_s, ldr w13, [x19, x22, lsl #2]
        LD      ldr_w_reg_uxtw, ldr w13, [x19, w23, uxtw]
        LD      ldr_w_reg_uxtw_s, ldr w13, [x19, w22, uxtw #2]
        LD      ldr_w_reg_sxtw, ldr w13, [x21, w24, sxtw]
        LD      ldr_w_reg_sxtw_s, ldr w13, [x21, w24, sxtw #2]
        LD      ldr_w_reg_sxtx, ldr w13, [x21, x25, sxtx]
        LD      ldr_w_reg_sxtx_s, ldr w13, [x21, x24, sxtx #2]
        LD      ldrb_reg, ldrb w13, [x19, x28]
        LD      ldrb_reg_lsl0, ldrb w13, [x19, x28, lsl #0]
        LD      ldrb_reg_sxtw, ldrb w13, [x21, w24, sxtw]
        LD      ldrh_reg_s, ldrh w13, [x19, x22, lsl #1]
        LD      ldrh_reg_uxtw, ldrh w13, [x19, w28, uxtw]
        LD      ldrsb_w_reg, ldrsb w13, [x21, x25]
        LD      ldrsb_x_reg, ldrsb x13, [x19, w23, uxtw]
        LD      ldrsh_w_reg, ldrsh w13, [x21, w24, sxtw #1]
        LD      ldrsh_x_reg, ldrsh x13, [x19, x28]
        LD      ldrsw_reg, ldrsw x13, [x19, x22, lsl #2]
        LD      ldrsw_reg_sxtx, ldrsw x13, [x21, x25, sxtx]
        mov     x14, #-1
        LD      ldr_x_reg_wrap, ldr x13, [x21, x14]

        // Literal (from .rodata)
        LD      ldr_x_lit, ldr x13, lit_q
        LD      ldr_w_lit, ldr w13, lit_w
        LD      ldrsw_lit, ldrsw x13, lit_w

        // Register 31 as Rt: a load to XZR is dropped; Rt == Rn without writeback
        mov     x13, #5
        ldr     xzr, [x19]
        CHECK   ldr_xzr, x13
        add     x13, x19, #16
        ldr     x13, [x13]
        CHECK   ldr_rt_eq_rn, x13

        // Stores, then the buffer read back as doublewords
        MOV64   x15, 0xf0e1d2c3b4a59687
        MOV64   x16, 0x1122334455667788
        CLEAR
        str     x15, [x20]
        str     w16, [x20, #8]
        strb    w15, [x20, #12]
        strh    w16, [x20, #14]
        str     x16, [x20, #56]
        stur    x15, [x20, #17]
        stur    w16, [x20, #27]
        sturb   w16, [x20, #31]
        sturh   w15, [x20, #33]
        add     x21, x20, #48
        stur    x16, [x21, #-13]
        stur    wzr, [x21, #-13]
        DUMP    st_uoff_unsc
        // Byte, halfword and word views of a stored doubleword
        ldrb    w14, [x20]
        CHECK   view_b0, x14
        ldrb    w14, [x20, #7]
        CHECK   view_b7, x14
        ldrh    w14, [x20, #2]
        CHECK   view_h1, x14
        ldr     w14, [x20, #4]
        CHECK   view_w1, x14
        ldrsh   x14, [x20, #6]
        CHECK   view_sh3, x14

        CLEAR
        STWB    str_x_pre, str x15, [x21, #-32]!
        STWB    str_x_post, str x16, [x21], #8
        STWB    str_w_pre, str w16, [x21, #-20]!
        STWB    str_w_post, str w15, [x21], #-4
        STWB    strb_pre, strb w15, [x21, #-27]!
        STWB    strb_post, strb w16, [x21], #3
        STWB    strh_pre, strh w15, [x21, #13]!
        STWB    strh_post, strh w16, [x21], #-1
        DUMP    st_wb

        CLEAR
        add     x21, x20, #32
        str     x15, [x20, x28]
        str     x16, [x20, x22, lsl #3]
        str     w16, [x21, w24, sxtw #2]
        str     w15, [x20, w23, uxtw]
        strb    w16, [x21, x25]
        strb    w15, [x20, x22, lsl #0]
        strh    w15, [x21, w24, sxtw #1]
        strh    w16, [x20, w23, uxtw #1]
        str     xzr, [x20, #24]
        str     x15, [x21, x24, sxtx #3]
        DUMP    st_reg

        // Pairs on the stack, with SP as the base
        stp     xzr, xzr, [sp, #-16]!
        stp     x15, x16, [sp, #-16]!
        mov     x17, sp
        sub     x17, x26, x17
        CHECK   stp_x_pre_sp, x17
        ldp     x13, x14, [sp, #16]
        CHECK   ldp_x_off_a, x13
        CHECK   ldp_x_off_b, x14
        ldp     x13, x14, [sp], #16
        CHECK   ldp_x_post_a, x13
        CHECK   ldp_x_post_b, x14
        mov     x17, sp
        sub     x17, x26, x17
        CHECK   ldp_x_post_sp, x17
        stp     w16, w15, [sp, #-8]!
        ldr     x13, [sp]
        CHECK   stp_w_pre, x13
        ldp     w13, w14, [sp]
        CHECK   ldp_w_off_a, x13
        CHECK   ldp_w_off_b, x14
        ldpsw   x13, x14, [sp]
        CHECK   ldpsw_off_a, x13
        CHECK   ldpsw_off_b, x14
        ldp     w13, w14, [sp], #8
        CHECK   ldp_w_post_a, x13
        CHECK   ldp_w_post_b, x14
        stp     x16, x15, [sp, #-32]
        stp     w15, w16, [sp, #-40]
        ldp     x13, x14, [sp, #-32]!
        CHECK   ldp_x_pre_a, x13
        CHECK   ldp_x_pre_b, x14
        ldp     w13, w14, [sp, #-8]!
        CHECK   ldp_w_pre_a, x13
        CHECK   ldp_w_pre_b, x14
        ldpsw   x13, x14, [sp], #8
        CHECK   ldpsw_post_a, x13
        CHECK   ldpsw_post_b, x14
        sub     sp, sp, #8
        ldpsw   x13, x14, [sp, #4]!
        CHECK   ldpsw_pre_a, x13
        CHECK   ldpsw_pre_b, x14
        mov     x17, sp
        sub     x17, x26, x17
        CHECK   ldpsw_pre_sp, x17
        add     sp, sp, #4
        stp     x15, x16, [sp, #-16]
        stp     x16, x15, [sp], #-16
        ldp     x13, x14, [sp, #16]
        CHECK   stp_x_post_a, x13
        CHECK   stp_x_post_b, x14
        stp     w15, w16, [sp], #16
        ldr     x13, [sp, #-16]
        CHECK   stp_w_post, x13
        stp     w16, w15, [sp, #-8]
        ldr     x13, [sp, #-8]
        CHECK   stp_w_off, x13
        str     xzr, [sp, #-16]!
        ldr     x13, [sp], #16
        CHECK   str_xzr_pre_sp, x13
        mov     x17, sp
        sub     x17, x26, x17
        CHECK   sp_back, x17
        // A pair at an unaligned address; LDP whose first register is its base; a pair into XZR
        add     x21, x19, #1
        ldp     x13, x14, [x21]
        CHECK   ldp_unaligned_a, x13
        CHECK   ldp_unaligned_b, x14
        add     x21, x19, #16
        ldp     x21, x13, [x21]
        CHECK   ldp_rt_eq_rn_a, x21
        CHECK   ldp_rt_eq_rn_b, x13
        mov     x14, #7
        ldp     xzr, x13, [x19, #8]
        CHECK   ldp_xzr, x13

        // Load-acquire and store-release, as plain accesses
        CLEAR
        stlr    x15, [x20]
        add     x21, x20, #8
        stlr    w16, [x21]
        add     x21, x20, #12
        stlrh   w15, [x21]
        add     x21, x20, #14
        stlrb   w16, [x21]
        DUMP    stlr
        ldar    x13, [x20]
        CHECK   ldar_x, x13
        add     x21, x20, #8
        ldar    w13, [x21]
        CHECK   ldar_w, x13
        add     x21, x20, #12
        ldarh   w13, [x21]
        CHECK   ldarh, x13
        add     x21, x20, #14
        ldarb   w13, [x21]
        CHECK   ldarb, x13
        str     x15, [sp, #-16]!
        ldar    x13, [sp]
        add     sp, sp, #16
        CHECK   ldar_sp, x13

        // Prefetches do nothing, even at an address outside memory
        mov     x27, #0x10
        prfm    pldl1keep, [x19, #64]
        prfm    pstl2strm, [x19, x22, lsl #3]
        prfm    pldl3keep, [x27, w24, sxtw]
        prfm    plil1keep, lit_q
        prfum   pldl1keep, [x27, #-3]
        prfm    pldl1keep, [x27]
        PRINT_STR "prfm done\n"

        EXIT0
        .size   _start, . - _start
