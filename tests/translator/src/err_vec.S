// err_vec: an Advanced SIMD instruction that is not on the vector list (translator test, written for this project;
// see docs/translator.md). A four-register TBX: the translated program must stop with
// "recomp: unsupported instruction 0x<word> at 0x<addr>" and exit 3, matching aarch64-linux-gnu-objdump -d. The
// list entries before it run.
        .text
        .globl  _start
_start:
        movi    v0.4s, #1
        add     v1.4s, v0.4s, v0.4s
        tbx     v1.16b, {v2.16b, v3.16b, v4.16b, v5.16b}, v0.16b
        mov     x0, #0
        mov     x8, #93
        svc     #0
