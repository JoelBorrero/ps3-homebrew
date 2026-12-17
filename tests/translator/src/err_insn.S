// err_insn: an instruction the translator does not support yet (translator test, written for this project; see
// docs/translator.md). LDR is ticket 021: the translated program must stop with
// "recomp: unsupported instruction 0x<word> at 0x<addr>" and exit 3, matching aarch64-linux-gnu-objdump -d.
        .text
        .globl  _start
_start:
        mov     x1, #0
        nop
        ldr     x0, [x1, #8]
        mov     x0, #0
        mov     x8, #93
        svc     #0
