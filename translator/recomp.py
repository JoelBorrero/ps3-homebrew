#!/usr/bin/env python3
"""recomp: a static recompiler from ARM64 Linux programs to C (see docs/translator.md).

  recomp.py <in.elf> <out.c>             translate a static, non-PIE ARM64 ELF executable into C
  recomp.py --stats <in.elf>             list the supported instruction kinds it uses, then 'unsupported: <n>'
  recomp.py --raw <in.bin> <hex base> <out.c>
                                         (tests) translate a file of little-endian words as code at that address

Python 3 standard library only. The output depends only on the input bytes. The generated C has no #include: it is
compiled after translator/runtime/guest.h. Instruction semantics follow the Arm architecture's pseudocode (ARM DDI
0487: AddWithCarry, DecodeBitMasks, ShiftReg, ExtendReg, ConditionHolds, the bitfield moves).
On any error it prints "recomp: <file>: <reason>" and exits 2, leaving no output file.
"""
import os
import struct
import sys
import tempfile

MASK64 = (1 << 64) - 1
MASK32 = (1 << 32) - 1

PT_LOAD, PT_DYNAMIC, PT_INTERP = 1, 2, 3
SHT_NOBITS = 8
SHF_EXECINSTR = 4
ET_EXEC = 2
EM_AARCH64 = 183


class RecompError(Exception):
    pass


def fail(reason):
    raise RecompError(reason)


# ---------------------------------------------------------------------------------------------------------------
# ELF input

class Program:
    def __init__(self, segments, code, entry):
        self.segments = segments  # [(vaddr, memsz, flags, bytes)]
        self.code = code          # [(addr, bytes)], sorted, from the SHF_EXECINSTR sections
        self.entry = entry


def read_elf(data):
    if len(data) < 4 or data[:4] != b'\x7fELF':
        fail('not an ELF file')
    if len(data) < 64:
        fail('truncated ELF header')
    if data[4] != 2:
        fail('not a 64-bit ELF (EI_CLASS %d)' % data[4])
    if data[5] != 1:
        fail('not a little-endian ELF (EI_DATA %d)' % data[5])
    (e_type, e_machine, _version, e_entry, e_phoff, e_shoff, _flags, _ehsize, e_phentsize, e_phnum, e_shentsize,
     e_shnum, _shstrndx) = struct.unpack_from('<HHIQQQIHHHHHH', data, 16)
    if e_machine != EM_AARCH64:
        fail('not an ARM64 ELF (e_machine %d)' % e_machine)
    if e_type != ET_EXEC:
        fail('not a static non-PIE executable (e_type %d, ET_EXEC needed)' % e_type)
    if e_phnum == 0:
        fail('no program headers')
    if e_phentsize != 56:
        fail('bad program header size %d' % e_phentsize)
    if e_phoff + e_phnum * 56 > len(data):
        fail('program headers past the end of the file')
    segments = []
    for i in range(e_phnum):
        p_type, p_flags, p_offset, p_vaddr, _paddr, p_filesz, p_memsz, _align = struct.unpack_from(
            '<IIQQQQQQ', data, e_phoff + i * 56)
        if p_type == PT_INTERP:
            fail('has a PT_INTERP segment (dynamically linked)')
        if p_type == PT_DYNAMIC:
            fail('has a PT_DYNAMIC segment (dynamically linked)')
        if p_type != PT_LOAD:
            continue
        if p_offset + p_filesz > len(data):
            fail('segment %d points past the end of the file' % i)
        if p_filesz > p_memsz:
            fail('segment %d has a file size above its memory size' % i)
        if p_vaddr + p_memsz > MASK64:
            fail('segment %d wraps the address space' % i)
        segments.append((p_vaddr, p_memsz, p_flags, bytes(data[p_offset:p_offset + p_filesz])))
    if not segments:
        fail('no PT_LOAD segment')
    if e_shoff == 0 or e_shnum == 0:
        fail('no section headers')
    if e_shentsize != 64:
        fail('bad section header size %d' % e_shentsize)
    if e_shoff + e_shnum * 64 > len(data):
        fail('section headers past the end of the file')
    code = []
    for i in range(e_shnum):
        _name, sh_type, sh_flags, sh_addr, sh_offset, sh_size, _link, _info, _align, _entsize = struct.unpack_from(
            '<IIQQQQIIQQ', data, e_shoff + i * 64)
        if not (sh_flags & SHF_EXECINSTR) or sh_type == SHT_NOBITS or sh_size == 0:
            continue
        if sh_offset + sh_size > len(data):
            fail('section %d points past the end of the file' % i)
        if sh_addr % 4:
            fail('executable section %d is not 4-byte aligned' % i)
        if sh_addr + sh_size > MASK64:
            fail('section %d wraps the address space' % i)
        size = sh_size - sh_size % 4
        if size:
            code.append((sh_addr, bytes(data[sh_offset:sh_offset + size])))
    if not code:
        fail('no executable section')
    code.sort()
    for (a, b), (c, _d) in zip(code, code[1:]):
        if a + len(b) > c:
            fail('executable sections overlap')
    return Program(segments, code, e_entry)


def raw_program(data, base):
    if base % 4 or base > MASK64:
        fail('bad base address')
    size = len(data) - len(data) % 4
    if size == 0:
        fail('no whole word')
    if base + size > MASK64:
        fail('code wraps the address space')
    return Program([(base, len(data), 5, bytes(data))], [(base, bytes(data[:size]))], base)


# ---------------------------------------------------------------------------------------------------------------
# Decoding helpers

def sext(v, bits):
    v &= (1 << bits) - 1
    return v - (1 << bits) if v >> (bits - 1) else v


def replicate(v, esize, size):
    r = 0
    for i in range(0, size, esize):
        r |= v << i
    return r


def decode_bit_masks(n, imms, immr, immediate, size):
    """DecodeBitMasks; returns (wmask, tmask), or None for a reserved pattern."""
    combined = (n << 6) | (~imms & 0x3f)
    length = combined.bit_length() - 1
    if length < 1:
        return None
    levels = (1 << length) - 1
    if immediate and (imms & levels) == levels:
        return None
    esize = 1 << length
    if esize > size:
        return None
    s = imms & levels
    r = immr & levels
    d = ((s - r) & 0x3f) & levels
    emask = (1 << esize) - 1
    welem = (1 << (s + 1)) - 1
    welem = ((welem >> r) | (welem << (esize - r))) & emask
    telem = (1 << (d + 1)) - 1
    return replicate(welem, esize, size), replicate(telem, esize, size)


def rname(sf, n, sp=False):
    if n == 31:
        return ('sp' if sf else 'wsp') if sp else ('xzr' if sf else 'wzr')
    return ('x%d' if sf else 'w%d') % n


def rd_(sf, n, sp=False):
    """C expression reading register n at width sf (uint64_t for X, uint32_t for W)."""
    if n == 31:
        if sp:
            return 'cpu->sp' if sf else '(uint32_t)cpu->sp'
        return 'UINT64_C(0)' if sf else '0u'
    return 'cpu->x[%d]' % n if sf else '(uint32_t)cpu->x[%d]' % n


def cst(sf, v):
    return 'UINT64_C(0x%x)' % (v & MASK64) if sf else '0x%xu' % (v & MASK32)


def wr(sf, d, expr, sp=False, side=False):
    """C statement writing expr to register d; 32-bit results are zero-extended. Writes to ZR are dropped (the
    expression is still evaluated when it has side effects, such as setting flags)."""
    if d == 31 and not sp:
        return '(void)%s;' % expr if side else ''
    dst = 'cpu->sp' if d == 31 else 'cpu->x[%d]' % d
    return '%s = %s;' % (dst, expr if sf else '(uint32_t)(%s)' % expr)


COND_NAMES = ['eq', 'ne', 'cs', 'cc', 'mi', 'pl', 'vs', 'vc', 'hi', 'ls', 'ge', 'lt', 'gt', 'le', 'al', 'nv']
COND_C = ['cpu->z', '!cpu->z', 'cpu->c', '!cpu->c', 'cpu->n', '!cpu->n', 'cpu->v', '!cpu->v',
          '(cpu->c && !cpu->z)', '!(cpu->c && !cpu->z)', '(cpu->n == cpu->v)', '(cpu->n != cpu->v)',
          '(!cpu->z && cpu->n == cpu->v)', '!(!cpu->z && cpu->n == cpu->v)', '1', '1']
SHIFT_NAMES = ['lsl', 'lsr', 'asr', 'ror']
EXT_NAMES = ['uxtb', 'uxth', 'uxtw', 'uxtx', 'sxtb', 'sxth', 'sxtw', 'sxtx']


def shift_c(sf, x, kind, amount):
    """ShiftReg with a constant amount below the width."""
    if amount == 0:
        return x
    if kind == 0:
        return '(%s << %d)' % (x, amount) if sf else '(uint32_t)(%s << %d)' % (x, amount)
    if kind == 1:
        return '(%s >> %d)' % (x, amount)
    if kind == 2:
        return 'g_asr%d(%s, %d)' % (64 if sf else 32, x, amount)
    return 'g_ror%d(%s, %d)' % (64 if sf else 32, x, amount)


def extend_c(sf, x64, option, shift):
    """ExtendReg: the register (read as 64 bits) extended by option, shifted left, at width sf."""
    if option in (3, 7):
        e = x64
    elif option < 4:
        e = '(%s & %s)' % (x64, ['UINT64_C(0xff)', 'UINT64_C(0xffff)', 'UINT64_C(0xffffffff)'][option])
    else:
        bits = [8, 16, 32][option - 4]
        e = '(((%s & UINT64_C(0x%x)) ^ UINT64_C(0x%x)) - UINT64_C(0x%x))' % (
            x64, (1 << bits) - 1, 1 << (bits - 1), 1 << (bits - 1))
    if shift:
        e = '(%s << %d)' % (e, shift)
    return e if sf else '(uint32_t)%s' % e


class Insn:
    def __init__(self, name, width, form, text, code, target=None, cond=None):
        self.name = name      # canonical name, before any alias
        self.width = width    # 'W', 'X' or '-'
        self.form = form      # imm, sreg, ereg, reg, none
        self.text = text      # disassembly-like text for the comment
        self.code = code      # list of C statements (no branch)
        self.target = target  # direct branch target, or None
        self.cond = cond      # C condition for a conditional branch, or None for always


def W_(sf):
    return 'X' if sf else 'W'


def decode(w, pc):
    """Returns an Insn, or None when the word is not supported (including every reserved encoding)."""
    sf = w >> 31
    rd = w & 0x1f
    rn = (w >> 5) & 0x1f
    rm = (w >> 16) & 0x1f
    bits = 64 if sf else 32
    mask = MASK64 if sf else MASK32
    adc = 'g_adc64' if sf else 'g_adc32'
    nz = 'g_nz64' if sf else 'g_nz32'

    # Add/subtract (immediate)
    if w & 0x1f800000 == 0x11000000:
        op, s, sh = (w >> 30) & 1, (w >> 29) & 1, (w >> 22) & 1
        imm = ((w >> 10) & 0xfff) << (12 if sh else 0)
        name = ['ADD', 'ADDS', 'SUB', 'SUBS'][op * 2 + s]
        a = rd_(sf, rn, sp=True)
        text = '%s %s, %s, #0x%x' % (name.lower(), rname(sf, rd, not s), rname(sf, rn, True), imm)
        if s:
            b, cin = (cst(sf, ~imm), 1) if op else (cst(sf, imm), 0)
            code = wr(sf, rd, '%s(cpu, %s, %s, %d)' % (adc, a, b, cin), side=True)
        else:
            code = wr(sf, rd, '%s %s %s' % (a, '-' if op else '+', cst(sf, imm)), sp=True)
        return Insn(name, W_(sf), 'imm', text, [code])

    # Add/subtract (shifted register) and (extended register)
    if w & 0x1f000000 == 0x0b000000:
        op, s = (w >> 30) & 1, (w >> 29) & 1
        name = ['ADD', 'ADDS', 'SUB', 'SUBS'][op * 2 + s]
        if not (w >> 21) & 1:
            kind, amount = (w >> 22) & 3, (w >> 10) & 0x3f
            if kind == 3 or amount >= bits:
                return None
            a, b = rd_(sf, rn), shift_c(sf, rd_(sf, rm), kind, amount)
            form, dsp = 'sreg', False
            text = '%s %s, %s, %s, %s #%d' % (name.lower(), rname(sf, rd), rname(sf, rn), rname(sf, rm),
                                               SHIFT_NAMES[kind], amount)
        else:
            if (w >> 22) & 3:
                return None
            option, amount = (w >> 13) & 7, (w >> 10) & 7
            if amount > 4:
                return None
            a, b = rd_(sf, rn, sp=True), extend_c(sf, rd_(1, rm), option, amount)
            form, dsp = 'ereg', not s
            text = '%s %s, %s, %s, %s #%d' % (name.lower(), rname(sf, rd, dsp), rname(sf, rn, True),
                                               rname(sf if option & 3 == 3 else 0, rm), EXT_NAMES[option], amount)
        if s:
            if op:
                b = '~%s' % b if sf else '(uint32_t)~%s' % b
            code = wr(sf, rd, '%s(cpu, %s, %s, %d)' % (adc, a, b, op), side=True)
        else:
            code = wr(sf, rd, '%s %s %s' % (a, '-' if op else '+', b), sp=dsp)
        return Insn(name, W_(sf), form, text, [code])

    # Add/subtract with carry
    if w & 0x1fe0fc00 == 0x1a000000:
        op, s = (w >> 30) & 1, (w >> 29) & 1
        name = ['ADC', 'ADCS', 'SBC', 'SBCS'][op * 2 + s]
        a, b = rd_(sf, rn), rd_(sf, rm)
        if op:
            b = '~%s' % b if sf else '(uint32_t)~%s' % b
        if s:
            code = wr(sf, rd, '%s(cpu, %s, %s, cpu->c)' % (adc, a, b), side=True)
        else:
            code = wr(sf, rd, '%s + %s + cpu->c' % (a, b))
        text = '%s %s, %s, %s' % (name.lower(), rname(sf, rd), rname(sf, rn), rname(sf, rm))
        return Insn(name, W_(sf), 'reg', text, [code])

    # Logical (immediate)
    if w & 0x1f800000 == 0x12000000:
        opc, n, immr, imms = (w >> 29) & 3, (w >> 22) & 1, (w >> 16) & 0x3f, (w >> 10) & 0x3f
        if not sf and n:
            return None
        masks = decode_bit_masks(n, imms, immr, True, bits)
        if masks is None:
            return None
        imm = masks[0]
        name = ['AND', 'ORR', 'EOR', 'ANDS'][opc]
        e = '%s %s %s' % (rd_(sf, rn), '&|^&'[opc], cst(sf, imm))
        if opc == 3:
            code = wr(sf, rd, '%s(cpu, %s)' % (nz, e), side=True)
        else:
            code = wr(sf, rd, e, sp=True)
        text = '%s %s, %s, #0x%x' % (name.lower(), rname(sf, rd, opc != 3), rname(sf, rn), imm)
        return Insn(name, W_(sf), 'imm', text, [code])

    # Logical (shifted register)
    if w & 0x1f000000 == 0x0a000000:
        opc, kind, n, amount = (w >> 29) & 3, (w >> 22) & 3, (w >> 21) & 1, (w >> 10) & 0x3f
        if amount >= bits:
            return None
        name = [['AND', 'BIC'], ['ORR', 'ORN'], ['EOR', 'EON'], ['ANDS', 'BICS']][opc][n]
        b = shift_c(sf, rd_(sf, rm), kind, amount)
        if n:
            b = '~%s' % b if sf else '(uint32_t)~%s' % b
        e = '%s %s %s' % (rd_(sf, rn), '&|^&'[opc], b)
        code = wr(sf, rd, '%s(cpu, %s)' % (nz, e), side=True) if opc == 3 else wr(sf, rd, e)
        text = '%s %s, %s, %s, %s #%d' % (name.lower(), rname(sf, rd), rname(sf, rn), rname(sf, rm),
                                           SHIFT_NAMES[kind], amount)
        return Insn(name, W_(sf), 'sreg', text, [code])

    # Move wide (immediate)
    if w & 0x1f800000 == 0x12800000:
        opc, hw, imm16 = (w >> 29) & 3, (w >> 21) & 3, (w >> 5) & 0xffff
        if opc == 1 or (not sf and hw >= 2):
            return None
        pos = hw * 16
        name = {0: 'MOVN', 2: 'MOVZ', 3: 'MOVK'}[opc]
        if opc == 0:
            code = wr(sf, rd, cst(sf, ~(imm16 << pos) & mask))
        elif opc == 2:
            code = wr(sf, rd, cst(sf, imm16 << pos))
        else:
            code = wr(sf, rd, '(%s & %s) | %s' % (rd_(sf, rd), cst(sf, ~(0xffff << pos) & mask), cst(sf, imm16 << pos)))
        text = '%s %s, #0x%x, lsl #%d' % (name.lower(), rname(sf, rd), imm16, pos)
        return Insn(name, W_(sf), 'imm', text, [code])

    # PC-relative addressing
    if w & 0x1f000000 == 0x10000000:
        imm = sext((((w >> 5) & 0x7ffff) << 2) | ((w >> 29) & 3), 21)
        if sf:
            name, v = 'ADRP', ((pc & ~0xfff) + (imm << 12)) & MASK64
        else:
            name, v = 'ADR', (pc + imm) & MASK64
        return Insn(name, '-', 'imm', '%s %s, 0x%x' % (name.lower(), rname(1, rd), v), [wr(1, rd, cst(1, v))])

    # Bitfield
    if w & 0x1f800000 == 0x13000000:
        opc, n, immr, imms = (w >> 29) & 3, (w >> 22) & 1, (w >> 16) & 0x3f, (w >> 10) & 0x3f
        if opc == 3 or n != sf or (not sf and (immr >= 32 or imms >= 32)):
            return None
        masks = decode_bit_masks(n, imms, immr, False, bits)
        if masks is None:
            return None
        wmask, tmask = masks
        name = ['SBFM', 'BFM', 'UBFM'][opc]
        src = rd_(sf, rn)
        rot = 'g_ror%d(%s, %d)' % (bits, src, immr) if immr else src
        if opc == 0:
            top = ('(UINT64_C(0) - ((%s >> %d) & 1))' if sf else '(0u - ((%s >> %d) & 1u))') % (src, imms)
            e = '(%s & %s) | ((%s & %s) & %s)' % (top, cst(sf, ~tmask), rot, cst(sf, wmask), cst(sf, tmask))
        elif opc == 1:
            dst = rd_(sf, rd)
            bot = '((%s & %s) | (%s & %s))' % (dst, cst(sf, ~wmask), rot, cst(sf, wmask))
            e = '(%s & %s) | (%s & %s)' % (dst, cst(sf, ~tmask), bot, cst(sf, tmask))
        else:
            e = '%s & %s' % (rot, cst(sf, wmask & tmask))
        text = '%s %s, %s, #%d, #%d' % (name.lower(), rname(sf, rd), rname(sf, rn), immr, imms)
        return Insn(name, W_(sf), 'imm', text, [wr(sf, rd, e)])

    # Extract
    if w & 0x1f800000 == 0x13800000:
        if (w >> 29) & 3 or (w >> 21) & 1 or (w >> 22) & 1 != sf:
            return None
        lsb = (w >> 10) & 0x3f
        if lsb >= bits:
            return None
        if lsb == 0:
            e = rd_(sf, rm)
        else:
            e = '(%s >> %d) | (%s << %d)' % (rd_(sf, rm), lsb, rd_(sf, rn), bits - lsb)
        text = 'extr %s, %s, %s, #%d' % (rname(sf, rd), rname(sf, rn), rname(sf, rm), lsb)
        return Insn('EXTR', W_(sf), 'imm', text, [wr(sf, rd, e)])

    # Data-processing (2 source)
    if w & 0x5fe00000 == 0x1ac00000:
        if (w >> 29) & 1:
            return None
        opcode = (w >> 10) & 0x3f
        name = {2: 'UDIV', 3: 'SDIV', 8: 'LSLV', 9: 'LSRV', 10: 'ASRV', 11: 'RORV'}.get(opcode)
        if name is None:
            return None
        a, b = rd_(sf, rn), rd_(sf, rm)
        amt = '(unsigned)(%s & %d)' % (b, bits - 1)
        e = {'UDIV': 'g_udiv%d(%s, %s)' % (bits, a, b), 'SDIV': 'g_sdiv%d(%s, %s)' % (bits, a, b),
             'LSLV': '%s << %s' % (a, amt), 'LSRV': '%s >> %s' % (a, amt),
             'ASRV': 'g_asr%d(%s, %s)' % (bits, a, amt), 'RORV': 'g_ror%d(%s, %s)' % (bits, a, amt)}[name]
        text = '%s %s, %s, %s' % (name.lower(), rname(sf, rd), rname(sf, rn), rname(sf, rm))
        return Insn(name, W_(sf), 'reg', text, [wr(sf, rd, e)])

    # Data-processing (1 source)
    if w & 0x5fe00000 == 0x5ac00000:
        if (w >> 29) & 1 or (w >> 16) & 0x1f:
            return None
        opcode = (w >> 10) & 0x3f
        if opcode == 0:
            name, f = 'RBIT', 'g_rbit%d' % bits
        elif opcode == 1:
            name, f = 'REV16', 'g_rev16_%d' % bits
        elif opcode == 2:
            name, f = ('REV32', 'g_rev32_64') if sf else ('REV', 'g_rev32')
        elif opcode == 3 and sf:
            name, f = 'REV', 'g_rev64'
        elif opcode == 4:
            name, f = 'CLZ', 'g_clz%d' % bits
        elif opcode == 5:
            name, f = 'CLS', 'g_cls%d' % bits
        else:
            return None
        text = '%s %s, %s' % (name.lower(), rname(sf, rd), rname(sf, rn))
        return Insn(name, W_(sf), 'reg', text, [wr(sf, rd, '%s(%s)' % (f, rd_(sf, rn)))])

    # Data-processing (3 source)
    if w & 0x1f000000 == 0x1b000000:
        op31, o0, ra = (w >> 21) & 7, (w >> 15) & 1, (w >> 10) & 0x1f
        if (w >> 29) & 3 or (not sf and op31):
            return None
        sign = '-' if o0 else '+'
        if op31 == 0:
            name = 'MSUB' if o0 else 'MADD'
            e = '%s %s %s * %s' % (rd_(sf, ra), sign, rd_(sf, rn), rd_(sf, rm))
        elif op31 in (1, 5):
            if op31 == 1:
                name = 'SMSUBL' if o0 else 'SMADDL'
                p = 'g_sxtw(%s) * g_sxtw(%s)' % (rd_(1, rn), rd_(1, rm))
            else:
                name = 'UMSUBL' if o0 else 'UMADDL'
                p = '(uint64_t)%s * %s' % (rd_(0, rn), rd_(0, rm))
            e = '%s %s %s' % (rd_(1, ra), sign, p)
        elif op31 in (2, 6) and not o0 and ra == 31:
            name = 'SMULH' if op31 == 2 else 'UMULH'
            e = 'g_%s(%s, %s)' % (name.lower(), rd_(1, rn), rd_(1, rm))
        else:
            return None
        if op31 == 0:
            text = '%s %s, %s, %s, %s' % (name.lower(), rname(sf, rd), rname(sf, rn), rname(sf, rm), rname(sf, ra))
        elif op31 in (1, 5):
            text = '%s %s, %s, %s, %s' % (name.lower(), rname(1, rd), rname(0, rn), rname(0, rm), rname(1, ra))
        else:
            text = '%s %s, %s, %s' % (name.lower(), rname(1, rd), rname(1, rn), rname(1, rm))
        return Insn(name, W_(sf), 'reg', text, [wr(sf, rd, e)])

    # Conditional compare (register and immediate)
    if w & 0x1fe00000 == 0x1a400000:
        if not (w >> 29) & 1 or (w >> 10) & 1 or (w >> 4) & 1:
            return None
        op, cond, nzcv, isimm = (w >> 30) & 1, (w >> 12) & 0xf, w & 0xf, (w >> 11) & 1
        name = 'CCMP' if op else 'CCMN'
        b = cst(sf, rm) if isimm else rd_(sf, rm)
        if op:
            b = cst(sf, ~rm) if isimm else ('~%s' % b if sf else '(uint32_t)~%s' % b)
        code = ['if (%s)' % COND_C[cond], '  (void)%s(cpu, %s, %s, %d);' % (adc, rd_(sf, rn), b, op), 'else {',
                '  cpu->n = %d; cpu->z = %d; cpu->c = %d; cpu->v = %d;' % (nzcv >> 3, (nzcv >> 2) & 1,
                                                                        (nzcv >> 1) & 1, nzcv & 1), '}']
        text = '%s %s, %s, #%d, %s' % (name.lower(), rname(sf, rn), ('#%d' % rm) if isimm else rname(sf, rm), nzcv,
                                       COND_NAMES[cond])
        return Insn(name, W_(sf), 'imm' if isimm else 'reg', text, code)

    # Conditional select
    if w & 0x1fe00000 == 0x1a800000:
        op2 = (w >> 10) & 3
        if (w >> 29) & 1 or op2 > 1:
            return None
        op, cond = (w >> 30) & 1, (w >> 12) & 0xf
        name = [['CSEL', 'CSINC'], ['CSINV', 'CSNEG']][op][op2]
        m = rd_(sf, rm)
        other = {'CSEL': m, 'CSINC': '%s + 1' % m, 'CSINV': '~%s' % m, 'CSNEG': '0 - %s' % m}[name]
        if name == 'CSNEG':
            other = 'UINT64_C(0) - %s' % m if sf else '0u - %s' % m
        e = '%s ? %s : (%s)' % (COND_C[cond], rd_(sf, rn), other)
        text = '%s %s, %s, %s, %s' % (name.lower(), rname(sf, rd), rname(sf, rn), rname(sf, rm), COND_NAMES[cond])
        return Insn(name, W_(sf), 'reg', text, [wr(sf, rd, e)])

    # Unconditional branch (immediate); BL is ticket 021
    if w & 0xfc000000 == 0x14000000:
        t = (pc + sext(w & 0x3ffffff, 26) * 4) & MASK64
        return Insn('B', '-', 'imm', 'b 0x%x' % t, [], target=t)

    # Conditional branch (immediate)
    if w & 0xff000010 == 0x54000000:
        cond = w & 0xf
        t = (pc + sext((w >> 5) & 0x7ffff, 19) * 4) & MASK64
        return Insn('B.COND', '-', 'imm', 'b.%s 0x%x' % (COND_NAMES[cond], t), [], target=t,
                    cond=None if cond >= 14 else COND_C[cond])

    # Compare and branch
    if w & 0x7e000000 == 0x34000000:
        op = (w >> 24) & 1
        t = (pc + sext((w >> 5) & 0x7ffff, 19) * 4) & MASK64
        name = 'CBNZ' if op else 'CBZ'
        return Insn(name, W_(sf), 'imm', '%s %s, 0x%x' % (name.lower(), rname(sf, rd), t), [], target=t,
                    cond='%s %s 0' % (rd_(sf, rd), '!=' if op else '=='))

    # Test and branch
    if w & 0x7e000000 == 0x36000000:
        op, bit = (w >> 24) & 1, (sf << 5) | ((w >> 19) & 0x1f)
        t = (pc + sext((w >> 5) & 0x3fff, 14) * 4) & MASK64
        name = 'TBNZ' if op else 'TBZ'
        return Insn(name, W_(sf), 'imm', '%s %s, #%d, 0x%x' % (name.lower(), rname(sf, rd), bit, t), [], target=t,
                    cond='((%s >> %d) & 1) %s 0' % (rd_(sf, rd), bit, '!=' if op else '=='))

    # Hints: NOP and the other hint encodings, executed as no-ops, except the pointer-authentication ones (XPACLRI,
    # PAC*/AUT* 1716, Z and SP forms), which change registers or trap on real hardware and QEMU: unsupported.
    if w & 0xfffff01f == 0xd503201f:
        imm = (w >> 5) & 0x7f
        if imm in (7, 8, 10, 12, 14) or 24 <= imm <= 31:
            return None
        return Insn('NOP', '-', 'none', 'nop' if imm == 0 else 'hint #%d' % imm, [])

    # Supervisor call: SVC #0 only
    if w & 0xffe0001f == 0xd4000001:
        if (w >> 5) & 0xffff:
            return None
        return Insn('SVC', '-', 'imm', 'svc #0', ['rt_syscall(cpu, %s);' % cst(1, pc)])

    return None


# ---------------------------------------------------------------------------------------------------------------
# Output

def words_of(prog):
    for base, data in prog.code:
        for i in range(0, len(data), 4):
            yield base + i, struct.unpack_from('<I', data, i)[0]


def in_code(prog, addr):
    for base, data in prog.code:
        if base <= addr < base + len(data):
            return True
    return False


def generate(prog):
    decoded = [(a, w, decode(w, a)) for a, w in words_of(prog)]
    labels = set()
    for _a, _w, ins in decoded:
        if ins is not None and ins.target is not None and in_code(prog, ins.target):
            labels.add(ins.target)
    entry_in = in_code(prog, prog.entry)
    if entry_in:
        labels.add(prog.entry)

    out = ['/* Generated by translator/recomp.py from an ARM64 program. Do not edit. */',
           '/* Compiled after translator/runtime/guest.h (see docs/translator.md). */', '']
    for i, (vaddr, _memsz, _flags, fbytes) in enumerate(prog.segments):
        if not fbytes:
            continue
        out.append('static const unsigned char guest_seg%d[%d] = {' % (i, len(fbytes)))
        for j in range(0, len(fbytes), 16):
            out.append('  ' + ', '.join('0x%02x' % b for b in fbytes[j:j + 16]) + ',')
        out.append('};')
        out.append('')
    out.append('static const rt_segment guest_segments[%d] = {' % len(prog.segments))
    for i, (vaddr, memsz, flags, fbytes) in enumerate(prog.segments):
        out.append('  { UINT64_C(0x%x), UINT64_C(0x%x), UINT64_C(0x%x), %s, 0x%xu },' % (
            vaddr, memsz, len(fbytes), 'guest_seg%d' % i if fbytes else '0', flags))
    out.append('};')
    out.append('')
    out.append('static void guest_run(guest_cpu *cpu)')
    out.append('{')
    if entry_in:
        out.append('  if (cpu->pc != UINT64_C(0x%x))' % prog.entry)
        out.append('    rt_stop_branch(cpu->pc);')
        out.append('  goto L_%x;' % prog.entry)
    else:
        out.append('  rt_stop_branch(cpu->pc);')
    for base, data in prog.code:
        end = base + len(data)
        for a, w, ins in decoded:
            if not base <= a < end:
                continue
            out.append('  /* %x: %08x  %s */' % (a, w, ins.text if ins else '(unsupported)'))
            if a in labels:
                out.append('L_%x:' % a)
            if ins is None:
                out.append('  rt_unsupported(UINT64_C(0x%x), 0x%08xu);' % (a, w))
                continue
            stmts = [s for s in ins.code if s]
            if ins.target is not None:
                jump = 'goto L_%x;' % ins.target if ins.target in labels else 'rt_stop_branch(UINT64_C(0x%x));' % (
                    ins.target)
                if ins.cond is None:
                    stmts.append(jump)
                else:
                    stmts += ['if (%s)' % ins.cond, '  ' + jump]
            if not stmts:
                out.append('  ;')
            else:
                out.append('  {')
                out.extend('    ' + s for s in stmts)
                out.append('  }')
        out.append('  /* end of the code at 0x%x */' % end)
        out.append('  rt_stop_branch(UINT64_C(0x%x));' % end)
    out.append('}')
    out.append('')
    out.append('int main(void)')
    out.append('{')
    out.append('  static guest_cpu cpu;')
    out.append('  cpu.sp = rt_init(guest_segments, %d);' % len(prog.segments))
    out.append('  cpu.pc = UINT64_C(0x%x);' % prog.entry)
    out.append('  guest_run(&cpu);')
    out.append('  return 0;')
    out.append('}')
    return ('\n'.join(out) + '\n').encode('ascii')


def stats(prog):
    kinds = set()
    unsupported = 0
    for a, w in words_of(prog):
        ins = decode(w, a)
        if ins is None:
            unsupported += 1
        else:
            kinds.add('%s %s %s' % (ins.name, ins.width, ins.form))
    return ''.join(k + '\n' for k in sorted(kinds)) + 'unsupported: %d\n' % unsupported


def write_atomic(path, data):
    d = os.path.dirname(os.path.abspath(path))
    fd, tmp = tempfile.mkstemp(dir=d, prefix='.recomp-')
    try:
        with os.fdopen(fd, 'wb') as f:
            f.write(data)
        umask = os.umask(0)
        os.umask(umask)
        os.chmod(tmp, 0o666 & ~umask)  # mkstemp makes 0600; give the file the mode open() would
        os.replace(tmp, path)
    except BaseException:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise


def read_file(path):
    with open(path, 'rb') as f:
        return f.read()


USAGE = 'usage: recomp.py <in.elf> <out.c> | --stats <in.elf> | --raw <in.bin> <hex base> <out.c>'


def run(argv):
    if len(argv) == 3 and argv[1] == '--stats':
        sys.stdout.write(stats(read_elf(read_file(argv[2]))))
    elif len(argv) == 5 and argv[1] == '--raw':
        try:
            base = int(argv[3], 16)
        except ValueError:
            fail('bad base address %r' % argv[3])
        write_atomic(argv[4], generate(raw_program(read_file(argv[2]), base)))
    elif len(argv) == 3 and not argv[1].startswith('--'):
        write_atomic(argv[2], generate(read_elf(read_file(argv[1]))))
    else:
        fail(USAGE)


def main(argv):
    subject = argv[2] if len(argv) > 2 and argv[1].startswith('--') else (argv[1] if len(argv) > 1 else 'recomp')
    try:
        run(argv)
    except RecompError as e:
        print('recomp: %s: %s' % (subject, e), file=sys.stderr)
        return 2
    except Exception as e:  # any other failure is still one clean line, never a traceback
        print('recomp: %s: %s: %s' % (subject, type(e).__name__, e), file=sys.stderr)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
