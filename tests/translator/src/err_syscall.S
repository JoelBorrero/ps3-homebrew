// err_syscall: a system call the runtime does not handle (translator test, written for this project; see
// docs/translator.md). SVC with x8 = 63 (read): the translated program must stop with
// "recomp: unsupported system call 63 at 0x<addr>" and exit 3.
        .text
        .globl  _start
_start:
        mov     x0, #0
        mov     x1, #0
        mov     x2, #0
        mov     x8, #63
        svc     #0
        mov     x0, #0
        mov     x8, #93
        svc     #0
