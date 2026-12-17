// print.inc: print macros for the translator's ARM64 test programs (see docs/translator.md).
// Written for this project. They use only integer instructions and SVC #0 (no loads, stores or stack), so a
// program built from them runs both under qemu-aarch64 and translated.
//
// Scratch registers: x0, x1, x2, x8, x9, x10, x11 and x12 (x12 holds the saved flags). Every macro may change them.
// PRINT_HEX and CHECKF change the flags; PRINT_STR, PRINT_NL and SAVE_FLAGS do not. Tested values live in x13-x28.
//
//   PRINT_STR "text"   writes text
//   PRINT_HEX reg      writes the 16 hex digits of a 64-bit register and a newline
//   CHECK "label", reg writes "label " and the register in hex
//   SAVE_FLAGS         x12 = NZCV as a 4-bit number (N is bit 3)
//   CHECKF "label", reg
//                      SAVE_FLAGS first (so it must come straight after the instruction under test), then
//                      "label <hex> nzcv=<4 binary digits>"
//   MOV64 reg, value   builds a 64-bit constant with MOVZ and three MOVK
//   EXIT0              exit(0)

        .macro MOV64 reg, v
        movz    \reg, #((\v) & 0xffff)
        movk    \reg, #(((\v) >> 16) & 0xffff), lsl #16
        movk    \reg, #(((\v) >> 32) & 0xffff), lsl #32
        movk    \reg, #(((\v) >> 48) & 0xffff), lsl #48
        .endm

        .macro PRINT_STR text
        .pushsection .rodata
.Lps_s\@: .ascii "\text"
.Lps_e\@:
        .popsection
        adrp    x1, .Lps_s\@
        add     x1, x1, :lo12:.Lps_s\@
        mov     x2, #(.Lps_e\@ - .Lps_s\@)
        mov     x0, #1
        mov     x8, #64
        svc     #0
        .endm

        .macro PRINT_NL
        PRINT_STR "\n"
        .endm

        // Writes digit number \reg (0-15) of "0123456789abcdef".
        .macro PRINT_DIGIT reg
        adrp    x1, print_digits
        add     x1, x1, :lo12:print_digits
        add     x1, x1, \reg
        mov     x0, #1
        mov     x2, #1
        mov     x8, #64
        svc     #0
        .endm

        .macro PRINT_HEX reg
        mov     x9, \reg
        mov     x10, #60
.Lph\@: lsr     x11, x9, x10
        and     x11, x11, #0xf
        PRINT_DIGIT x11
        subs    x10, x10, #4
        b.pl    .Lph\@
        PRINT_NL
        .endm

        .macro CHECK label, reg
        PRINT_STR "\label "
        PRINT_HEX \reg
        .endm

        .macro SAVE_FLAGS
        cset    x12, mi
        lsl     x12, x12, #1
        cinc    x12, x12, eq
        lsl     x12, x12, #1
        cinc    x12, x12, cs
        lsl     x12, x12, #1
        cinc    x12, x12, vs
        .endm

        .macro CHECKF label, reg
        SAVE_FLAGS
        PRINT_STR "\label "
        mov     x9, \reg
        mov     x10, #60
.Lpf\@: lsr     x11, x9, x10
        and     x11, x11, #0xf
        PRINT_DIGIT x11
        subs    x10, x10, #4
        b.pl    .Lpf\@
        PRINT_STR " nzcv="
        mov     x10, #3
.Lpg\@: lsr     x11, x12, x10
        and     x11, x11, #1
        PRINT_DIGIT x11
        subs    x10, x10, #1
        b.pl    .Lpg\@
        PRINT_NL
        .endm

        .macro EXIT0
        mov     x0, #0
        mov     x8, #93
        svc     #0
        .endm

        .pushsection .rodata
print_digits:
        .ascii  "0123456789abcdef"
        .popsection
