// err_dispatch: an indirect branch to an address with no code (translator test, written for this project; see
// docs/translator.md). BR to a code address + 2, which is not 4-byte aligned: the translated program must stop
// with "recomp: no code at 0x<addr>" and exit 3.
        .text
        .globl  _start
_start:
        adr     x16, target
        add     x16, x16, #2
        br      x16
target:
        mov     x0, #0
        mov     x8, #93
        svc     #0
