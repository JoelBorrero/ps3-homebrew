// branch: conditional branches, compare-and-branch, test-and-branch, conditional select and conditional compare
// (translator test, written for this project; see docs/translator.md). Each line says which way each went:
// t (taken / condition held) or n.
#include "print.inc"

        // b.\cond, printing t or n; PRINT_STR keeps the flags, so these can run one after another
        .macro BCOND cond
        b.\cond .Lbt\@
        PRINT_STR "n"
        b       .Lbe\@
.Lbt\@: PRINT_STR "t"
.Lbe\@:
        .endm

        // All 16 conditions in order eq ne cs cc mi pl vs vc hi ls ge lt gt le al nv
        .macro ALLCOND label
        PRINT_STR "\label "
        BCOND   eq
        BCOND   ne
        BCOND   cs
        BCOND   cc
        BCOND   mi
        BCOND   pl
        BCOND   vs
        BCOND   vc
        BCOND   hi
        BCOND   ls
        BCOND   ge
        BCOND   lt
        BCOND   gt
        BCOND   le
        BCOND   al
        BCOND   nv
        PRINT_NL
        .endm

        // Sets NZCV to \nzcv with a conditional compare whose condition fails (Z is set, NE is false)
        .macro SETFLAGS nzcv
        cmp     x19, x19
        ccmp    x19, #0, #\nzcv, ne
        .endm

        // \insn (a branch to .Ltk\@ given as its last operand) taken or not
        .macro BR label, insn:vararg
        \insn, .Ltk\@
        PRINT_STR "\label n\n"
        b       .Lend\@
.Ltk\@: PRINT_STR "\label t\n"
.Lend\@:
        .endm

        // cmp 1, 0, then \insn (which writes x13 or w13), then print x13
        .macro SEL label, insn:vararg
        cmp     x20, x19
        \insn
        CHECK   "\label", x13
        .endm

        .text
        .globl  _start
_start:
        mov     x19, #0
        mov     x20, #1
        mov     x21, #-1
        MOV64   x22, 0x8000000000000000
        MOV64   x23, 0x7fffffffffffffff
        MOV64   x25, 0x80000000
        MOV64   x27, 0x123456789abcdef0
        MOV64   x28, 0x0000000100000000

        // Every NZCV pattern
        SETFLAGS 0
        ALLCOND "nzcv0000"
        SETFLAGS 1
        ALLCOND "nzcv0001"
        SETFLAGS 2
        ALLCOND "nzcv0010"
        SETFLAGS 3
        ALLCOND "nzcv0011"
        SETFLAGS 4
        ALLCOND "nzcv0100"
        SETFLAGS 5
        ALLCOND "nzcv0101"
        SETFLAGS 6
        ALLCOND "nzcv0110"
        SETFLAGS 7
        ALLCOND "nzcv0111"
        SETFLAGS 8
        ALLCOND "nzcv1000"
        SETFLAGS 9
        ALLCOND "nzcv1001"
        SETFLAGS 10
        ALLCOND "nzcv1010"
        SETFLAGS 11
        ALLCOND "nzcv1011"
        SETFLAGS 12
        ALLCOND "nzcv1100"
        SETFLAGS 13
        ALLCOND "nzcv1101"
        SETFLAGS 14
        ALLCOND "nzcv1110"
        SETFLAGS 15
        ALLCOND "nzcv1111"

        // Flags from real comparisons
        cmp     x20, x19
        ALLCOND "cmp_1_0"
        cmp     x19, x20
        ALLCOND "cmp_0_1"
        cmp     x21, x21
        ALLCOND "cmp_m1_m1"
        cmp     x22, x20
        ALLCOND "cmp_min_1"
        cmp     x23, x21
        ALLCOND "cmp_max_m1"
        cmp     w25, #1
        ALLCOND "cmp_w_min_1"
        cmn     w21, #1
        ALLCOND "cmn_w_m1_1"

        // Compare and branch, W and X (x28 has only bit 32 set)
        BR      "cbz_x_0", cbz x19
        BR      "cbz_x_1", cbz x20
        BR      "cbz_w_hi", cbz w28
        BR      "cbz_x_hi", cbz x28
        BR      "cbnz_x_0", cbnz x19
        BR      "cbnz_x_hi", cbnz x28
        BR      "cbnz_w_hi", cbnz w28
        BR      "cbnz_w_m1", cbnz w21
        BR      "cbz_xzr", cbz xzr

        // Test and branch on bits 0, 31, 32 and 63
        BR      "tbz_0_x27", tbz x27, #0
        BR      "tbnz_0_x20", tbnz x20, #0
        BR      "tbz_31_x25", tbz w25, #31
        BR      "tbnz_31_x27", tbnz w27, #31
        BR      "tbz_32_x28", tbz x28, #32
        BR      "tbnz_32_x27", tbnz x27, #32
        BR      "tbz_63_x22", tbz x22, #63
        BR      "tbnz_63_x22", tbnz x22, #63
        BR      "tbnz_63_x23", tbnz x23, #63

        // Conditional select family, condition true and false, W and X; flags from cmp 1, 0 (NZCV 0010) each time,
        // since CHECK changes them
        SEL     "csel_x_gt_true", csel x13, x27, x21, gt
        SEL     "csel_x_lt_false", csel x13, x27, x21, lt
        SEL     "csel_w_ne_true", csel w13, w27, w21, ne
        SEL     "csel_w_eq_false", csel w13, w27, w21, eq
        SEL     "csinc_x_hi_true", csinc x13, x27, x21, hi
        SEL     "csinc_x_ls_false", csinc x13, x27, x21, ls
        SEL     "csinc_w_ls_false", csinc w13, w27, w21, ls
        SEL     "csinc_w_cs_true", csinc w13, w27, w21, cs
        SEL     "cset_w_ne", cset w13, ne
        SEL     "cinc_x_cs", cinc x13, x23, cs
        SEL     "csinv_x_mi_false", csinv x13, x27, x19, mi
        SEL     "csinv_x_pl_true", csinv x13, x27, x19, pl
        SEL     "csinv_w_vs_false", csinv w13, w27, w19, vs
        SEL     "csinv_w_vc_true", csinv w13, w27, w19, vc
        SEL     "csetm_x_vc", csetm x13, vc
        SEL     "csneg_x_ge_true", csneg x13, x27, x22, ge
        SEL     "csneg_x_le_false", csneg x13, x27, x22, le
        SEL     "csneg_w_al", csneg w13, w27, w25, al
        SEL     "csneg_w_cc_false", csneg w13, w27, w25, cc
        SEL     "csneg_w_nv", csneg w13, w27, w25, nv
        SEL     "cneg_w_cs", cneg w13, w20, cs

        // Conditional compare: the condition holds (compare) or not (flags from the immediate), W and X
        cmp     x19, x19
        ccmp    x27, x27, #0, eq
        CHECKF  "ccmp_x_reg_hold", xzr
        cmp     x19, x19
        ccmp    x27, x21, #13, ne
        CHECKF  "ccmp_x_reg_fail", xzr
        cmp     x19, x19
        ccmp    x22, #1, #0, eq
        CHECKF  "ccmp_x_imm_hold", xzr
        cmp     x20, x19
        ccmp    x22, #31, #6, eq
        CHECKF  "ccmp_x_imm_fail", xzr
        cmp     x19, x19
        ccmp    w25, w20, #0, ls
        CHECKF  "ccmp_w_reg_hold", xzr
        cmp     x19, x19
        ccmp    w25, w20, #10, hi
        CHECKF  "ccmp_w_reg_fail", xzr
        cmp     x19, x19
        ccmp    w19, #5, #0, ge
        CHECKF  "ccmp_w_imm_hold", xzr
        cmp     x19, x19
        ccmp    w19, #5, #9, lt
        CHECKF  "ccmp_w_imm_fail", xzr
        cmp     x19, x19
        ccmn    x23, x20, #0, eq
        CHECKF  "ccmn_x_reg_hold", xzr
        cmp     x19, x19
        ccmn    x23, x20, #2, ne
        CHECKF  "ccmn_x_reg_fail", xzr
        cmp     x19, x19
        ccmn    x21, #1, #0, al
        CHECKF  "ccmn_x_imm_hold", xzr
        cmp     x19, x19
        ccmn    x21, #1, #15, nv
        CHECKF  "ccmn_x_imm_nv", xzr
        cmp     x20, x19
        ccmn    x21, #1, #4, mi
        CHECKF  "ccmn_x_imm_fail", xzr
        cmp     x19, x19
        ccmn    w25, w25, #0, cs
        CHECKF  "ccmn_w_reg_hold", xzr
        cmp     x19, x19
        ccmn    w25, w25, #8, cc
        CHECKF  "ccmn_w_reg_fail", xzr
        cmp     x19, x19
        ccmn    w21, #31, #0, pl
        CHECKF  "ccmn_w_imm_hold", xzr
        cmp     x19, x19
        ccmn    w21, #31, #3, mi
        CHECKF  "ccmn_w_imm_fail", xzr

        // Unconditional branches forward and backward, and hints as no-ops
        mov     x13, #0
        b       fwd
back:
        add     x13, x13, #0x10
        b       done
fwd:
        add     x13, x13, #1
        nop
        yield
        b       back
done:
        CHECK   "b_fwd_back", x13

        EXIT0
