// logic: logical, move-wide, bitfield, extract, shift and bit-count instructions (translator test, written for this
// project; see docs/translator.md). W and X forms; the shift and rotate amounts include 0 and the width.
#include "print.inc"

        // Variable shifts of x27 (and x22, negative, for ASRV) by \amt, W and X
        .macro VSHIFT amt
        mov     x16, #\amt
        lslv    x13, x27, x16
        CHECK   "lslv_x_\amt", x13
        lsrv    x13, x27, x16
        CHECK   "lsrv_x_\amt", x13
        asrv    x13, x22, x16
        CHECK   "asrv_x_\amt", x13
        rorv    x13, x27, x16
        CHECK   "rorv_x_\amt", x13
        lslv    w13, w27, w16
        CHECK   "lslv_w_\amt", x13
        lsrv    w13, w27, w16
        CHECK   "lsrv_w_\amt", x13
        asrv    w13, w25, w16
        CHECK   "asrv_w_\amt", x13
        rorv    w13, w27, w16
        CHECK   "rorv_w_\amt", x13
        .endm

        // CLZ, CLS, RBIT and the REVs of register number \r, W and X
        .macro BITS r
        clz     x13, x\r
        CHECK   "clz_x_x\r", x13
        clz     w13, w\r
        CHECK   "clz_w_x\r", x13
        cls     x13, x\r
        CHECK   "cls_x_x\r", x13
        cls     w13, w\r
        CHECK   "cls_w_x\r", x13
        rbit    x13, x\r
        CHECK   "rbit_x_x\r", x13
        rbit    w13, w\r
        CHECK   "rbit_w_x\r", x13
        rev     x13, x\r
        CHECK   "rev_x_x\r", x13
        rev     w13, w\r
        CHECK   "rev_w_x\r", x13
        rev16   x13, x\r
        CHECK   "rev16_x_x\r", x13
        rev16   w13, w\r
        CHECK   "rev16_w_x\r", x13
        rev32   x13, x\r
        CHECK   "rev32_x_x\r", x13
        .endm

        .text
        .globl  _start
_start:
        mov     x19, #0
        mov     x20, #1
        mov     x21, #-1
        MOV64   x22, 0x8000000000000000
        MOV64   x24, 0x7fffffff
        MOV64   x25, 0x80000000
        MOV64   x27, 0x123456789abcdef0
        MOV64   x28, 0xf0e1d2c3b4a59687

        // Logical immediates: bitmask patterns with element sizes 2 to 64, rotated, W and X
        eor     x13, x27, #0x5555555555555555
        CHECK   "eor_x_e2", x13
        and     x13, x28, #0x3333333333333333
        CHECK   "and_x_e4", x13
        orr     x13, x27, #0x0f0f0f0f0f0f0f0f
        CHECK   "orr_x_e8", x13
        and     x13, x28, #0xc3c3c3c3c3c3c3c3
        CHECK   "and_x_e8_rot", x13
        eor     x13, x27, #0x00ff00ff00ff00ff
        CHECK   "eor_x_e16", x13
        and     x13, x21, #0xfffe0000fffe0000
        CHECK   "and_x_e32_rot", x13
        orr     x13, x19, #0x0000ffff0000ffff
        CHECK   "orr_x_e32", x13
        eor     x13, x27, #0x00000000ffffffff
        CHECK   "eor_x_e64", x13
        and     x13, x28, #0xfffffffffffffff0
        CHECK   "and_x_e64_hi", x13
        orr     x13, x19, #0x8000000000000001
        CHECK   "orr_x_e64_rot", x13
        eor     x13, x28, #0x7ffffffffffffffe
        CHECK   "eor_x_e64_mid", x13
        and     w13, w28, #0x55555555
        CHECK   "and_w_e2", x13
        orr     w13, w27, #0x0f0f0f0f
        CHECK   "orr_w_e8", x13
        eor     w13, w28, #0x00ff00ff
        CHECK   "eor_w_e16", x13
        and     w13, w21, #0x7ffffffe
        CHECK   "and_w_e32_mid", x13
        orr     w13, w19, #0x80000001
        CHECK   "orr_w_e32_rot", x13
        eor     w13, w27, #0xffff0000
        CHECK   "eor_w_e32_hi", x13
        orr     w13, w28, #0x3c3c3c3c
        CHECK   "orr_w_e8_rot", x13
        ands    x13, x28, #0x8000000000000000
        CHECKF  "ands_x_imm_neg", x13
        ands    x13, x27, #0xf
        CHECKF  "ands_x_imm_zero", x13
        ands    w13, w28, #0x80000000
        CHECKF  "ands_w_imm_neg", x13
        ands    w13, w27, #0x0000ff00
        CHECKF  "ands_w_imm", x13
        tst     x22, #0x1
        CHECKF  "tst_x_imm", xzr
        mov     x13, #0x00ff00ff00ff00ff
        CHECK   "mov_x_bitmask", x13
        mov     w13, #0xf0f0f0f0
        CHECK   "mov_w_bitmask", x13

        // Shifted-register logic: all four shift types, ROR #0, the inverted forms
        and     x13, x27, x28, lsl #4
        CHECK   "and_x_lsl4", x13
        and     x13, x27, x21, ror #0
        CHECK   "and_x_ror0", x13
        and     w13, w28, w27, lsr #8
        CHECK   "and_w_lsr8", x13
        orr     x13, x27, x22, asr #8
        CHECK   "orr_x_asr8", x13
        orr     x13, x19, x27, ror #1
        CHECK   "orr_x_ror1", x13
        orr     w13, w19, w27, ror #31
        CHECK   "orr_w_ror31", x13
        orr     w13, w19, w25, asr #31
        CHECK   "orr_w_asr31", x13
        eor     x13, x27, x28, ror #63
        CHECK   "eor_x_ror63", x13
        eor     w13, w27, w28, lsl #31
        CHECK   "eor_w_lsl31", x13
        ands    x13, x27, x28, lsr #63
        CHECKF  "ands_x_lsr63", x13
        ands    w13, w28, w28, asr #3
        CHECKF  "ands_w_asr3", x13
        bic     x13, x27, x28, lsl #8
        CHECK   "bic_x_lsl8", x13
        bic     w13, w21, w27, ror #4
        CHECK   "bic_w_ror4", x13
        bics    x13, x28, x28
        CHECKF  "bics_x_zero", x13
        bics    w13, w28, w27, asr #2
        CHECKF  "bics_w_asr2", x13
        orn     x13, x19, x27, asr #0
        CHECK   "orn_x", x13
        orn     w13, w20, w27, lsr #16
        CHECK   "orn_w_lsr16", x13
        eon     x13, x27, x28, ror #32
        CHECK   "eon_x_ror32", x13
        eon     w13, w27, w28, lsl #1
        CHECK   "eon_w_lsl1", x13
        mvn     w13, w27
        CHECK   "mvn_w", x13
        tst     w25, w25
        CHECKF  "tst_w", xzr

        // Move wide
        mov     x13, x21
        movz    x13, #0xbeef, lsl #48
        CHECK   "movz_x_48", x13
        movz    w13, #0xffff, lsl #16
        CHECK   "movz_w_16", x13
        movn    x13, #0x1234, lsl #16
        CHECK   "movn_x_16", x13
        movn    x13, #0x0, lsl #32
        CHECK   "movn_x_32", x13
        movn    w13, #0x0, lsl #16
        CHECK   "movn_w_16", x13
        movn    w13, #0x8
        CHECK   "movn_w_0", x13
        mov     x13, x21
        movk    x13, #0x1234, lsl #32
        CHECK   "movk_x_32", x13
        mov     x13, x21
        movk    w13, #0x1234, lsl #16
        CHECK   "movk_w_16", x13
        movk    w13, #0xabcd
        CHECK   "movk_w_0", x13

        // Bitfield moves and their aliases
        lsl     x13, x27, #4
        CHECK   "lsl_x_4", x13
        lsl     x13, x27, #63
        CHECK   "lsl_x_63", x13
        lsr     x13, x28, #60
        CHECK   "lsr_x_60", x13
        asr     x13, x28, #36
        CHECK   "asr_x_36", x13
        asr     x13, x22, #63
        CHECK   "asr_x_63", x13
        lsl     w13, w27, #31
        CHECK   "lsl_w_31", x13
        lsr     w13, w28, #1
        CHECK   "lsr_w_1", x13
        asr     w13, w25, #31
        CHECK   "asr_w_31", x13
        asr     w13, w28, #4
        CHECK   "asr_w_4", x13
        sxtb    x13, w28
        CHECK   "sxtb_x", x13
        sxth    x13, w28
        CHECK   "sxth_x", x13
        sxtw    x13, w28
        CHECK   "sxtw_x", x13
        sxtb    w13, w27
        CHECK   "sxtb_w", x13
        sxth    w13, w28
        CHECK   "sxth_w", x13
        uxtb    w13, w28
        CHECK   "uxtb_w", x13
        uxth    w13, w28
        CHECK   "uxth_w", x13
        sbfx    x13, x28, #4, #12
        CHECK   "sbfx_x", x13
        sbfx    w13, w27, #28, #4
        CHECK   "sbfx_w", x13
        ubfx    x13, x28, #60, #4
        CHECK   "ubfx_x", x13
        ubfx    w13, w28, #4, #8
        CHECK   "ubfx_w", x13
        sbfiz   x13, x28, #8, #4
        CHECK   "sbfiz_x", x13
        ubfiz   w13, w28, #24, #8
        CHECK   "ubfiz_w", x13
        mov     x13, x21
        bfi     x13, x27, #60, #4
        CHECK   "bfi_x_60", x13
        mov     x13, x19
        bfi     x13, x28, #8, #16
        CHECK   "bfi_x_8", x13
        mov     x13, x21
        bfi     w13, w27, #28, #4
        CHECK   "bfi_w", x13
        mov     x13, x19
        bfxil   x13, x28, #4, #12
        CHECK   "bfxil_x", x13
        mov     x13, x21
        bfxil   w13, w27, #4, #12
        CHECK   "bfxil_w", x13
        mov     x13, x27
        bfm     x13, x28, #0, #63
        CHECK   "bfm_x_all", x13
        mov     x13, x27
        bfm     w13, w28, #0, #31
        CHECK   "bfm_w_all", x13
        sbfm    x13, x28, #0, #63
        CHECK   "sbfm_x_all", x13
        ubfm    x13, x28, #0, #63
        CHECK   "ubfm_x_all", x13
        sbfm    w13, w28, #31, #30
        CHECK   "sbfm_w_wrap", x13

        // Extract and rotate immediate, including lsb 0
        extr    x13, x27, x28, #0
        CHECK   "extr_x_0", x13
        extr    x13, x27, x28, #4
        CHECK   "extr_x_4", x13
        extr    x13, x27, x28, #63
        CHECK   "extr_x_63", x13
        ror     x13, x27, #0
        CHECK   "ror_x_0", x13
        ror     x13, x27, #12
        CHECK   "ror_x_12", x13
        extr    w13, w27, w28, #0
        CHECK   "extr_w_0", x13
        extr    w13, w27, w28, #31
        CHECK   "extr_w_31", x13
        ror     w13, w28, #8
        CHECK   "ror_w_8", x13

        // Variable shifts by 0, 1, 31, 32, 63, 64 (taken modulo the width)
        VSHIFT  0
        VSHIFT  1
        VSHIFT  31
        VSHIFT  32
        VSHIFT  63
        VSHIFT  64

        // Bit counts and reversals of 0, -1, 1, INT64_MIN and two patterns
        BITS    19
        BITS    21
        BITS    20
        BITS    22
        BITS    27
        BITS    28
        BITS    25

        EXIT0
