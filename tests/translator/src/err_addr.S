// err_addr: a load from an address outside guest memory (translator test, written for this project; see
// docs/translator.md). A load from 0x10: the translated program must stop with
// "recomp: bad guest address 0x10 at 0x<addr>" and exit 3.
        .text
        .globl  _start
_start:
        mov     x1, #0x10
        ldr     x0, [x1]
        mov     x0, #0
        mov     x8, #93
        svc     #0
