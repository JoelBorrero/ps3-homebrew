// err_insn: an instruction the translator does not support yet (translator test, written for this project; see
// docs/translator.md). FADD is ticket 022: the translated program must stop with
// "recomp: unsupported instruction 0x<word> at 0x<addr>" and exit 3, matching aarch64-linux-gnu-objdump -d.
        .text
        .globl  _start
_start:
        mov     x1, #0
        nop
        fadd    d0, d1, d2
        mov     x0, #0
        mov     x8, #93
        svc     #0
