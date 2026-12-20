#!/usr/bin/env python3
"""xlat_entry's guest program (ticket 028; docs/translator.md, "Entry points (028)"): writes a small static ARM64 ELF
(no C library, no toolchain needed) that enters code through each kind of entry point the recompiler finds, then
jumps into the middle of a function through a pointer the analysis cannot see, and prints that address.

  python3 tests/host/xlat_entry/gen.py <out.elf>     prints the missed address, in hexadecimal

Each entered place writes one line with the write system call:
  symbol          a function symbol, reached through ADR of another function plus an offset (only the symbol makes
                  it an entry)
  return-address  printed by _start after that call returns (the word after BLR)
  adr             a word inside f_host that only an ADR names
  adrp-add        a word inside f_host that only an ADRP + ADD pair names
  data-word       a word inside f_host that only an aligned 8-byte word in .data names
  jump-table      case 1 of f_jt's table (ADR, LDRB, ADD ... SXTB #2, BR): f_jt holds a BR, so all its words are entries
  cross-chunk     a word inside f_host that only a direct branch from _start names; it branches back to _start
Then _start calls t_adr + 4 (ADR, then ADD #4, which the analysis does not follow): it must stop with
'recomp: no code at 0x<that address>' and exit 3.
"""
import struct
import sys

TEXT = 0x401000
DATA = 0x402000


def u(v, bits):
    return v & ((1 << bits) - 1)


class Asm:
    def __init__(self, base):
        self.base = base
        self.items = []  # (label or None, word function)
        self.labels = {}

    def here(self):
        return self.base + 4 * len(self.items)

    def label(self, name):
        self.labels[name] = self.here()

    def emit(self, f):
        self.items.append(f)

    def words(self, data_labels):
        lab = dict(self.labels)
        lab.update(data_labels)
        return b''.join(struct.pack('<I', f(self.base + 4 * i, lab)) for i, f in enumerate(self.items))


def movz(rd, imm):
    return lambda pc, L: 0xd2800000 | (imm << 5) | rd


def adr(rd, name):
    def f(pc, L):
        imm = L[name] - pc
        return 0x10000000 | (u(imm, 2) << 29) | (u(imm >> 2, 19) << 5) | rd
    return f


def adrp(rd, name):
    def f(pc, L):
        imm = ((L[name] & ~0xfff) - (pc & ~0xfff)) >> 12
        return 0x90000000 | (u(imm, 2) << 29) | (u(imm >> 2, 19) << 5) | rd
    return f


def add_imm(rd, rn, imm=None, lo12=None, diff=None):
    def f(pc, L):
        v = imm if imm is not None else (L[lo12] & 0xfff if lo12 else L[diff[0]] - L[diff[1]])
        return 0x91000000 | (v << 10) | (rn << 5) | rd
    return f


def ldr_lo12(rt, rn, name):
    return lambda pc, L: 0xf9400000 | (((L[name] & 0xfff) // 8) << 10) | (rn << 5) | rt


def ldrb_uxtw(rt, rn, rm):
    return lambda pc, L: 0x38604800 | (rm << 16) | (rn << 5) | rt


def add_sxtb2(rd, rn, rm):
    return lambda pc, L: 0x8b208800 | (rm << 16) | (rn << 5) | rd


def b(name, link=False):
    return lambda pc, L: (0x94000000 if link else 0x14000000) | u((L[name] - pc) >> 2, 26)


def blr(rn):
    return lambda pc, L: 0xd63f0000 | (rn << 5)


def br(rn):
    return lambda pc, L: 0xd61f0000 | (rn << 5)


def ret():
    return lambda pc, L: 0xd65f03c0


def svc():
    return lambda pc, L: 0xd4000001


MESSAGES = ['symbol', 'return-address', 'adr', 'adrp-add', 'data-word', 'jump-table', 'cross-chunk']


def main(argv):
    if len(argv) != 2:
        print('usage: gen.py <out.elf>', file=sys.stderr)
        return 2
    # .data: the pointer to t_data (8-byte aligned), f_jt's table, then the messages
    data_labels = {'ptr_data': DATA, 'jt_table': DATA + 8}
    msgs = b''
    off = 16
    for m in MESSAGES:
        data_labels['msg_' + m] = DATA + off
        msgs += (m + '\n').encode('ascii')
        off += len(m) + 1

    a = Asm(TEXT)
    funcs = []

    def say(m):  # write(1, msg, len)
        a.emit(movz(0, 1))
        a.emit(adr(1, 'msg_' + m))
        a.emit(movz(2, len(m) + 1))
        a.emit(movz(8, 64))
        a.emit(svc())

    a.label('_start')
    funcs.append('_start')
    a.emit(adr(9, 'f_host'))
    a.emit(add_imm(9, 9, diff=('f_sym', 'f_host')))
    a.emit(blr(9))
    say('return-address')
    a.emit(adr(9, 't_adr'))
    a.emit(blr(9))
    a.emit(adrp(9, 't_adrp'))
    a.emit(add_imm(9, 9, lo12='t_adrp'))
    a.emit(blr(9))
    a.emit(adrp(9, 'ptr_data'))
    a.emit(ldr_lo12(9, 9, 'ptr_data'))
    a.emit(blr(9))
    a.emit(movz(0, 1))
    a.emit(b('f_jt', link=True))
    a.emit(b('t_cross'))
    a.label('back')
    a.emit(adr(9, 't_adr'))
    a.emit(add_imm(9, 9, imm=4))
    a.emit(blr(9))
    a.emit(movz(0, 9))  # not reached: exit(9)
    a.emit(movz(8, 93))
    a.emit(svc())

    a.label('f_host')
    funcs.append('f_host')
    a.emit(ret())
    a.label('t_adr')
    say('adr')
    a.emit(ret())
    a.label('t_adrp')
    say('adrp-add')
    a.emit(ret())
    a.label('t_data')
    say('data-word')
    a.emit(ret())
    a.label('t_cross')
    say('cross-chunk')
    a.emit(b('back'))

    a.label('f_sym')
    funcs.append('f_sym')
    say('symbol')
    a.emit(ret())

    a.label('f_jt')  # x0 = the case; the table holds word offsets from jt_base
    funcs.append('f_jt')
    a.emit(adr(1, 'jt_table'))
    a.emit(ldrb_uxtw(2, 1, 0))
    a.emit(adr(3, 'jt_base'))
    a.emit(add_sxtb2(3, 3, 2))
    a.emit(br(3))
    a.label('jt_base')
    a.emit(ret())  # case 0: nothing
    a.label('jt_case1')
    say('jump-table')
    a.emit(ret())

    text = a.words(data_labels)
    L = dict(a.labels)
    table = bytes([0, (L['jt_case1'] - L['jt_base']) // 4])
    data = struct.pack('<Q', L['t_data']) + table + bytes(6) + msgs

    # The ELF: header, two program headers, .text at file offset 0x1000, .data at 0x2000, then the sections.
    strtab = b'\0'
    sym = struct.pack('<IBBHQQ', 0, 0, 0, 0, 0, 0)
    for name in funcs:
        idx = len(strtab)
        strtab += name.encode('ascii') + b'\0'
        sym += struct.pack('<IBBHQQ', idx, 0x12, 0, 1, L[name], 0)  # STB_GLOBAL, STT_FUNC, in .text
    shstr = b'\0.text\0.data\0.symtab\0.strtab\0.shstrtab\0'
    off_sym = 0x2000 + ((len(data) + 7) & ~7)
    off_str = off_sym + len(sym)
    off_shs = off_str + len(strtab)
    off_sh = (off_shs + len(shstr) + 7) & ~7
    out = bytearray(off_sh + 6 * 64)
    struct.pack_into('<4sBBBB8xHHIQQQIHHHHHH', out, 0, b'\x7fELF', 2, 1, 1, 0, 2, 183, 1, TEXT, 64, off_sh, 0,
                     64, 56, 2, 64, 6, 5)
    struct.pack_into('<IIQQQQQQ', out, 64, 1, 5, 0x1000, TEXT, TEXT, len(text), len(text), 0x1000)
    struct.pack_into('<IIQQQQQQ', out, 64 + 56, 1, 6, 0x2000, DATA, DATA, len(data), len(data), 0x1000)
    out[0x1000:0x1000 + len(text)] = text
    out[0x2000:0x2000 + len(data)] = data
    out[off_sym:off_sym + len(sym)] = sym
    out[off_str:off_str + len(strtab)] = strtab
    out[off_shs:off_shs + len(shstr)] = shstr
    sections = [(0, 0, 0, 0, 0, 0, 0, 0, 0, 0),
                (1, 1, 6, TEXT, 0x1000, len(text), 0, 0, 4, 0),
                (7, 1, 3, DATA, 0x2000, len(data), 0, 0, 8, 0),
                (13, 2, 0, 0, off_sym, len(sym), 4, 1, 8, 24),
                (21, 3, 0, 0, off_str, len(strtab), 0, 0, 1, 0),
                (29, 3, 0, 0, off_shs, len(shstr), 0, 0, 1, 0)]
    for i, s in enumerate(sections):
        struct.pack_into('<IIQQQQIIQQ', out, off_sh + 64 * i, *s)
    with open(argv[1], 'wb') as f:
        f.write(bytes(out))
    print('%x' % (L['t_adr'] + 4))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
