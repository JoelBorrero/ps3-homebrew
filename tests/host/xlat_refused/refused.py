#!/usr/bin/env python3
"""xlat_refused's words (ticket 051; docs/translator.md, "SIMD forms (051)"): takes one word of each new form, changes each bit that its
encoding fixes, one at a time, and asks the translator's decoder about the result. A decoder that takes a neighbour for the
form would give wrong numbers without a stop. Prints a line for each form, a line for each neighbour that is accepted (all
of them real instructions that are supported), and the words of LISTED, which are no instructions.

  python3 -B tests/host/xlat_refused/refused.py
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'translator'))
import recomp  # noqa: E402

REGS = 3 << 5 | 1  # v1 or w1, from v3; v2 is the second source where a form has one
RM = 2 << 16
FORMS = [  # name, fixed bits, their value, the other fields
    ('UMOV B', 0xffe1fc00, 0x0e013c00, 0x00060000), ('UMOV H', 0xffe3fc00, 0x0e023c00, 0x00040000),
    ('UMOV S', 0xffe7fc00, 0x0e043c00, 0x00080000), ('UMAXP 4S', 0xffe0fc00, 0x6ea0a400, RM),
    ('CNT 8B', 0xfffffc00, 0x0e205800, 0), ('ADDV 8B', 0xfffffc00, 0x0e31b800, 0), ('UQSUB H', 0xffe0fc00, 0x7e602c00, RM),
    ('MVNI 4S lsl', 0xfff89c00, 0x6f000400, 0x00052000), ('MVNI 4S msl', 0xfff8ec00, 0x6f00c400, 0x00051000),
    ('MVNI 2S lsl', 0xfff89c00, 0x2f000400, 0x00052000), ('MVNI 2S msl', 0xfff8ec00, 0x2f00c400, 0x00051000),
    ('MOVI 2D', 0xfff8fc00, 0x6f00e400, 0x00050000), ('SHL 2S', 0xffe0fc00, 0x0f205400, 0x00050000),
    ('SHL D', 0xffc0fc00, 0x5f405400, 0x00050000), ('USHR 2S', 0xffe0fc00, 0x2f200400, 0x00050000),
    ('USHR D', 0xffc0fc00, 0x7f400400, 0x00050000), ('NEG 2S', 0xfffffc00, 0x2ea0b800, 0),
    ('FABD S', 0xffe0fc00, 0x7ea0d400, RM), ('FABD D', 0xffe0fc00, 0x7ee0d400, RM), ('FCMLT S', 0xfffffc00, 0x5ea0e800, 0),
    ('ADD 2S', 0xffe0fc00, 0x0ea08400, RM), ('SUB 2S', 0xffe0fc00, 0x2ea08400, RM),
    ('ADD D', 0xffe0fc00, 0x5ee08400, RM), ('SUB D', 0xffe0fc00, 0x7ee08400, RM),
    ('AND 8B', 0xffe0fc00, 0x0e201c00, RM), ('BIC 8B', 0xffe0fc00, 0x0e601c00, RM), ('ORR 8B', 0xffe0fc00, 0x0ea01c00, RM),
    ('ORN 8B', 0xffe0fc00, 0x0ee01c00, RM), ('EOR 8B', 0xffe0fc00, 0x2e201c00, RM), ('BSL 8B', 0xffe0fc00, 0x2e601c00, RM),
    ('BIT 8B', 0xffe0fc00, 0x2ea01c00, RM), ('BIF 8B', 0xffe0fc00, 0x2ee01c00, RM),
]
LISTED = [0x0ee28420, 0x2ee28420]  # ADD and SUB with size 3 and Q = 0


def says(word):
    ins = recomp.decode(word, 0x1000)
    return 'refused' if ins is None else '%s %s %s' % (ins.name, ins.width, ins.form)


def main():
    for name, mask, value, rest in FORMS:
        word = value | rest | REGS
        around = [(word ^ 1 << bit, says(word ^ 1 << bit)) for bit in range(31, -1, -1) if mask >> bit & 1]
        taken = [(w, s) for w, s in around if s != 'refused']
        print('%s: %08x is %s; %d of %d neighbours refused' % (name, word, says(word), len(around) - len(taken), len(around)))
        for w, s in taken:
            print('  %08x is %s' % (w, s))
    for w in LISTED:
        print('%08x: %s' % (w, says(w)))


if __name__ == '__main__':
    main()
