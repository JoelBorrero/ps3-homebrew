// err_insn: an instruction the translator does not support (translator test, written for this project; see
// docs/translator.md). A half-precision FADD (ticket 022 supports single and double precision only): the translated
// program must stop with "recomp: unsupported instruction 0x<word> at 0x<addr>" and exit 3, matching
// aarch64-linux-gnu-objdump -d.
        .arch   armv8.2-a+fp16
        .text
        .globl  _start
_start:
        mov     x1, #0
        nop
        fadd    h0, h1, h2
        mov     x0, #0
        mov     x8, #93
        svc     #0
