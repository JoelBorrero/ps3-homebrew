// err_edge: an access that straddles the end of guest memory (translator test, written for this project; see
// docs/translator.md). The translated program starts with SP at the top of its stack, the last byte of guest
// memory plus one; an 8-byte load at SP - 4 has its last 4 bytes outside, so it must stop with
// "recomp: bad guest address 0x<addr> at 0x<addr>" and exit 3. (Under qemu-aarch64 the initial SP is elsewhere;
// this program is only run translated.)
        .text
        .globl  _start
_start:
        mov     x1, sp
        ldur    x0, [x1, #-4]
        mov     x0, #0
        mov     x8, #93
        svc     #0
