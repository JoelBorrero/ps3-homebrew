#!/usr/bin/env python3
"""recomp: a static recompiler from ARM64 Linux programs to C (see docs/translator.md).

  recomp.py <in.elf> <out.c>             translate a static, non-PIE ARM64 ELF executable into C
  recomp.py --stats <in.elf>             list the supported instruction kinds it uses, then 'unsupported: <n>'
  recomp.py --vector-list                print the vector list: the Advanced SIMD entries supported, as --stats names them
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
SHT_SYMTAB, SHT_NOBITS = 2, 8
STT_FUNC = 2
CHUNK_WORDS = 1024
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
    def __init__(self, segments, code, entry, funcs=()):
        self.segments = segments  # [(vaddr, memsz, flags, bytes)]
        self.code = code          # [(addr, bytes)], sorted, from the SHF_EXECINSTR sections
        self.entry = entry
        self.funcs = sorted(set(funcs))  # addresses of the STT_FUNC symbols (chunk starts)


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
        if p_filesz and p_offset + p_filesz > len(data):  # a .bss-only segment may have any offset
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
    funcs = []
    for i in range(e_shnum):
        _name, sh_type, sh_flags, sh_addr, sh_offset, sh_size, _link, _info, _align, sh_entsize = struct.unpack_from(
            '<IIQQQQIIQQ', data, e_shoff + i * 64)
        if sh_type == SHT_SYMTAB:
            if sh_entsize != 24 or sh_offset + sh_size > len(data):
                fail('bad symbol table in section %d' % i)
            for j in range(sh_offset, sh_offset + sh_size - sh_size % 24, 24):
                st_info, st_value = data[j + 4], struct.unpack_from('<Q', data, j + 8)[0]
                if st_info & 0xf == STT_FUNC:
                    funcs.append(st_value)
            continue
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
    return Program(segments, code, e_entry, funcs)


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
COND_C = ['cpu->zf', '!cpu->zf', 'cpu->cf', '!cpu->cf', 'cpu->nf', '!cpu->nf', 'cpu->vf', '!cpu->vf',
          '(cpu->cf && !cpu->zf)', '!(cpu->cf && !cpu->zf)', '(cpu->nf == cpu->vf)', '(cpu->nf != cpu->vf)',
          '(!cpu->zf && cpu->nf == cpu->vf)', '!(!cpu->zf && cpu->nf == cpu->vf)', '1', '1']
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
    def __init__(self, name, width, form, text, code, target=None, cond=None, link=None, indirect=None):
        self.name = name      # canonical name, before any alias
        self.width = width    # 'W', 'X' or '-'
        self.form = form      # imm, sreg, ereg, reg, none, or a load/store addressing form (docs/translator.md)
        self.text = text      # disassembly-like text for the comment
        self.code = code      # list of C statements (no branch)
        self.target = target  # direct branch target, or None
        self.cond = cond      # C condition for a conditional branch, or None for always
        self.link = link      # BL, BLR: the return address written to x30
        self.indirect = indirect  # BR, BLR, RET: C expression of the target address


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
            code = wr(sf, rd, '%s(cpu, %s, %s, cpu->cf)' % (adc, a, b), side=True)
        else:
            code = wr(sf, rd, '%s + %s + cpu->cf' % (a, b))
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
                '  cpu->nf = %d; cpu->zf = %d; cpu->cf = %d; cpu->vf = %d;' % (nzcv >> 3, (nzcv >> 2) & 1,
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

    # Unconditional branch (immediate): B and BL
    if w & 0x7c000000 == 0x14000000:
        t = (pc + sext(w & 0x3ffffff, 26) * 4) & MASK64
        if sf:
            return Insn('BL', '-', 'imm', 'bl 0x%x' % t, [], target=t, link=(pc + 4) & MASK64)
        return Insn('B', '-', 'imm', 'b 0x%x' % t, [], target=t)

    # Unconditional branch (register): BR, BLR, RET only (no ERET, DRPS or pointer-authenticated forms). Register
    # 31 here is XZR, so the target is 0. BLR reads the register before it writes x30.
    if w & 0xfffffc1f in (0xd61f0000, 0xd63f0000, 0xd65f0000):
        name = {0xd61f0000: 'BR', 0xd63f0000: 'BLR', 0xd65f0000: 'RET'}[w & 0xfffffc1f]
        return Insn(name, '-', 'reg', '%s %s' % (name.lower(), rname(1, rn)), [], indirect=rd_(1, rn),
                    link=(pc + 4) & MASK64 if name == 'BLR' else None)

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

    # Scalar floating point (bit 30 clear, bits 28 to 25 1111) and Advanced SIMD (bit 31 clear, bits 28 to 25 0111)
    if w & 0x5e000000 == 0x1e000000:
        return decode_fp(w, pc)
    if w & 0x9e000000 == 0x0e000000:
        return decode_simd(w, pc)

    # Loads and stores (bit 26 set: the FP and SIMD registers)
    if w & 0x0a000000 == 0x08000000:
        return decode_ldst(w, pc)

    return None


# Load and store helpers. A load of bits wide, zero-extended to 64 bits, and the sign extension for each width.
LD = {8: 'g_ld8', 16: 'g_ld16', 32: 'g_ld32', 64: 'g_ld64'}
ST = {8: 'g_st8', 16: 'g_st16', 32: 'g_st32', 64: 'g_st64'}
SEXT = {8: 'g_sext8', 16: 'g_sext16', 32: 'g_sxtw'}
REG_EXT = {2: 'uxtw', 3: 'lsl', 6: 'sxtw', 7: 'sxtx'}

# Single-register loads and stores by (size, opc): name, width, bits accessed, load?, sign-extend?, destination sf
SINGLE = {(0, 0): ('STRB', '-', 8, False, False, 0), (0, 1): ('LDRB', '-', 8, True, False, 0),
          (0, 2): ('LDRSB', 'X', 8, True, True, 1), (0, 3): ('LDRSB', 'W', 8, True, True, 0),
          (1, 0): ('STRH', '-', 16, False, False, 0), (1, 1): ('LDRH', '-', 16, True, False, 0),
          (1, 2): ('LDRSH', 'X', 16, True, True, 1), (1, 3): ('LDRSH', 'W', 16, True, True, 0),
          (2, 0): ('STR', 'W', 32, False, False, 0), (2, 1): ('LDR', 'W', 32, True, False, 0),
          (2, 2): ('LDRSW', 'X', 32, True, True, 1),
          (3, 0): ('STR', 'X', 64, False, False, 1), (3, 1): ('LDR', 'X', 64, True, False, 1)}


def plus(base, off):
    return base if off == 0 else '%s + %s' % (base, cst(1, off))


def load_expr(bits, signed, addr, pc):
    e = '%s(%s, %s)' % (LD[bits], addr, cst(1, pc))
    return '%s(%s)' % (SEXT[bits], e) if signed else e


def access(spec, rt, addr, pc):
    """C statement for one single-register access at the C address expression addr."""
    _name, _width, bits, load, signed, dsf = spec
    if load:
        return wr(dsf, rt, load_expr(bits, signed, addr, pc), side=True)
    return '%s(%s, %s, %s);' % (ST[bits], addr, rd_(1, rt), cst(1, pc))


def addr_text(rn, form, off, ext=''):
    b = rname(1, rn, sp=True)
    if form == 'pre':
        return '[%s, #%d]!' % (b, off)
    if form == 'post':
        return '[%s], #%d' % (b, off)
    if form == 'reg':
        return '[%s, %s]' % (b, ext)
    return '[%s, #%d]' % (b, off) if off else '[%s]' % b


def mem_insn(name, width, form, rt_text, rn, off, pc, body, wb):
    """body(addr) gives the access statements at the C address expression addr; wb is None, 'pre' or 'post'."""
    base = rd_(1, rn, sp=True)
    dst = 'cpu->sp' if rn == 31 else 'cpu->x[%d]' % rn
    text = '%s %s, %s' % (name.lower(), rt_text, addr_text(rn, wb or 'off', off))
    # The statements go into the block that generate() puts around every instruction.
    if wb is None:
        return Insn(name, width, form, text, ['uint64_t a = %s;' % plus(base, off)] + body('a'))
    first = plus(base, off) if wb == 'pre' else base
    after = 'a' if wb == 'pre' else plus('a', off)
    return Insn(name, width, form, text, ['uint64_t a = %s;' % first] + body('a') + ['%s = %s;' % (dst, after)])


def decode_ldst(w, pc):
    size, v, rn, rt = w >> 30, (w >> 26) & 1, (w >> 5) & 0x1f, w & 0x1f
    if v:
        return decode_ldst_fp(w, pc)

    # Load/store ordered: LDAR and STLR (o2 = 1, o1 = 0, o0 = 1; Rs and Rt2 should be ones). One thread, so they
    # are plain loads and stores. Exclusives, LDLAR/STLLR and compare-and-swap are unsupported.
    if w & 0x3f000000 == 0x08000000:
        o2, ld, o1, rs, o0, rt2 = (w >> 23) & 1, (w >> 22) & 1, (w >> 21) & 1, (w >> 16) & 0x1f, (w >> 15) & 1, \
            (w >> 10) & 0x1f
        if not (o2 and not o1 and o0 and rs == 31 and rt2 == 31):
            return None
        bits = 8 << size
        name = ('LDAR' if ld else 'STLR') + {0: 'B', 1: 'H', 2: '', 3: ''}[size]
        width = {0: '-', 1: '-', 2: 'W', 3: 'X'}[size]
        spec = (name, width, bits, bool(ld), False, 1 if size == 3 else 0)
        text = '%s %s, [%s]' % (name.lower(), rname(size == 3, rt), rname(1, rn, sp=True))
        return Insn(name, width, 'base', text, [access(spec, rt, rd_(1, rn, sp=True), pc)])

    # Load register (literal): LDR W/X, LDRSW, PRFM
    if w & 0x3b000000 == 0x18000000:
        addr = (pc + sext((w >> 5) & 0x7ffff, 19) * 4) & MASK64
        if size == 3:
            return Insn('PRFM', '-', 'lit', 'prfm #%d, 0x%x' % (rt, addr), [])
        spec = {0: SINGLE[(2, 1)], 1: SINGLE[(3, 1)], 2: SINGLE[(2, 2)]}[size]
        text = '%s %s, 0x%x' % (spec[0].lower(), rname(spec[5], rt), addr)
        return Insn(spec[0], spec[1], 'lit', text, [access(spec, rt, cst(1, addr), pc)])

    # Load/store register pair: post-index, signed offset, pre-index (no-allocate pairs are unsupported)
    if w & 0x3a000000 == 0x28000000:
        idx, ld, rt2 = (w >> 23) & 3, (w >> 22) & 1, (w >> 10) & 0x1f
        opc = size
        if idx == 0 or opc == 3 or (opc == 1 and not ld):  # LDNP/STNP, unallocated, STGP
            return None
        wb = {1: 'post', 2: None, 3: 'pre'}[idx]
        if wb and (rt == rn or rt2 == rn) and rn != 31:  # CONSTRAINED UNPREDICTABLE
            return None
        if ld and rt == rt2:  # CONSTRAINED UNPREDICTABLE
            return None
        if opc == 1:
            name, width, bits, signed = 'LDPSW', 'X', 32, True
        else:
            name, width, bits, signed = ('LDP' if ld else 'STP'), 'W' if opc == 0 else 'X', 32 if opc == 0 else 64, \
                False
        dsf = 1 if width == 'X' else 0
        off = sext((w >> 15) & 0x7f, 7) * (bits // 8)
        step = bits // 8

        def body(a):
            if ld:
                return ['uint64_t v1 = %s;' % load_expr(bits, signed, a, pc),
                        'uint64_t v2 = %s;' % load_expr(bits, signed, '%s + %s' % (a, cst(1, step)), pc),
                        wr(dsf, rt, 'v1', side=True), wr(dsf, rt2, 'v2', side=True)]
            return ['%s(%s, %s, %s);' % (ST[bits], a, rd_(1, rt), cst(1, pc)),
                    '%s(%s + %s, %s, %s);' % (ST[bits], a, cst(1, step), rd_(1, rt2), cst(1, pc))]
        ins = mem_insn(name, width, wb or 'off', '%s, %s' % (rname(dsf, rt), rname(dsf, rt2)), rn, off, pc,
                       lambda a: [x for x in body(a) if x], wb)
        return ins

    # Single register: unsigned offset (0x39), and in 0x38 unscaled, post-index, pre-index and register offset
    opc = (w >> 22) & 3
    if w & 0x3b000000 == 0x39000000:
        form, wb, off = 'uoff', None, ((w >> 10) & 0xfff) << size
    elif w & 0x3b000000 == 0x38000000:
        op4 = (w >> 10) & 3
        off = sext((w >> 12) & 0x1ff, 9)
        if (w >> 21) & 1:
            if op4 != 2:  # atomic memory operations, LDRAA/LDRAB
                return None
            form, wb = 'reg', None
        else:
            if op4 == 2:  # unprivileged LDTR/STTR
                return None
            form, wb = {0: ('unsc', None), 1: ('post', 'post'), 3: ('pre', 'pre')}[op4]
    else:
        return None
    if size == 3 and opc == 2:
        if wb:
            return None
        if form == 'reg':
            option, s = (w >> 13) & 7, (w >> 12) & 1
            if not option & 2:
                return None
            form = 'reg-%s%s' % (REG_EXT[option], '-s' if s else '')
        return Insn('PRFM', '-', form, 'prf%sm #%d' % ('u' if form == 'unsc' else '', rt), [])
    spec = SINGLE.get((size, opc))
    if spec is None:
        return None
    if wb and rn == rt and rn != 31:  # CONSTRAINED UNPREDICTABLE
        return None
    name, width = spec[0], spec[1]
    rt_text = rname(spec[5] if spec[3] else size == 3, rt)
    if form == 'reg':
        option, s, rm = (w >> 13) & 7, (w >> 12) & 1, (w >> 16) & 0x1f
        if not option & 2:
            return None
        shift = size if s else 0
        offs = extend_c(1, rd_(1, rm), option, shift)
        ext = '%s, %s%s' % (rname(option & 1, rm), REG_EXT[option], (' #%d' % shift) if s else '')
        text = '%s %s, %s' % (name.lower(), rt_text, addr_text(rn, 'reg', 0, ext))
        return Insn(name, width, 'reg-%s%s' % (REG_EXT[option], '-s' if s else ''), text,
                    [access(spec, rt, '%s + %s' % (rd_(1, rn, sp=True), offs), pc)])
    return mem_insn(name, width, form, rt_text, rn, off, pc, lambda a: [access(spec, rt, a, pc)], wb)


# ---------------------------------------------------------------------------------------------------------------
# Floating point and SIMD (ticket 022; docs/translator.md, "Floating point and vectors")

# The vector list: every Advanced SIMD instruction outside the scalar FP set and the FP loads and stores is supported
# only if its '--stats' line is here. Each entry is implemented per element as the pseudocode says.
VECTOR_LIST = ['ADD 16B vec', 'ADD 4S vec', 'ADDV 4S across', 'AND 16B vec', 'BIT 16B vec', 'BSL 16B vec',
               'CMGT 4S vec', 'EOR 16B vec', 'FADD 4S vec', 'FMUL 4S elem', 'FMUL 4S vec', 'MOVI 1D imm',
               'MOVI 2S imm', 'MOVI 4S imm', 'MUL 4S vec', 'ORN 16B vec', 'SHL 4S imm', 'SSHR 4S imm', 'SUB 4S vec',
               'UMAX 16B vec']
VECTOR_SET = frozenset(VECTOR_LIST)

FSIGN = {'S': 0x80000000, 'D': 0x8000000000000000}
FMASK = {'S': MASK32, 'D': MASK64}


def fcst(sz, v):
    return cst(sz == 'D', v)


def vrd(sz, n):
    """C expression reading scalar FP register n (S or D) as bits."""
    return '(uint32_t)cpu->v[%d][0]' % n if sz == 'S' else 'cpu->v[%d][0]' % n


def vwr(sz, d, e):
    """C statements writing bits e to scalar FP register d (S or D) and zeroing the rest of its 128 bits."""
    return ['cpu->v[%d][0] = %s;' % (d, e if sz == 'D' else '(uint32_t)(%s)' % e), 'cpu->v[%d][1] = 0;' % d]


def vname(sz, n):
    return '%s%d' % (sz.lower(), n)


def vfp_expand_imm(imm8, sz):
    """VFPExpandImm."""
    n, e = (32, 8) if sz == 'S' else (64, 11)
    f = n - e - 1
    b6 = (imm8 >> 6) & 1
    exp = ((b6 ^ 1) << (e - 1)) | ((((1 << (e - 3)) - 1) if b6 else 0) << 2) | ((imm8 >> 4) & 3)
    return ((imm8 >> 7) << (n - 1)) | (exp << f) | ((imm8 & 0xf) << (f - 4))


FP2 = {0: 'FMUL', 1: 'FDIV', 2: 'FADD', 3: 'FSUB', 4: 'FMAX', 5: 'FMIN', 6: 'FMAXNM', 7: 'FMINNM', 8: 'FNMUL'}
FRINT = {8: ('FRINTN', 0), 9: ('FRINTP', 1), 10: ('FRINTM', 2), 11: ('FRINTZ', 3), 12: ('FRINTA', 4),
         14: ('FRINTX', 0), 15: ('FRINTI', 0)}


def decode_fp(w, pc):
    """Scalar floating point (single and double precision): data processing, compares, selects, immediates and the
    conversions to and from integers. Returns an Insn or None."""
    rd, rn, rm = w & 0x1f, (w >> 5) & 0x1f, (w >> 16) & 0x1f
    ftype = (w >> 22) & 3
    sz = {0: 'S', 1: 'D'}.get(ftype)
    sfx = sz.lower() if sz else None

    # Data-processing (3 source): FPMulAdd with operands negated first (ARM DDI 0487: opa_neg, op1_neg)
    if w & 0xff000000 == 0x1f000000:
        if sz is None:
            return None
        ra, o1, o0 = (w >> 10) & 0x1f, (w >> 21) & 1, (w >> 15) & 1
        name = [['FMADD', 'FMSUB'], ['FNMADD', 'FNMSUB']][o1][o0]
        neg = fcst(sz, FSIGN[sz])
        a, n, m = vrd(sz, ra), vrd(sz, rn), vrd(sz, rm)
        if o1:
            a = '(%s ^ %s)' % (a, neg)
        if o0 != o1:
            n = '(%s ^ %s)' % (n, neg)
        text = '%s %s, %s, %s, %s' % (name.lower(), vname(sz, rd), vname(sz, rn), vname(sz, rm), vname(sz, ra))
        return Insn(name, sz, 'reg', text, vwr(sz, rd, 'rt_fmuladd_%s(%s, %s, %s)' % (sfx, a, n, m)))

    # Conversion between floating point and fixed point
    if w & 0x7f200000 == 0x1e000000:
        sf, rmode, opcode, scale = w >> 31, (w >> 19) & 3, (w >> 16) & 7, (w >> 10) & 0x3f
        if sz is None or (not sf and scale < 32):
            return None
        fbits = 64 - scale
        form = ('x' if sf else 'w') + '-fix'
        if rmode == 3 and opcode in (0, 1):
            name = 'FCVTZU' if opcode else 'FCVTZS'
            e = 'rt_fcvti_%s(%s, %du, 3u, %du)' % (sfx, vrd(sz, rn), fbits, opcode | (2 if sf else 0))
            text = '%s %s, %s, #%d' % (name.lower(), rname(sf, rd), vname(sz, rn), fbits)
            return Insn(name, sz, form, text, [wr(sf, rd, e)])
        if rmode == 0 and opcode in (2, 3):
            name = 'UCVTF' if opcode & 1 else 'SCVTF'
            e = 'rt_icvtf_%s(%s, %du, %du)' % (sfx, rd_(1, rn), fbits, (opcode & 1) | (2 if sf else 0))
            text = '%s %s, %s, #%d' % (name.lower(), vname(sz, rd), rname(sf, rn), fbits)
            return Insn(name, sz, form, text, vwr(sz, rd, e))
        return None

    if w & 0x7f200000 != 0x1e200000:
        return None
    sf = w >> 31

    # Conversion between floating point and integer, and FMOV to and from a general register
    if (w >> 10) & 0x3f == 0:
        rmode, opcode = (w >> 19) & 3, (w >> 16) & 7
        if opcode in (6, 7):
            kind = {(0, 0, 0): ('S', 'w'), (1, 1, 0): ('D', 'x'), (1, 2, 1): ('D1', 'x')}.get((sf, ftype, rmode))
            if kind is None:
                return None
            fw, gp = kind
            vtext = 'v%d.d[1]' % (rd if opcode == 7 else rn) if fw == 'D1' else None
            if opcode == 6:  # to the general register
                e = {'S': '(uint32_t)cpu->v[%d][0]', 'D': 'cpu->v[%d][0]', 'D1': 'cpu->v[%d][1]'}[fw] % rn
                text = 'fmov %s, %s' % (rname(sf, rd), vtext or vname(fw, rn))
                return Insn('FMOV', fw, 'to-' + gp, text, [wr(sf, rd, e)])
            if fw == 'D1':
                code = ['cpu->v[%d][1] = %s;' % (rd, rd_(1, rn))]
            else:
                code = vwr(fw, rd, rd_(sf, rn))
            text = 'fmov %s, %s' % (vtext or vname(fw, rd), rname(sf, rn))
            return Insn('FMOV', fw, 'from-' + gp, text, code)
        if sz is None or (w >> 29) & 1:
            return None
        form = 'x' if sf else 'w'
        if opcode in (0, 1) or (rmode == 0 and opcode in (4, 5)):
            mode = rmode if opcode < 4 else 4
            name = ('FCVT' + 'NPMZ'[rmode] if opcode < 4 else 'FCVTA') + 'SU'[opcode & 1]
            e = 'rt_fcvti_%s(%s, 0u, %du, %du)' % (sfx, vrd(sz, rn), mode, (opcode & 1) | (2 if sf else 0))
            text = '%s %s, %s' % (name.lower(), rname(sf, rd), vname(sz, rn))
            return Insn(name, sz, form, text, [wr(sf, rd, e)])
        if rmode == 0 and opcode in (2, 3):
            name = 'UCVTF' if opcode & 1 else 'SCVTF'
            e = 'rt_icvtf_%s(%s, 0u, %du)' % (sfx, rd_(1, rn), (opcode & 1) | (2 if sf else 0))
            text = '%s %s, %s' % (name.lower(), vname(sz, rd), rname(sf, rn))
            return Insn(name, sz, form, text, vwr(sz, rd, e))
        return None

    if sf or (w >> 29) & 1 or sz is None:  # M and S are 0; half precision is unsupported
        return None
    op2 = (w >> 10) & 3
    n = vrd(sz, rn)
    sign = fcst(sz, FSIGN[sz])
    if op2 == 0:
        if (w >> 10) & 0x1f == 0x10:  # data-processing (1 source)
            opcode = (w >> 15) & 0x3f
            text = '%s, %s' % (vname(sz, rd), vname(sz, rn))
            if opcode in (4, 5):
                dst = 'S' if opcode == 4 else 'D'
                if dst == sz:
                    return None
                e = 'rt_fcvt_%s%s(%s)' % (sfx, dst.lower(), n)
                return Insn('FCVT', sz, dst.lower(), 'fcvt %s, %s' % (vname(dst, rd), vname(sz, rn)), vwr(dst, rd, e))
            if opcode in FRINT:
                name, mode = FRINT[opcode]
                e = 'rt_frint_%s(%s, %du)' % (sfx, n, mode)
            elif opcode <= 3:
                name = ['FMOV', 'FABS', 'FNEG', 'FSQRT'][opcode]
                e = [n, '(%s & %s)' % (n, fcst(sz, FMASK[sz] ^ FSIGN[sz])), '(%s ^ %s)' % (n, sign),
                     'rt_fsqrt_%s(%s)' % (sfx, n)][opcode]
            else:
                return None
            return Insn(name, sz, 'reg', '%s %s' % (name.lower(), text), vwr(sz, rd, e))
        if (w >> 10) & 0xf == 0x8:  # compare
            if (w >> 14) & 3 or w & 7:
                return None
            zero, sig = (w >> 3) & 1, (w >> 4) & 1
            if zero and rm:
                return None
            name = 'FCMPE' if sig else 'FCMP'
            m = fcst(sz, 0) if zero else vrd(sz, rm)
            text = '%s %s, %s' % (name.lower(), vname(sz, rn), '#0.0' if zero else vname(sz, rm))
            return Insn(name, sz, 'zero' if zero else 'reg', text, ['g_setnzcv(cpu, rt_fcmp_%s(%s, %s));' % (sfx, n, m)])
        if (w >> 10) & 7 == 4:  # immediate
            if (w >> 5) & 0x1f:
                return None
            v = vfp_expand_imm((w >> 13) & 0xff, sz)
            return Insn('FMOV', sz, 'imm', 'fmov %s, #0x%x' % (vname(sz, rd), v), vwr(sz, rd, fcst(sz, v)))
        return None
    cond = (w >> 12) & 0xf
    if op2 == 1:  # conditional compare
        name = 'FCCMPE' if (w >> 4) & 1 else 'FCCMP'
        nzcv = w & 0xf
        code = ['if (%s)' % COND_C[cond], '  g_setnzcv(cpu, rt_fcmp_%s(%s, %s));' % (sfx, n, vrd(sz, rm)), 'else',
                '  g_setnzcv(cpu, %du);' % nzcv]
        text = '%s %s, %s, #%d, %s' % (name.lower(), vname(sz, rn), vname(sz, rm), nzcv, COND_NAMES[cond])
        return Insn(name, sz, 'reg', text, code)
    if op2 == 2:  # data-processing (2 source)
        name = FP2.get((w >> 12) & 0xf)
        if name is None:
            return None
        e = 'rt_%s_%s(%s, %s)' % ('fmul' if name == 'FNMUL' else name.lower(), sfx, n, vrd(sz, rm))
        if name == 'FNMUL':  # FPNeg of the product, so a NaN result changes sign too
            e = '(%s ^ %s)' % (e, sign)
        text = '%s %s, %s, %s' % (name.lower(), vname(sz, rd), vname(sz, rn), vname(sz, rm))
        return Insn(name, sz, 'reg', text, vwr(sz, rd, e))
    text = 'fcsel %s, %s, %s, %s' % (vname(sz, rd), vname(sz, rn), vname(sz, rm), COND_NAMES[cond])
    return Insn('FCSEL', sz, 'reg', text, vwr(sz, rd, '%s ? %s : %s' % (COND_C[cond], n, vrd(sz, rm))))


def int_arr(size, q):
    return ['8B', '16B', '4H', '8H', '2S', '4S', '1D', '2D'][size * 2 + q]


def adv_simd_expand_imm(op, cmode, imm8):
    """AdvSIMDExpandImm; None for the FP forms (cmode 1111)."""
    c = cmode >> 1
    if c == 0:
        return replicate(imm8, 32, 64)
    if c == 1:
        return replicate(imm8 << 8, 32, 64)
    if c == 2:
        return replicate(imm8 << 16, 32, 64)
    if c == 3:
        return replicate(imm8 << 24, 32, 64)
    if c == 4:
        return replicate(imm8, 16, 64)
    if c == 5:
        return replicate(imm8 << 8, 16, 64)
    if c == 6:
        return replicate((imm8 << 16) | 0xffff if cmode & 1 else (imm8 << 8) | 0xff, 32, 64)
    if cmode & 1:
        return None
    if op == 0:
        return replicate(imm8, 8, 64)
    return sum(0xff << (8 * i) for i in range(8) if (imm8 >> i) & 1)


def vreg(n, arr):
    return 'v%d.%s' % (n, arr.lower())


def decode_simd(w, pc):
    """Advanced SIMD: only the entries of VECTOR_LIST. Returns an Insn or None."""
    rd, rn, rm = w & 0x1f, (w >> 5) & 0x1f, (w >> 16) & 0x1f
    q, u, size = (w >> 30) & 1, (w >> 29) & 1, (w >> 22) & 3
    d, n, m = 'cpu->v[%d]' % rd, 'cpu->v[%d]' % rn, 'cpu->v[%d]' % rm

    def listed(name, arr, form):
        return '%s %s %s' % (name, arr, form) in VECTOR_SET

    # Three registers of the same type
    if w & 0x9f200400 == 0x0e200400:
        opcode = (w >> 11) & 0x1f
        arr = int_arr(size, q)
        if opcode == 3:
            name, arr = [['AND', 'BIC', 'ORR', 'ORN'], ['EOR', 'BSL', 'BIT', 'BIF']][u][size], int_arr(0, q)
        elif opcode == 0x10:
            name = 'SUB' if u else 'ADD'
        elif opcode == 0x13 and not u:
            name = 'MUL'
        elif opcode == 6:
            name = 'CMHI' if u else 'CMGT'
        elif opcode == 0xc:
            name = 'UMAX' if u else 'SMAX'
        elif opcode in (0x1a, 0x1b) and u == opcode - 0x1a and not size & 2:
            name, arr = 'FMUL' if u else 'FADD', ['2S', '4S', '1D', '2D'][(size & 1) * 2 + q]
        else:
            return None
        if not listed(name, arr, 'vec'):
            return None
        text = '%s %s, %s, %s' % (name.lower(), vreg(rd, arr), vreg(rn, arr), vreg(rm, arr))
        if name in ('AND', 'EOR', 'ORN', 'BIT', 'BSL'):
            e = {'AND': '%(n)s & %(m)s', 'EOR': '%(n)s ^ %(m)s', 'ORN': '%(n)s | ~%(m)s',
                 'BIT': '%(d)s ^ ((%(d)s ^ %(n)s) & %(m)s)', 'BSL': '%(m)s ^ ((%(m)s ^ %(n)s) & %(d)s)'}[name]
            code = ['uint64_t r%d = %s;' % (i, e % {'d': '%s[%d]' % (d, i), 'n': '%s[%d]' % (n, i),
                                                     'm': '%s[%d]' % (m, i)}) for i in (0, 1)]
            code += ['%s[0] = r0;' % d, '%s[1] = r1;' % d]
        else:
            code = ['rt_v_%s_%s(%s, %s, %s);' % (name.lower(), arr.lower(), d, n, m)]
        return Insn(name, arr, 'vec', text, code)

    # Modified immediate (immh = 0)
    if w & 0x9ff80400 == 0x0f000400:
        op, cmode, o2 = u, (w >> 12) & 0xf, (w >> 11) & 1
        imm8 = (((w >> 16) & 7) << 5) | ((w >> 5) & 0x1f)
        if o2 or cmode == 0xf:
            return None
        if cmode == 0xe:
            name, arr = 'MOVI', ('2D' if q else '1D') if op else int_arr(0, q)
        elif cmode & 0x9 == 0 or cmode & 0xe == 0xc:
            name, arr = 'MVNI' if op else 'MOVI', int_arr(2, q)
        elif cmode & 0xd == 0x8:
            name, arr = 'MVNI' if op else 'MOVI', int_arr(1, q)
        else:
            return None  # ORR and BIC (vector, immediate)
        if not listed(name, arr, 'imm'):
            return None
        imm = adv_simd_expand_imm(op, cmode, imm8)
        if name == 'MVNI':
            imm = ~imm & MASK64
        text = 'movi %s, #0x%x' % ('d%d' % rd if arr == '1D' else vreg(rd, arr), imm)
        return Insn(name, arr, 'imm', text, ['%s[0] = %s;' % (d, cst(1, imm)),
                                             '%s[1] = %s;' % (d, cst(1, imm) if q else 'UINT64_C(0)')])

    # Shift by immediate
    if w & 0x9f800400 == 0x0f000400:
        immh, immhb, opcode = (w >> 19) & 0xf, (w >> 16) & 0x7f, (w >> 11) & 0x1f
        lg = immh.bit_length() - 1
        esize = 8 << lg
        if lg == 3 and not q:
            return None
        arr = int_arr(lg, q)
        if opcode == 0:
            name, shift = 'USHR' if u else 'SSHR', 2 * esize - immhb
        elif opcode == 0xa and not u:
            name, shift = 'SHL', immhb - esize
        else:
            return None
        if not listed(name, arr, 'imm'):
            return None
        text = '%s %s, %s, #%d' % (name.lower(), vreg(rd, arr), vreg(rn, arr), shift)
        return Insn(name, arr, 'imm', text, ['rt_v_%s_%s(%s, %s, %du);' % (name.lower(), arr.lower(), d, n, shift)])

    # Across lanes
    if w & 0x9f3e0c00 == 0x0e300800:
        if (w >> 12) & 0x1f != 0x1b or u:
            return None
        arr = int_arr(size, q)
        if not listed('ADDV', arr, 'across'):
            return None
        text = 'addv %s%d, %s' % ('bhsd'[size], rd, vreg(rn, arr))
        return Insn('ADDV', arr, 'across', text, ['rt_v_addv_%s(%s, %s);' % (arr.lower(), d, n)])

    # Vector x indexed element
    if w & 0x9f000400 == 0x0f000000:
        opcode, h, l, mm = (w >> 12) & 0xf, (w >> 11) & 1, (w >> 21) & 1, (w >> 20) & 1
        if u or opcode != 9 or not size & 2 or size & 1:
            return None
        arr, idx, rmf = int_arr(2, q), (h << 1) | l, (mm << 4) | (rm & 0xf)
        if not listed('FMUL', arr, 'elem'):
            return None
        text = 'fmul %s, %s, v%d.s[%d]' % (vreg(rd, arr), vreg(rn, arr), rmf, idx)
        return Insn('FMUL', arr, 'elem', text,
                    ['rt_v_fmul_elem_%s(%s, %s, cpu->v[%d], %du);' % (arr.lower(), d, n, rmf, idx)])
    return None


FP_LDST_BITS = {'B': 8, 'H': 16, 'S': 32, 'D': 64, 'Q': 128}


def vload(sz, t, a, pc, tag):
    """(declarations, assignments) loading FP register t (size sz) from the C address a."""
    if sz == 'Q':
        return (['uint64_t %s0 = g_ld64(%s, %s);' % (tag, a, cst(1, pc)),
                 'uint64_t %s1 = g_ld64(%s + 8, %s);' % (tag, a, cst(1, pc))],
                ['cpu->v[%d][0] = %s0;' % (t, tag), 'cpu->v[%d][1] = %s1;' % (t, tag)])
    bits = FP_LDST_BITS[sz]
    return (['uint64_t %s0 = %s(%s, %s);' % (tag, LD[bits], a, cst(1, pc))],
            ['cpu->v[%d][0] = %s0;' % (t, tag), 'cpu->v[%d][1] = 0;' % t])


def vstore(sz, t, a, pc):
    if sz == 'Q':
        return ['g_st64(%s, cpu->v[%d][0], %s);' % (a, t, cst(1, pc)),
                'g_st64(%s + 8, cpu->v[%d][1], %s);' % (a, t, cst(1, pc))]
    return ['%s(%s, cpu->v[%d][0], %s);' % (ST[FP_LDST_BITS[sz]], a, t, cst(1, pc))]


def decode_ldst_fp(w, pc):
    """Loads and stores of the FP and SIMD registers (B, H, S, D, Q). Rt and Rt2 are V registers, so writeback with
    Rt numbered like Rn is valid; only a load pair with Rt == Rt2 is unpredictable (unsupported). The structure
    loads and stores (LD1 to LD4, ST1 to ST4) are not in this class and stay unsupported."""
    size, rn, rt = w >> 30, (w >> 5) & 0x1f, w & 0x1f

    # Load register (literal)
    if w & 0x3b000000 == 0x18000000:
        sz = {0: 'S', 1: 'D', 2: 'Q'}.get(size)
        if sz is None:
            return None
        addr = (pc + sext((w >> 5) & 0x7ffff, 19) * 4) & MASK64
        decl, assign = vload(sz, rt, cst(1, addr), pc, 'v')
        return Insn('LDR', sz, 'lit', 'ldr %s, 0x%x' % (vname(sz, rt), addr), decl + assign)

    # Load/store pair: no-allocate (offset), post-index, signed offset, pre-index
    if w & 0x3a000000 == 0x28000000:
        idx, ld, rt2 = (w >> 23) & 3, (w >> 22) & 1, (w >> 10) & 0x1f
        sz = {0: 'S', 1: 'D', 2: 'Q'}.get(size)
        if sz is None or (ld and rt == rt2):  # opc = 11 is unallocated; Rt == Rt2 CONSTRAINED UNPREDICTABLE
            return None
        name = ('LDNP' if ld else 'STNP') if idx == 0 else ('LDP' if ld else 'STP')
        wb = {0: None, 1: 'post', 2: None, 3: 'pre'}[idx]
        step = FP_LDST_BITS[sz] // 8
        off = sext((w >> 15) & 0x7f, 7) * step

        def body(a):
            a2 = '%s + %s' % (a, cst(1, step))
            if ld:
                d1, s1 = vload(sz, rt, a, pc, 'p')
                d2, s2 = vload(sz, rt2, a2, pc, 'r')
                return d1 + d2 + s1 + s2
            return vstore(sz, rt, a, pc) + vstore(sz, rt2, a2, pc)
        return mem_insn(name, sz, wb or 'off', '%s, %s' % (vname(sz, rt), vname(sz, rt2)), rn, off, pc, body, wb)

    # Single register: unsigned offset (0x3d), and in 0x3c unscaled, post-index, pre-index and register offset
    opc = (w >> 22) & 3
    if opc & 2:
        if size:
            return None
        sz = 'Q'
    else:
        sz = 'BHSD'[size]
    load = opc & 1
    lg = {'B': 0, 'H': 1, 'S': 2, 'D': 3, 'Q': 4}[sz]
    if w & 0x3b000000 == 0x39000000:
        form, wb, off = 'uoff', None, ((w >> 10) & 0xfff) << lg
    elif w & 0x3b000000 == 0x38000000:
        op4 = (w >> 10) & 3
        off = sext((w >> 12) & 0x1ff, 9)
        if (w >> 21) & 1:
            if op4 != 2:
                return None
            form, wb = 'reg', None
        else:
            if op4 == 2:  # no unprivileged FP forms
                return None
            form, wb = {0: ('unsc', None), 1: ('post', 'post'), 3: ('pre', 'pre')}[op4]
    else:
        return None
    name = 'LDR' if load else 'STR'

    def body(a):
        if load:
            decl, assign = vload(sz, rt, a, pc, 'v')
            return decl + assign
        return vstore(sz, rt, a, pc)
    if form == 'reg':
        option, s, rm = (w >> 13) & 7, (w >> 12) & 1, (w >> 16) & 0x1f
        if not option & 2:
            return None
        shift = lg if s else 0
        offs = extend_c(1, rd_(1, rm), option, shift)
        ext = '%s, %s%s' % (rname(option & 1, rm), REG_EXT[option], (' #%d' % shift) if s else '')
        text = '%s %s, %s' % (name.lower(), vname(sz, rt), addr_text(rn, 'reg', 0, ext))
        return Insn(name, sz, 'reg-%s%s' % (REG_EXT[option], '-s' if s else ''), text,
                    ['uint64_t a = %s + %s;' % (rd_(1, rn, sp=True), offs)] + body('a'))
    return mem_insn(name, sz, form, vname(sz, rt), rn, off, pc, body, wb)


# ---------------------------------------------------------------------------------------------------------------
# Output

def words_of(prog):
    for base, data in prog.code:
        for i in range(0, len(data), 4):
            yield base + i, struct.unpack_from('<I', data, i)[0]


def chunks_of(prog):
    """[(start, end)]: one chunk per function symbol (to the next one or the section end), fixed runs where no symbol
    starts the code, and no chunk longer than CHUNK_WORDS words."""
    out = []
    for base, data in prog.code:
        end = base + len(data)
        cuts = [base] + [f for f in prog.funcs if base < f < end and f % 4 == 0] + [end]
        for a, b in zip(cuts, cuts[1:]):
            while a < b:
                c = min(b, a + 4 * CHUNK_WORDS)
                out.append((a, c))
                a = c
    return out


def generate(prog):
    decoded = [(a, w, decode(w, a)) for a, w in words_of(prog)]
    chunks = chunks_of(prog)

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
    i = 0
    for start, end in chunks:
        while decoded[i][0] != start:
            i += 1
        body = []
        for a, w, ins in decoded[i:i + (end - start) // 4]:
            body.append('  /* %x: %08x  %s */' % (a, w, ins.text if ins else '(unsupported)'))
            body.append('L_%x:' % a)
            if ins is None:
                body.append('  rt_unsupported(UINT64_C(0x%x), 0x%08xu);' % (a, w))
                continue
            stmts = [s for s in ins.code if s]
            if ins.indirect is not None:
                stmts = ['uint64_t t = %s;' % ins.indirect]
                if ins.link is not None:
                    stmts.append('cpu->x[30] = %s;' % cst(1, ins.link))
                stmts += ['cpu->pc = t;', 'return;']
            elif ins.target is not None:
                if ins.link is not None:  # BL
                    stmts.append('cpu->x[30] = %s;' % cst(1, ins.link))
                if start <= ins.target < end:
                    jump = 'goto L_%x;' % ins.target
                else:
                    jump = '{ cpu->pc = %s; return; }' % cst(1, ins.target)
                if ins.cond is None:
                    stmts.append(jump)
                else:
                    stmts += ['if (%s)' % ins.cond, '  ' + jump]
            if not stmts:
                body.append('  ;')
            else:
                body.append('  {')
                body.extend('    ' + s for s in stmts)
                body.append('  }')
        out.append('static void chunk_%x(guest_cpu *cpu)' % start)
        out.append('{')
        out.append('  switch (cpu->pc) {')
        for a in range(start, end, 4):
            out.append('  case UINT64_C(0x%x): goto L_%x;' % (a, a))
        out.append('  default: rt_stop_dispatch(cpu->pc);')
        out.append('  }')
        out.extend(body)
        out.append('  cpu->pc = UINT64_C(0x%x);' % end)
        out.append('}')
        out.append('')
    out.append('static const rt_chunk guest_chunks[%d] = {' % len(chunks))
    for start, end in chunks:
        out.append('  { UINT64_C(0x%x), UINT64_C(0x%x), chunk_%x },' % (start, end, start))
    out.append('};')
    out.append('')
    out.append('int main(void)')
    out.append('{')
    out.append('  static guest_cpu cpu;')
    out.append('  cpu.sp = rt_init(guest_segments, %d);' % len(prog.segments))
    out.append('  cpu.pc = UINT64_C(0x%x);' % prog.entry)
    out.append('  rt_run(&cpu, guest_chunks, %d);' % len(chunks))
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


USAGE = 'usage: recomp.py <in.elf> <out.c> | --stats <in.elf> | --vector-list | --raw <in.bin> <hex base> <out.c>'


def run(argv):
    if len(argv) == 2 and argv[1] == '--vector-list':
        sys.stdout.write(''.join(e + '\n' for e in VECTOR_LIST))
    elif len(argv) == 3 and argv[1] == '--stats':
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
