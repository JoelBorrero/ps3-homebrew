// arith: add, sub, adc, sbc and their flag-setting forms (translator test, written for this project; see
// docs/translator.md). Immediate, shifted-register and extended-register forms, W and X, on edge values, with the
// NZCV flags after each flag-setting instruction; SP as source and destination; ADR and ADRP.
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

        // Register forms, flag-setting
        adds    x13, x21, x20
        CHECKF  "adds_x_m1_1", x13
        adds    x13, x23, x20
        CHECKF  "adds_x_max_1", x13
        adds    x13, x22, x21
        CHECKF  "adds_x_min_m1", x13
        adds    x13, x22, x22
        CHECKF  "adds_x_min_min", x13
        adds    w13, w24, w20
        CHECKF  "adds_w_max_1", x13
        adds    w13, w26, w20
        CHECKF  "adds_w_ffffffff_1", x13
        adds    w13, w19, w19
        CHECKF  "adds_w_0_0", x13
        adds    w13, w25, w25
        CHECKF  "adds_w_min_min", x13
        subs    x13, x19, x20
        CHECKF  "subs_x_0_1", x13
        subs    x13, x22, x20
        CHECKF  "subs_x_min_1", x13
        subs    x13, x23, x21
        CHECKF  "subs_x_max_m1", x13
        subs    x13, x27, x27
        CHECKF  "subs_x_same", x13
        subs    w13, w25, w20
        CHECKF  "subs_w_min_1", x13
        subs    w13, w19, w26
        CHECKF  "subs_w_0_ffffffff", x13
        subs    w13, w24, w25
        CHECKF  "subs_w_max_min", x13
        cmp     x23, x22
        CHECKF  "cmp_x_max_min", xzr
        cmn     w26, w20
        CHECKF  "cmn_w_ffffffff_1", xzr

        // Immediate forms
        add     x13, x27, #0xfff
        CHECK   "add_x_imm", x13
        add     x13, x27, #1, lsl #12
        CHECK   "add_x_imm_lsl12", x13
        add     w13, w26, #2
        CHECK   "add_w_imm", x13
        adds    x13, x21, #1
        CHECKF  "adds_x_imm", x13
        adds    w13, w26, #1, lsl #12
        CHECKF  "adds_w_imm_lsl12", x13
        adds    w13, w24, #1
        CHECKF  "adds_w_imm_ovf", x13
        sub     x13, x19, #1
        CHECK   "sub_x_imm", x13
        sub     w13, w19, #1
        CHECK   "sub_w_imm", x13
        subs    w13, w24, #0xfff
        CHECKF  "subs_w_imm", x13
        subs    x13, x22, #1, lsl #12
        CHECKF  "subs_x_imm_lsl12", x13
        subs    x13, x19, #0
        CHECKF  "subs_x_imm_0", x13
        cmn     x21, #1
        CHECKF  "cmn_x_imm", xzr

        // Shifted register forms
        add     x13, x27, x21, lsl #4
        CHECK   "add_x_lsl4", x13
        add     x13, x27, x27, lsl #63
        CHECK   "add_x_lsl63", x13
        add     w13, w27, w26, lsr #3
        CHECK   "add_w_lsr3", x13
        add     w13, w27, w27, lsl #31
        CHECK   "add_w_lsl31", x13
        sub     x13, x27, x22, asr #63
        CHECK   "sub_x_asr63", x13
        sub     x13, x27, x27, lsr #0
        CHECK   "sub_x_lsr0", x13
        sub     w13, w27, w25, asr #31
        CHECK   "sub_w_asr31", x13
        sub     w13, w19, w20, lsr #31
        CHECK   "sub_w_lsr31", x13
        adds    x13, x23, x20, lsl #0
        CHECKF  "adds_x_sreg", x13
        adds    w13, w24, w24, lsl #1
        CHECKF  "adds_w_sreg", x13
        subs    x13, x27, x27, lsr #1
        CHECKF  "subs_x_sreg", x13
        subs    w13, w26, w25, asr #4
        CHECKF  "subs_w_sreg", x13
        neg     x13, x22
        CHECK   "neg_x_min", x13
        negs    w13, w25
        CHECKF  "negs_w_min", x13

        // Extended register forms
        add     x13, x27, w21, uxtb #2
        CHECK   "add_x_uxtb2", x13
        add     x13, x27, w21, sxtb
        CHECK   "add_x_sxtb", x13
        add     x13, x27, w21, sxth #4
        CHECK   "add_x_sxth4", x13
        add     x13, x27, w21, uxth #3
        CHECK   "add_x_uxth3", x13
        add     x13, x27, w25, sxtw
        CHECK   "add_x_sxtw", x13
        add     x13, x27, w25, uxtw #1
        CHECK   "add_x_uxtw1", x13
        add     x13, x27, x21, sxtx #3
        CHECK   "add_x_sxtx3", x13
        add     x13, x27, x22, uxtx #4
        CHECK   "add_x_uxtx4", x13
        add     x13, x27, xzr, uxtx
        CHECK   "add_x_xzr", x13
        add     w13, w27, w21, uxth
        CHECK   "add_w_uxth", x13
        add     w13, w27, w25, sxtw #4
        CHECK   "add_w_sxtw4", x13
        sub     x13, x27, w26, sxtw #2
        CHECK   "sub_x_sxtw2", x13
        sub     w13, w27, w25, sxtb
        CHECK   "sub_w_sxtb", x13
        sub     w13, w27, w24, sxth #1
        CHECK   "sub_w_sxth1", x13
        adds    x13, x23, w20, uxtw
        CHECKF  "adds_x_uxtw", x13
        adds    w13, w24, w20, uxtb
        CHECKF  "adds_w_uxtb", x13
        subs    x13, x19, w21, sxth
        CHECKF  "subs_x_sxth", x13
        subs    w13, w26, w26, uxtw #4
        CHECKF  "subs_w_uxtw4", x13

        // Carry forms: C set by cmp x19, x19 and cleared by cmn x19, x19
        cmp     x19, x19
        adc     x13, x27, x20
        CHECK   "adc_x_c1", x13
        cmn     x19, x19
        adc     w13, w26, w20
        CHECK   "adc_w_c0", x13
        cmp     x19, x19
        adc     w13, w26, w20
        CHECK   "adc_w_c1", x13
        cmp     x19, x19
        adcs    x13, x21, x19
        CHECKF  "adcs_x_m1_0_c1", x13
        cmp     x19, x19
        adcs    x13, x23, x19
        CHECKF  "adcs_x_max_0_c1", x13
        cmn     x19, x19
        adcs    x13, x23, x19
        CHECKF  "adcs_x_max_0_c0", x13
        cmp     x19, x19
        adcs    w13, w24, w19
        CHECKF  "adcs_w_max_0_c1", x13
        cmp     x19, x19
        adcs    w13, w26, w26
        CHECKF  "adcs_w_ff_ff_c1", x13
        cmn     x19, x19
        sbc     x13, x19, x20
        CHECK   "sbc_x_c0", x13
        cmp     x19, x19
        sbc     x13, x19, x20
        CHECK   "sbc_x_c1", x13
        cmn     x19, x19
        sbc     w13, w19, w20
        CHECK   "sbc_w_c0", x13
        cmp     x19, x19
        sbcs    w13, w25, w20
        CHECKF  "sbcs_w_min_1_c1", x13
        cmn     x19, x19
        sbcs    w13, w19, w19
        CHECKF  "sbcs_w_0_0_c0", x13
        cmn     x19, x19
        sbcs    x13, x22, x19
        CHECKF  "sbcs_x_min_0_c0", x13
        cmp     x19, x19
        sbcs    x13, x19, x19
        CHECKF  "sbcs_x_0_0_c1", x13
        cmp     x19, x19
        ngcs    x13, x21
        CHECKF  "ngcs_x_m1_c1", x13

        // SP: set it first (qemu's start SP differs from the runtime's), then read and write it
        MOV64   x14, 0x7ffff00010
        mov     sp, x14
        add     x13, sp, #16
        CHECK   "sp_add_imm", x13
        sub     sp, sp, #0x20
        mov     x13, sp
        CHECK   "sp_sub_imm", x13
        and     sp, x27, #0xfffffffffffffff0
        mov     x13, sp
        CHECK   "sp_and_imm", x13
        orr     sp, x20, #0xff0
        mov     x13, sp
        CHECK   "sp_orr_imm", x13
        eor     sp, x27, #0xff00
        mov     x13, sp
        CHECK   "sp_eor_imm", x13
        cmp     sp, #0x10
        CHECKF  "sp_cmp_imm", xzr
        adds    x13, sp, #1
        CHECKF  "sp_adds_imm", x13
        add     x13, sp, x14
        CHECK   "sp_add_ext", x13
        add     x13, sp, w21, uxtw #2
        CHECK   "sp_add_uxtw2", x13
        sub     sp, sp, x20, uxtx #4
        mov     x13, sp
        CHECK   "sp_sub_ext", x13
        cmp     sp, x14
        CHECKF  "sp_cmp_ext", xzr
        subs    x13, sp, w20, uxtb
        CHECKF  "sp_subs_ext", x13
        adds    w13, wsp, #1
        CHECKF  "sp_adds_w", x13
        add     wsp, w21, #5
        mov     x13, sp
        CHECK   "sp_add_w", x13
        sub     wsp, wsp, w20, uxtw
        mov     x13, sp
        CHECK   "sp_sub_w_ext", x13

        // PC-relative: ADR forward and backward, ADRP of a .rodata symbol.
        adr     x13, adr_here
adr_here:
        CHECK   "adr_fwd", x13
        adr     x13, _start
        CHECK   "adr_back", x13
        adrp    x13, print_digits
        CHECK   "adrp", x13

        EXIT0
