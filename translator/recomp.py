#!/usr/bin/env python3
"""recomp: a static recompiler from ARM64 Linux programs to C (see docs/translator.md).

  recomp.py <in.elf> <out.c>             translate a static, non-PIE ARM64 ELF executable into C
  recomp.py --stats <in.elf>             list the supported instruction kinds it uses, then 'unsupported: <n>'
  recomp.py --vector-list                print the vector list: the Advanced SIMD entries supported, as --stats names them
  recomp.py <in.elf> <out.c> --map <map> translate only the program's own code of a statically linked C library
                                         program (its linker map names the objects); library calls go to the runtime
  recomp.py --stats <in.elf> --map <map> the same listing for the program's own code
  recomp.py --functions <in.elf> --map <map>   the names of the functions translated, sorted
  recomp.py --lib-calls <in.elf> --map <map>   the replaced C library functions the program calls, sorted
  recomp.py --lib-list                   print the wrapper list: the C library functions replaced by the runtime
  recomp.py <in.elf> <out.c> --nx-map <map>
                                         the same for a libnx program (a position-independent devkitA64 ELF with RELR
                                         relocations), loaded at 0x10000000; its libnx calls go to the runtime too.
                                         --stats, --functions and --lib-calls take --nx-map as they take --map
  recomp.py --nx-list                    print the libnx wrapper list
  recomp.py --sdl-list                   (034) print the SDL2 wrapper list: with --nx-map, a call to one of these
                                         goes to the runtime's rt_sdl_<name>
  recomp.py --count <in.elf> <out.c> --map|--nx-map <map>
                                         (027) the same translation, plus counters: guest instructions run per
                                         object file of the map, chunk dispatches, calls to each runtime wrapper and
                                         helper, and the bytes passed to memset and memcpy (docs/translator.md,
                                         "Counting (027)")
  recomp.py --count=words <in.elf> <out.c> --map|--nx-map <map>
                                         (028) as --count, plus one counter per guest word and per chunk dispatch,
                                         read by tools/expansion.py
  recomp.py --relocs <in.elf>            list a libnx program's relocated words, loaded at 0x10000000: one
                                         '<address> <new value>' line each, in hexadecimal, by address
  recomp.py --raw <in.bin> <hex base> <out.c>
                                         (tests) translate a file of little-endian words as code at that address

Python 3 standard library only. The output depends only on the input bytes. The generated C has no #include: it is
compiled after translator/runtime/guest.h. Instruction semantics follow the Arm architecture's pseudocode (ARM DDI
0487: AddWithCarry, DecodeBitMasks, ShiftReg, ExtendReg, ConditionHolds, the bitfield moves).
On any error it prints "recomp: <file>: <reason>" and exits 2, leaving no output file.
"""
import os
import re
import struct
import sys
import tempfile

MASK64 = (1 << 64) - 1
MASK32 = (1 << 32) - 1

PT_LOAD, PT_DYNAMIC, PT_INTERP, PT_TLS = 1, 2, 3, 7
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
    def __init__(self, segments, code, entry, funcs=(), scan=None, skip=None, tls=None):
        self.segments = segments  # [(vaddr, memsz, flags, bytes)]
        self.tls = tls            # (031) the PT_TLS segment: (vaddr, filesz, memsz, align), or None
        self.code = code          # [(addr, bytes)], sorted, from the SHF_EXECINSTR sections
        self.entry = entry
        self.funcs = sorted(set(funcs))  # addresses of the STT_FUNC symbols (chunk starts)
        # (028) the loaded bytes searched for code pointers ([(vaddr, bytes)], after relocation) and the address
        # ranges left out of that search (the executable sections)
        self.scan = [(v, b) for v, _m, _f, b in segments] if scan is None else scan
        self.skip = [(a, a + len(b)) for a, b in code] if skip is None else skip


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
    tls = None
    for i in range(e_phnum):
        p_type, p_flags, p_offset, p_vaddr, _paddr, p_filesz, p_memsz, p_align = struct.unpack_from(
            '<IIQQQQQQ', data, e_phoff + i * 56)
        if p_type == PT_TLS:  # (031) the thread-local image; its bytes are in a PT_LOAD segment
            if tls is not None or p_filesz > p_memsz or (p_align & (p_align - 1)) or p_align > 0x10000:
                fail('bad PT_TLS segment %d' % i)
            tls = (p_vaddr, p_filesz, p_memsz, max(p_align, 1))
            continue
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
    symtab = False
    for i in range(e_shnum):
        _name, sh_type, sh_flags, sh_addr, sh_offset, sh_size, _link, _info, _align, sh_entsize = struct.unpack_from(
            '<IIQQQQIIQQ', data, e_shoff + i * 64)
        if sh_type == SHT_SYMTAB:
            symtab = True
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
    if not symtab:
        fail('no symbol table (a stripped ELF: its entry points cannot be found)')
    code.sort()
    for (a, b), (c, _d) in zip(code, code[1:]):
        if a + len(b) > c:
            fail('executable sections overlap')
    return Program(segments, code, e_entry, funcs, tls=tls)


def raw_program(data, base):
    if base % 4 or base > MASK64:
        fail('bad base address')
    size = len(data) - len(data) % 4
    if size == 0:
        fail('no whole word')
    if base + size > MASK64:
        fail('code wraps the address space')
    return Program([(base, len(data), 5, bytes(data))], [(base, bytes(data[:size]))], base, scan=[])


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

    # TPIDR_EL0 (ticket 031): MRS reads and MSR writes the CPU's thread pointer. No other system register.
    if w & 0xffdfffe0 == 0xd51bd040 and NX_MODE[0]:  # a libnx program gets no TLS block: unsupported there
        return None
    if w & 0xffffffe0 == 0xd53bd040:
        return Insn('MRS', 'X', 'tpidr', 'mrs %s, tpidr_el0' % rname(1, rd), [wr(1, rd, 'cpu->tpidr')])
    if w & 0xffffffe0 == 0xd51bd040:
        return Insn('MSR', 'X', 'tpidr', 'msr tpidr_el0, %s' % rname(1, rd), ['cpu->tpidr = %s;' % rd_(1, rd)])

    # DMB (ticket 031): the load-load/load-store options (LD) are an acquire fence, the store-store options (ST) a
    # release fence, the others a sequentially consistent fence. A CRm of 0 is reserved.
    if w & 0xfffff0ff == 0xd50330bf:
        crm = (w >> 8) & 0xf
        if crm == 0:
            return None
        order = {1: '__ATOMIC_ACQUIRE', 2: '__ATOMIC_RELEASE'}.get(crm & 3, '__ATOMIC_SEQ_CST')
        opt = {1: 'oshld', 2: 'oshst', 3: 'osh', 5: 'nshld', 6: 'nshst', 7: 'nsh', 9: 'ishld', 10: 'ishst', 11: 'ish',
               13: 'ld', 14: 'st', 15: 'sy'}.get(crm, '#%d' % crm)
        return Insn('DMB', '-', 'none', 'dmb %s' % opt, ['__atomic_thread_fence(%s);' % order])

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
    # Advanced SIMD scalar (bits 31 and 30 01): four conversions (040) and the 1H, 1S and 1D forms of the vector list
    if w & 0xde000000 == 0x5e000000:
        return decode_fp_cvt(w) or decode_simd_scalar(w)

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


# Memory orders of the acquire (A) and release (L) bits, for the atomics (ticket 031): by (A, L), and the order of a
# failed compare-and-swap by A.
# AArch64's acquire and release are RCsc: a store-release followed by a load-acquire is never reordered, and GCC's
# seq_cst atomics are bare LDAR/STLR, LDAXR/STLXR and *AL forms that rely on it. C's acquire and release are RCpc
# (they allow that reordering, on x86-64 and on PowerPC alike), so every release (L) form is __ATOMIC_SEQ_CST; an
# acquire-only (A) form stays acquire (031 code review, major finding).
MO = {(0, 0): '__ATOMIC_RELAXED', (1, 0): '__ATOMIC_ACQUIRE', (0, 1): '__ATOMIC_SEQ_CST', (1, 1): '__ATOMIC_SEQ_CST'}
MO_FAIL = {0: '__ATOMIC_RELAXED', 1: '__ATOMIC_ACQUIRE'}
LSE_OPS = {0: ('LDADD', 'g_ldadd'), 1: ('LDCLR', 'g_ldclr'), 2: ('LDEOR', 'g_ldeor'), 3: ('LDSET', 'g_ldset')}
# THREADS[0]: set while a threaded program (one that calls a thread wrapper) is translated (generate_lib): LDAR and STLR become acquire and
# release accesses, and loops get a compiler barrier (docs/translator.md, "Threads (031)").
THREADS = [False]
# NX_MODE[0]: set while a libnx program (--nx-map) is read and translated: MRS/MSR TPIDR_EL0 stay unsupported there.
NX_MODE = [False]


def decode_lse(w, pc):
    """The LSE atomic memory operations (ticket 031): LDADD, LDCLR, LDEOR, LDSET and SWP, every size, with their A
    and L variants (ST<op> is LD<op> with Rt = ZR). The signed and unsigned MAX and MIN and LDAPR are unsupported."""
    size, a, r, rs, o3, opc, rn, rt = w >> 30, (w >> 23) & 1, (w >> 22) & 1, (w >> 16) & 0x1f, (w >> 15) & 1, \
        (w >> 12) & 7, (w >> 5) & 0x1f, w & 0x1f
    bits = 8 << size
    sfx = {0: 'B', 1: 'H', 2: '', 3: ''}[size]
    width = {0: '-', 1: '-', 2: 'W', 3: 'X'}[size]
    dsf = 1 if size == 3 else 0
    if o3:
        if opc != 0:
            return None
        op, fn = 'SWP', 'g_swp'
    elif opc in LSE_OPS:
        op, fn = LSE_OPS[opc]
    else:
        return None
    name = op + ('A' if a else '') + ('L' if r else '') + sfx
    text = '%s %s, %s, [%s]' % (name.lower(), rname(dsf, rs), rname(dsf, rt), rname(1, rn, sp=True))
    code = wr(dsf, rt, '%s%d(mem, mem_lo, mem_n, %s, %s, %s, %s)' % (
        fn, bits, rd_(1, rn, sp=True), rd_(1, rs), MO[(a, r)], cst(1, pc)), side=True)
    return Insn(name, width, 'base', text, [code])


def decode_ldst(w, pc):
    size, v, rn, rt = w >> 30, (w >> 26) & 1, (w >> 5) & 0x1f, w & 0x1f
    if v:
        return decode_ldst_fp(w, pc)

    # Load/store exclusive and ordered (ticket 031: docs/translator.md, "Threads (031)"): LDXR/LDAXR, STXR/STLXR,
    # LDAR/STLR and CAS, every size. With threads (THREADS), LDAR and STLR are acquire loads and release stores; in a
    # program without threads they stay the plain loads and stores of 021. Pairs (LDXP/STXP, CASP) and LDLAR/STLLR
    # are unsupported.
    if w & 0x3f000000 == 0x08000000:
        o2, ld, o1, rs, o0, rt2 = (w >> 23) & 1, (w >> 22) & 1, (w >> 21) & 1, (w >> 16) & 0x1f, (w >> 15) & 1, \
            (w >> 10) & 0x1f
        bits = 8 << size
        sfx = {0: 'B', 1: 'H', 2: '', 3: ''}[size]
        width = {0: '-', 1: '-', 2: 'W', 3: 'X'}[size]
        dsf = 1 if size == 3 else 0
        base = rd_(1, rn, sp=True)
        if rt2 != 31:
            return None
        if o2 and not o1 and o0 and rs == 31:  # LDAR, STLR
            name = ('LDAR' if ld else 'STLR') + sfx
            spec = (name, width, bits, bool(ld), False, dsf)
            text = '%s %s, [%s]' % (name.lower(), rname(dsf, rt), rname(1, rn, sp=True))
            if not THREADS[0]:
                return Insn(name, width, 'base', text, [access(spec, rt, base, pc)])
            if ld:
                code = wr(dsf, rt, 'g_ldar%d(mem, mem_lo, mem_n, %s, __ATOMIC_SEQ_CST, %s)' % (bits, base, cst(1, pc)),
                          side=True)
            else:
                code = 'g_stlr%d(mem, mem_lo, mem_n, %s, %s, __ATOMIC_SEQ_CST, %s);' % (bits, base, rd_(1, rt),
                                                                                       cst(1, pc))
            return Insn(name, width, 'base', text, [code])
        if not o2 and not o1:  # LDXR, LDAXR, STXR, STLXR
            if ld:
                if rs != 31:
                    return None
                name = ('LDAXR' if o0 else 'LDXR') + sfx
                text = '%s %s, [%s]' % (name.lower(), rname(dsf, rt), rname(1, rn, sp=True))
                code = wr(dsf, rt, 'g_ldx%d(&cpu->excl, mem, mem_lo, mem_n, %s, %s, %s)' % (
                    bits, base, '__ATOMIC_SEQ_CST' if o0 else '__ATOMIC_RELAXED', cst(1, pc)), side=True)
                return Insn(name, width, 'base', text, [code])
            if rs == rt or (rs == rn and rn != 31):  # CONSTRAINED UNPREDICTABLE
                return None
            name = ('STLXR' if o0 else 'STXR') + sfx
            text = '%s %s, %s, [%s]' % (name.lower(), rname(0, rs), rname(dsf, rt), rname(1, rn, sp=True))
            code = wr(0, rs, 'g_stx%d(&cpu->excl, mem, mem_lo, mem_n, %s, %s, %s, %s)' % (
                bits, base, rd_(1, rt), '__ATOMIC_SEQ_CST' if o0 else '__ATOMIC_RELAXED', cst(1, pc)), side=True)
            return Insn(name, width, 'base', text, [code])
        if o2 and o1:  # CAS, CASA, CASL, CASAL: Rs is compared, Rt stored, Rs gets the old value
            name = 'CAS' + ('A' if ld else '') + ('L' if o0 else '') + sfx
            text = '%s %s, %s, [%s]' % (name.lower(), rname(dsf, rs), rname(dsf, rt), rname(1, rn, sp=True))
            code = wr(dsf, rs, 'g_cas%d(mem, mem_lo, mem_n, %s, %s, %s, %s, %s, %s)' % (
                bits, base, rd_(1, rs), rd_(1, rt), MO[(ld, o0)], MO_FAIL[ld], cst(1, pc)), side=True)
            return Insn(name, width, 'base', text, [code])
        return None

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
            if op4 == 0 and w & 0x3b000000 == 0x38000000:  # atomic memory operations (ticket 031)
                return decode_lse(w, pc)
            if op4 != 2:  # LDRAA/LDRAB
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
               'CMGT 4S vec', 'EOR 16B vec', 'FADD 4S vec', 'FMUL 4S elem', 'FMUL 4S vec',
               'INS S from-w',  # 030
               'LD1 S lane',  # 030
               'MOVI 1D imm', 'MOVI 2S imm', 'MOVI 4S imm', 'MUL 4S vec', 'ORN 16B vec', 'SHL 4S imm',
               'SSHR 2S imm',  # 040
               'SSHR 4S imm',
               'SUB 4S vec', 'UMAX 16B vec',
               'UMOV D to-x', 'ZIP1 4S vec',  # 030: the forms GCC's vectoriser makes in switch-breakout
               # 051: what two more games, newlib's maths functions and GCC's next choices need
               'ADD 1D vec', 'ADD 2S vec', 'ADDV 8B across', 'AND 8B vec', 'BIC 8B vec', 'BIF 8B vec', 'BIT 8B vec',
               'BSL 8B vec', 'CNT 8B vec', 'EOR 8B vec', 'FABD 1D vec', 'FABD 1S vec', 'FCMLT 1S zero', 'MOVI 2D imm',
               'MVNI 2S imm', 'MVNI 4S imm', 'NEG 2S vec', 'ORN 8B vec', 'ORR 8B vec', 'SHL 1D imm', 'SHL 2S imm',
               'SUB 1D vec', 'SUB 2S vec', 'UMAXP 4S vec', 'UMOV B to-w', 'UMOV H to-w', 'UMOV S to-w', 'UQSUB 1H vec',
               'USHR 1D imm', 'USHR 2S imm']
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
# The scalar forms with an inline fast path in guest.h (ticket 032): the function name without its _s or _d.
FP2_INLINE = {'FADD': 'g_fadd_', 'FSUB': 'g_fsub_', 'FMUL': 'g_fmul_', 'FDIV': 'g_fdiv_'}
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
            # the inline fast path of guest.h (032)
            return Insn(name, sz, 'zero' if zero else 'reg', text, ['g_setnzcv(cpu, g_fcmp_%s(%s, %s));' % (sfx, n, m)])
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
        # FADD, FSUB, FMUL and FDIV call guest.h's inline fast paths (032); the others their rt_ helpers
        fn = FP2_INLINE.get(name) or 'rt_%s_' % ('fmul' if name == 'FNMUL' else name.lower())
        e = '%s%s(%s, %s)' % (fn, sfx, n, vrd(sz, rm))
        if name == 'FNMUL':  # FPNeg of the product, so a NaN result changes sign too
            e = '(%s ^ %s)' % (e, sign)
        text = '%s %s, %s, %s' % (name.lower(), vname(sz, rd), vname(sz, rn), vname(sz, rm))
        return Insn(name, sz, 'reg', text, vwr(sz, rd, e))
    text = 'fcsel %s, %s, %s, %s' % (vname(sz, rd), vname(sz, rn), vname(sz, rm), COND_NAMES[cond])
    return Insn('FCSEL', sz, 'reg', text, vwr(sz, rd, '%s ? %s : %s' % (COND_C[cond], n, vrd(sz, rm))))


def decode_fp_cvt(w):
    """(040) Conversion between FP and integer with both in SIMD&FP registers (Advanced SIMD scalar two-register
    miscellaneous): SCVTF, UCVTF, FCVTZS and FCVTZU in S and D, where the integer has the FP value's size. Half
    precision (0x5e79d800 and the like) has other opcode bits. Returns an Insn or None."""
    rd, rn, size, u = w & 0x1f, (w >> 5) & 0x1f, (w >> 22) & 3, (w >> 29) & 1
    to_fp = w & 0xdf3ffc00 == 0x5e21d800
    if to_fp == bool(size & 2) or not (to_fp or w & 0xdf3ffc00 == 0x5e21b800):
        return None
    sz = 'SD'[size & 1]
    sfx, flags = sz.lower(), u | (2 if sz == 'D' else 0)
    if to_fp:
        name, e = 'SU'[u] + 'CVTF', 'rt_icvtf_%s(%s, 0u, %du)' % (sfx, vrd(sz, rn), flags)
    else:
        name, e = 'FCVTZ' + 'SU'[u], 'rt_fcvti_%s(%s, 0u, 3u, %du)' % (sfx, vrd(sz, rn), flags)
    return Insn(name, sz, 'reg', '%s %s, %s' % (name.lower(), vname(sz, rd), vname(sz, rn)), vwr(sz, rd, e))


def decode_simd_scalar(w):
    """(051) Advanced SIMD scalar: the 1H, 1S and 1D entries of VECTOR_LIST. Each writes one element and clears the rest
    of the register. Returns an Insn or None."""
    rd, rn, rm = w & 0x1f, (w >> 5) & 0x1f, (w >> 16) & 0x1f
    u, size, immhb = (w >> 29) & 1, (w >> 22) & 3, (w >> 16) & 0x7f
    n, m = 'cpu->v[%d][0]' % rn, 'cpu->v[%d][0]' % rm
    form, last = 'vec', None
    if w & 0xdfe0fc00 == 0x5ee08400:
        name, sz, e = 'SUB' if u else 'ADD', 'D', '%s %s %s' % (n, '-' if u else '+', m)
    elif w & 0xffe0fc00 == 0x7e602c00:  # unsigned, and never below 0
        name, sz = 'UQSUB', 'H'
        e = '(%s & 0xffff) > (%s & 0xffff) ? (%s & 0xffff) - (%s & 0xffff) : 0' % (n, m, n, m)
    elif w & 0xffa0fc00 == 0x7ea0d400:  # the subtraction, by its NaN rules, then the sign cleared
        name, sz = 'FABD', 'SD'[size & 1]
        e = 'g_fsub_%s(%s, %s) & %s' % (sz.lower(), vrd(sz, rn), vrd(sz, rm), fcst(sz, FSIGN[sz] - 1))
    elif w & 0xfffffc00 == 0x5ea0e800:  # all ones below 0: the bits of the smallest subnormal's negative to -infinity's
        name, sz, form, last = 'FCMLT', 'S', 'zero', '#0.0'
        e = '%s > 0x80000000u && %s <= 0xff800000u ? 0xffffffffu : 0' % (vrd('S', rn), vrd('S', rn))
    elif w & 0xffc0fc00 == 0x7f400400:  # by 1 to 64
        name, sz, form, last = 'USHR', 'D', 'imm', '#%d' % (128 - immhb)
        e = '%s >> %d' % (n, 128 - immhb) if immhb > 64 else 'UINT64_C(0)'
    elif w & 0xffc0fc00 == 0x5f405400:  # by 0 to 63
        name, sz, form, last = 'SHL', 'D', 'imm', '#%d' % (immhb - 64)
        e = '%s << %d' % (n, immhb - 64)
    else:
        return None
    if '%s 1%s %s' % (name, sz, form) not in VECTOR_SET:
        return None
    text = '%s %s, %s, %s' % (name.lower(), vname(sz, rd), vname(sz, rn), last or vname(sz, rm))
    return Insn(name, '1' + sz, form, text, vwr('D' if sz == 'H' else sz, rd, e))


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

    def low(name, arr, form, text, lanes):
        """(051) A 2S result from the C expressions of its two elements, whose upper bits do not matter."""
        return Insn(name, arr, form, text, ['uint64_t r0 = ((%s) & %s) | ((%s) << 32);' % (lanes[0], cst(1, MASK32), lanes[1]),
                                            '%s[0] = r0;' % d, '%s[1] = 0;' % d])

    # UMOV to W (051): element of 8, 16 or 32 bits, Q = 0
    if w & 0xffe0fc00 == 0x0e003c00:
        lg = next((i for i in (0, 1, 2) if (rm >> i) & 1), None)
        if lg is None or not listed('UMOV', 'BHS'[lg], 'to-w'):
            return None
        idx, bits = rm >> (lg + 1), 8 << lg
        return Insn('UMOV', 'BHS'[lg], 'to-w', 'umov %s, v%d.%s[%d]' % (rname(0, rd), rn, 'bhs'[lg], idx),
                    [wr(0, rd, '(uint32_t)(%s[%d] >> %d) & 0x%xu' % (n, idx * bits // 64, idx * bits % 64, (1 << bits) - 1))])

    # Copy (ticket 030): INS from a general register (.S element) and UMOV to X (.D element), Q = 1, op = 0
    if w & 0xffe08400 == 0x4e000400:
        imm5, imm4 = (w >> 16) & 0x1f, (w >> 11) & 0xf
        if imm4 == 3 and imm5 & 7 == 4 and listed('INS', 'S', 'from-w'):
            idx = imm5 >> 3
            half, sh = idx >> 1, 32 * (idx & 1)
            text = 'mov v%d.s[%d], %s' % (rd, idx, rname(0, rn))
            return Insn('INS', 'S', 'from-w', text,
                        ['%s[%d] = (%s[%d] & %s) | ((uint64_t)%s << %d);'
                         % (d, half, d, half, cst(1, ~(MASK32 << sh)), rd_(0, rn), sh)])
        if imm4 == 7 and imm5 & 0xf == 8 and listed('UMOV', 'D', 'to-x'):
            idx = imm5 >> 4
            return Insn('UMOV', 'D', 'to-x', 'mov %s, v%d.d[%d]' % (rname(1, rd), rn, idx),
                        [wr(1, rd, '%s[%d]' % (n, idx))])
        return None

    # Permute (ticket 030): ZIP1 .4S only; the result is n0, m0, n1, m1 (element 0 first)
    if w & 0xbf208c00 == 0x0e000800:
        if (w >> 12) & 7 != 3 or not listed('ZIP1', int_arr(size, q), 'vec'):
            return None
        arr = int_arr(size, q)
        text = 'zip1 %s, %s, %s' % (vreg(rd, arr), vreg(rn, arr), vreg(rm, arr))
        return Insn('ZIP1', arr, 'vec', text,
                    ['uint64_t r0 = (%s[0] & %s) | (%s[0] << 32);' % (n, cst(1, MASK32), m),
                     'uint64_t r1 = (%s[0] >> 32) | (%s[0] & %s);' % (n, m, cst(1, MASK32 << 32)),
                     '%s[0] = r0;' % d, '%s[1] = r1;' % d])

    # Three registers of the same type
    if w & 0x9f200400 == 0x0e200400:
        opcode = (w >> 11) & 0x1f
        arr = int_arr(size, q)
        if opcode != 3 and arr == '1D':  # no such instruction (051): ADD and SUB Dd are scalar forms
            return None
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
        elif opcode == 0x14 and u:
            name = 'UMAXP'
        elif opcode in (0x1a, 0x1b) and u == opcode - 0x1a and not size & 2:
            name, arr = 'FMUL' if u else 'FADD', ['2S', '4S', '1D', '2D'][(size & 1) * 2 + q]
        else:
            return None
        if not listed(name, arr, 'vec'):
            return None
        text = '%s %s, %s, %s' % (name.lower(), vreg(rd, arr), vreg(rn, arr), vreg(rm, arr))
        if opcode == 3:
            e = {'AND': '%(n)s & %(m)s', 'EOR': '%(n)s ^ %(m)s', 'ORN': '%(n)s | ~%(m)s',
                 'BIC': '%(n)s & ~%(m)s', 'ORR': '%(n)s | %(m)s', 'BIF': '%(d)s ^ ((%(d)s ^ %(n)s) & ~%(m)s)',
                 'BIT': '%(d)s ^ ((%(d)s ^ %(n)s) & %(m)s)', 'BSL': '%(m)s ^ ((%(m)s ^ %(n)s) & %(d)s)'}[name]
            code = ['uint64_t r%d = %s;' % (i, e % {'d': '%s[%d]' % (d, i), 'n': '%s[%d]' % (n, i),
                                                     'm': '%s[%d]' % (m, i)}) for i in range(1 + q)]
            code += ['%s[0] = r0;' % d, '%s[1] = %s;' % (d, 'r1' if q else '0')]
        elif arr == '2S':  # ADD and SUB (051)
            sign = '-' if u else '+'
            return low(name, arr, 'vec', text, ['%s[0] %s %s[0]' % (n, sign, m),
                                                '(%s[0] >> 32) %s (%s[0] >> 32)' % (n, sign, m)])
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
        text = '%s %s, #0x%x' % (name.lower(), 'd%d' % rd if arr == '1D' else vreg(rd, arr), imm)
        if name == 'MVNI':
            imm = ~imm & MASK64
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
        if arr == '2S' and name != 'SSHR':  # (051) USHR by 32 gives 0
            if name == 'SHL':
                lanes = ['%s[0] << %d' % (n, shift), '(%s[0] >> 32) << %d' % (n, shift)]
            else:
                lanes = ['(%s[0] & %s) >> %d' % (n, cst(1, MASK32), shift), '(%s[0] >> 32) >> %d' % (n, shift)]
            return low(name, arr, 'imm', text, lanes)
        return Insn(name, arr, 'imm', text, ['rt_v_%s_%s(%s, %s, %du);' % (name.lower(), arr.lower(), d, n, shift)])

    # Two registers, miscellaneous (051): CNT .8B and NEG .2S
    if w & 0xfffffc00 == 0x0e205800 and listed('CNT', '8B', 'vec'):  # the bits set in each byte
        fives, threes, fifteens = (cst(1, replicate(v, 8, 64)) for v in (0x55, 0x33, 0x0f))
        return Insn('CNT', '8B', 'vec', 'cnt %s, %s' % (vreg(rd, '8B'), vreg(rn, '8B')),
                    ['uint64_t r0 = %s[0];' % n, 'r0 -= (r0 >> 1) & %s;' % fives,
                     'r0 = (r0 & %s) + ((r0 >> 2) & %s);' % (threes, threes),
                     '%s[0] = (r0 + (r0 >> 4)) & %s;' % (d, fifteens), '%s[1] = 0;' % d])
    if w & 0xfffffc00 == 0x2ea0b800 and listed('NEG', '2S', 'vec'):
        return low('NEG', '2S', 'vec', 'neg %s, %s' % (vreg(rd, '2S'), vreg(rn, '2S')),
                   ['0 - %s[0]' % n, '0 - (%s[0] >> 32)' % n])

    # Across lanes
    if w & 0x9f3e0c00 == 0x0e300800:
        if (w >> 12) & 0x1f != 0x1b or u:
            return None
        arr = int_arr(size, q)
        if not listed('ADDV', arr, 'across'):
            return None
        text = 'addv %s%d, %s' % ('bhsd'[size], rd, vreg(rn, arr))
        if arr == '8B':  # (051) the bytes added in pairs, then the four sums in the product's top 16 bits; modulo 256
            pairs = cst(1, 0x00ff00ff00ff00ff)
            return Insn('ADDV', arr, 'across', text,
                        ['uint64_t r0 = (%s[0] & %s) + ((%s[0] >> 8) & %s);' % (n, pairs, n, pairs),
                         '%s[0] = (r0 * UINT64_C(0x0001000100010001) >> 48) & 0xff;' % d, '%s[1] = 0;' % d])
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
    loads and stores (LD1 to LD4, ST1 to ST4) stay unsupported, except LD1 to one .S lane (ticket 030)."""
    size, rn, rt = w >> 30, (w >> 5) & 0x1f, w & 0x1f

    # LD1 (single structure) to one .S lane, no writeback (ticket 030): the guest's little-endian 32-bit load, the
    # other lanes kept; the lane index is Q:S
    if w & 0xbfffec00 == 0x0d408000 and 'LD1 S lane' in VECTOR_SET:
        idx = (((w >> 30) & 1) << 1) | ((w >> 12) & 1)
        half, sh = idx >> 1, 32 * (idx & 1)
        text = 'ld1 {v%d.s}[%d], [%s]' % (rt, idx, rname(1, rn, sp=True))
        return Insn('LD1', 'S', 'lane', text,
                    ['uint64_t e = %s(%s, %s);' % (LD[32], rd_(1, rn, sp=True), cst(1, pc)),
                     'cpu->v[%d][%d] = (cpu->v[%d][%d] & %s) | (e << %d);'
                     % (rt, half, rt, half, cst(1, ~(MASK32 << sh)), sh)])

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
# The C library by symbol (ticket 023): with --map, only the program's own code is translated, and each call into the
# statically linked C library goes to a wrapper in the runtime (docs/translator.md, "C library").

SHT_RELA = 4
SHF_ALLOC = 2
STT_OBJECT, STT_GNU_IFUNC = 1, 10
R_AARCH64_IRELATIVE = 1032

# The wrapper list (01-plan decision 3). Each name goes to rt_c_<name without leading underscores> in the runtime.
LIB_COMMON = ['printf', 'fprintf', 'snprintf', 'sprintf', 'puts', 'putchar', 'fputs', 'fputc', 'fwrite', 'fflush',
              'malloc', 'calloc', 'realloc', 'free',
              'memcpy', 'memmove', 'memset', 'memcmp', 'memchr', 'strlen', 'strcmp', 'strncmp', 'strcpy', 'strncpy',
              'strcat', 'strchr', 'strrchr', 'strstr',
              'atoi', 'strtol', 'strtoul', 'qsort', 'exit',
              'itoa']  # ticket 026: newlib's itoa, which switch-breakout calls
# With --nx-map only (ticket 040): newlib's rand sequence and this project's sin, sinf and cosf, which would not be
# glibc's rand and need not be glibc's last bit. The other names here also serve the glibc programs of --map.
# Then newlib's files (ticket 041), whose FILE is newlib's (translator/runtime/files.c).
LIB_NEWLIB = ['rand', 'sin', 'sinf', 'cosf',
              'fopen', 'fclose', 'fread', 'fgets', 'fgetc', 'getc', 'putc', 'fseek', 'ftell', 'rewind', 'remove',
              '__getreent',
              '__errno', '__assert_func', 'strcspn', 'srand']  # ticket 051
# (051) newlib links these into programs that never call them, so they get no stub for indirect calls: a stub would change
# the C of every program made before.
LIB_NO_STUB = frozenset(['__errno', '__assert_func', 'strcspn', 'srand'])
# The names that belong to one C library: the stream objects whose addresses are the guest's stdout and stderr, and
# the function that returns errno's address. Ticket 024 adds newlib's here.
LIBC = {'glibc': {'stdout': '_IO_2_1_stdout_', 'stderr': '_IO_2_1_stderr_', 'errno': '__errno_location'}}
LIBC_NAME = 'glibc'
# The thread wrappers (ticket 031): exactly what the survey of tests/translator/libsrc/cthreads.c found
# (docs/translator.md, "Threads (031)"). A program that calls any of them (in practice pthread_create) is a threaded
# program; in any other program they are left out of the indirect-branch stubs, since glibc's own code has them.
LIB_THREADS = ['pthread_create', 'pthread_join', 'pthread_exit', 'pthread_self', 'pthread_once',
               'pthread_mutex_init', 'pthread_mutex_lock', 'pthread_mutex_unlock', 'pthread_mutex_destroy',
               'pthread_mutexattr_init', 'pthread_mutexattr_settype', 'pthread_mutexattr_destroy',
               'pthread_cond_init', 'pthread_cond_wait', 'pthread_cond_signal', 'pthread_cond_broadcast',
               'pthread_cond_destroy',
               'pthread_key_create', 'pthread_key_delete', 'pthread_getspecific', 'pthread_setspecific',
               'sem_init', 'sem_wait', 'sem_post', 'sem_getvalue', 'sem_destroy', 'sched_yield']
LIB_LIST = LIB_COMMON + LIB_NEWLIB + [LIBC[LIBC_NAME]['errno']] + LIB_THREADS
LIB_SET = frozenset(LIB_LIST)
LIB_NEWLIB_SET = frozenset(LIB_NEWLIB)
LIB_THREADS_SET = frozenset(LIB_THREADS)
# Input sections of library objects whose bytes the program cannot need (left out of the generated C). Merged
# constant and string sections (.rodata.cst*, .rodata.str*) are kept whoever the map credits them to, because the
# linker merges the program's own constants into them. newlib's character table (_ctype_) is kept too (040): toupper,
# isdigit and the others of <ctype.h> read it inline, from the program's own code.
LIB_DROP = ('.rodata', '.eh_frame', '.gcc_except_table')
LIB_KEEP = ('.rodata.cst', '.rodata.str', '.rodata._ctype_')
LIBM = '/libm.a('  # (051) in the map's file name of a member of newlib's maths library
CRT_OBJECTS = ('crt1.o', 'crti.o', 'crtn.o')
DATA_GAP = 8  # zero bytes inside one run of data before a new run starts


class PlainError(RecompError):
    """An error printed as 'recomp: <reason>', without the file name."""


def wrapper_c(name):
    if name in SDL_SET:
        return 'rt_sdl_' + name
    return ('rt_nx_' if name in NX_SET else 'rt_c_') + name.lstrip('_')


class ElfDetails:
    def __init__(self, sections, symbols, irelative):
        self.sections = sections    # [(name, type, flags, addr, size, offset)]
        self.symbols = symbols      # [(name, value, type)]
        self.irelative = irelative  # {GOT slot address: resolver address}


def cstr_at(data, off):
    end = data.find(b'\0', off)
    if off >= len(data) or end < 0:
        fail('bad string table offset')
    return data[off:end].decode('latin-1')


def read_elf_details(data):
    """Section names, symbols with names and types, and the IRELATIVE relocations (read_elf has checked the
    headers)."""
    e_shoff, e_shnum, e_shstrndx = struct.unpack_from('<Q', data, 40)[0], struct.unpack_from('<H', data, 60)[0], \
        struct.unpack_from('<H', data, 62)[0]
    raw = [struct.unpack_from('<IIQQQQIIQQ', data, e_shoff + i * 64) for i in range(e_shnum)]
    if e_shstrndx >= e_shnum:
        fail('bad section name table index')
    stroff = raw[e_shstrndx][4]
    sections = []
    symbols = []
    irelative = {}
    for (name, sh_type, sh_flags, sh_addr, sh_offset, sh_size, sh_link, _info, _align, sh_entsize) in raw:
        sections.append((cstr_at(data, stroff + name), sh_type, sh_flags, sh_addr, sh_size, sh_offset))
        if sh_type == SHT_SYMTAB:
            if sh_link >= e_shnum:
                fail('bad symbol string table index')
            names = raw[sh_link][4]
            for j in range(sh_offset, sh_offset + sh_size - sh_size % 24, 24):
                st_name, st_info = struct.unpack_from('<I', data, j)[0], data[j + 4]
                symbols.append((cstr_at(data, names + st_name), struct.unpack_from('<Q', data, j + 8)[0],
                                st_info & 0xf))
        elif sh_type == SHT_RELA:
            if sh_entsize != 24 or sh_offset + sh_size > len(data):
                fail('bad relocation section')
            for j in range(sh_offset, sh_offset + sh_size - sh_size % 24, 24):
                r_offset, r_info, r_addend = struct.unpack_from('<QQq', data, j)
                if r_info & 0xffffffff == R_AARCH64_IRELATIVE:
                    irelative[r_offset] = r_addend & MASK64
    return ElfDetails(sections, symbols, irelative)


def read_map(text, outputs=False):
    """The input sections of a GNU ld map: [(section name, address, size, input file)], from the part after 'Linker
    script and memory map'. A section name of 14 or more characters sits alone on its line, with the rest on the
    next. *fill* and size-0 entries are skipped. With outputs, each entry also gives the output section it is in (the
    last line before it that starts in column 0 with a name; None after any other line in column 0)."""
    i = text.find('\nLinker script and memory map')
    if i < 0:
        fail('the map has no "Linker script and memory map"')
    entries = []
    pending = None
    out = None
    for line in text[i + 1:].splitlines()[1:]:
        if line and not line[0].isspace():
            first = line.split()[0]
            out = first if first.startswith('.') else None
        parts = line.split(None, 3)
        if line.startswith(' ') and not line.startswith('  ') and len(parts) == 4 and parts[1].startswith('0x') \
                and parts[2].startswith('0x'):
            name, a, n, f = parts
        elif pending is not None and line.startswith('  ') and len(line.split(None, 2)) == 3 \
                and line.split()[0].startswith('0x') and line.split()[1].startswith('0x'):
            name = pending
            a, n, f = line.split(None, 2)
        else:
            pending = parts[0] if (line.startswith(' ') and not line.startswith('  ') and len(parts) == 1) else None
            continue
        pending = None
        try:
            addr, size = int(a, 16), int(n, 16)
        except ValueError:
            continue
        if name == '*fill*' or size == 0:
            continue
        entries.append((name, addr, size, f.strip(), out) if outputs else (name, addr, size, f.strip()))
    return entries


def is_program_file(f):
    """The program's own objects: input files that are not archive members (lib*.a(...)) and not crt objects."""
    if f.endswith(')') and '.a(' in f:
        return False
    base = f.rsplit('/', 1)[-1]
    if not base.endswith('.o') or base in CRT_OBJECTS or base.startswith('crtbegin') or base.startswith('crtend'):
        return False
    return True


def overlaps(lo, hi, ranges):
    return any(a < hi and lo < b for a, b in ranges)


class LibProgram:
    """A statically linked C library program, as --map sees it; with nx, a libnx program, as --nx-map sees it."""

    def __init__(self, data, maptext, nx=False):
        # (031) the thread wrappers take glibc's layouts: not for libnx programs, whose thread calls are newlib's
        self.lib_set = (LIB_SET - LIB_THREADS_SET) | NX_SET | SDL_SET if nx else LIB_SET - LIB_NEWLIB_SET
        self.nx_entry = None
        if nx:
            img = NxImage(data)
            data = img.data
            det = img.details()
            entries = img.map_entries(maptext)
            self.segments = img.segments
        else:
            base = read_elf(data)
            det = read_elf_details(data)
            entries = read_map(maptext)
            self.segments = base.segments
        exe = [(a, a + n, off) for (nm, t, fl, a, n, off) in det.sections
               if fl & SHF_EXECINSTR and fl & SHF_ALLOC and t != SHT_NOBITS and n]
        self.plt = [(a, a + n) for (nm, t, fl, a, n, off) in det.sections if nm in ('.plt', '.iplt') and n]
        # The program's own executable input sections, and the object file each one comes from (for --count).
        code = []
        self.code_files = []
        for name, a, n, f in entries:
            if not is_program_file(f):
                continue
            sec = [(lo, hi, off) for lo, hi, off in exe if lo <= a and a + n <= hi]
            if not sec:
                continue
            if a % 4 or n % 4:
                fail('program code at 0x%x is not 4-byte aligned' % a)
            lo, _hi, off = sec[0]
            code.append((a, bytes(data[off + a - lo:off + a - lo + n])))
            self.code_files.append((a, a + n, f.rsplit('/', 1)[-1]))
        self.libm = self.reach_libm(code, entries, exe, data, det) if nx else []
        code.sort()
        if not code:
            fail('the map gives no executable input section of the program\'s own objects')
        for (a, b), (c, _d) in zip(code, code[1:]):
            if a + len(b) > c:
                fail('program code sections overlap')
        self.ranges = [(a, a + len(b)) for a, b in code]
        funcs = [v for (nm, v, t) in det.symbols if t == STT_FUNC and self.in_code(v)]
        self.functions = sorted(nm for (nm, v, t) in det.symbols if t == STT_FUNC and self.in_code(v))
        mains = [v for (nm, v, t) in det.symbols if nm == 'main' and t == STT_FUNC and self.in_code(v)]
        if not mains:
            fail('no main function in the program\'s own code')
        self.main = mains[0]
        if nx:
            self.nx_entry = NX_ENTRY
        # (028) the data-word search reads the loaded image (relocated, for --nx-map) outside every executable
        # section; values outside the program's own code are dropped later
        self.prog = Program(self.segments, code, self.main, funcs, skip=[(lo, hi) for lo, hi, _off in exe],
                            tls=None if nx else base.tls)
        self.by_addr = {}
        for nm, v, t in det.symbols:
            if t in (STT_FUNC, STT_GNU_IFUNC) and nm:
                self.by_addr.setdefault(v, set()).add(nm)
        self.irelative = det.irelative
        objs = {nm: v for (nm, v, t) in det.symbols if t == STT_OBJECT}
        names = LIBC[LIBC_NAME]
        self.stdout = objs.get(names['stdout'], 0)
        self.stderr = objs.get(names['stderr'], 0)
        # Data: library code and library read-only data are left out (zero); the program's own sections and the
        # merged constant sections stay, and with translated libm functions all of libm's (their tables; 12 kB at most).
        drop = [(lo, hi) for lo, hi, _off in exe]
        keep = list(self.ranges)
        for name, a, n, f in entries:
            if is_program_file(f) or name.startswith(LIB_KEEP) or (
                    self.libm and LIBM in f and not name.startswith('.eh_frame')):
                keep.append((a, a + n))
            elif name.startswith(LIB_DROP):
                drop.append((a, a + n))
        self.data = []  # [(address, bytes)] of the segments with the left-out bytes zeroed
        for vaddr, _memsz, _flags, fbytes in self.segments:
            b = bytearray(fbytes)
            end = vaddr + len(b)
            for lo, hi in drop:
                lo2, hi2 = max(lo, vaddr), min(hi, end)
                if lo2 < hi2:
                    b[lo2 - vaddr:hi2 - vaddr] = bytes(hi2 - lo2)
            for lo, hi in keep:
                lo2, hi2 = max(lo, vaddr), min(hi, end)
                if lo2 < hi2:
                    b[lo2 - vaddr:hi2 - vaddr] = fbytes[lo2 - vaddr:hi2 - vaddr]
            self.data.append((vaddr, bytes(b)))

        self.notes = self.pointer_notes(img, entries, det) if nx else []

    def reach_libm(self, code, entries, exe, data, det):
        """(051) Adds to code the sections of newlib's libm.a that the program's own code branches to, and those that
        they branch to, but not where a wrapper has the function's name. Returns their address ranges."""
        names = {}
        for nm, v, t in det.symbols:
            if t == STT_FUNC:
                names.setdefault(v, set()).add(nm)
        members = []
        for _name, a, n, f in entries:
            if LIBM in f and n:
                members += [(a, a + n, off + a - lo, f) for lo, hi, off in exe if lo <= a and a + n <= hi]
        found, todo = [], list(code)
        while todo:
            at, body = todo.pop()
            for i in range(0, len(body) - 3, 4):
                ins = decode(int.from_bytes(body[i:i + 4], 'little'), at + i)
                if ins is None or ins.target is None or names.get(ins.target, set()) & self.lib_set:
                    continue
                for lo, hi, off, f in members:
                    if lo <= ins.target < hi and (lo, hi) not in found:
                        found.append((lo, hi))
                        self.code_files.append((lo, hi, f.rsplit('/', 1)[-1]))
                        todo.append((lo, bytes(data[off:off + hi - lo])))
                        code.append(todo[-1])
        return found

    def pointer_notes(self, img, entries, det):
        """(051) One line for each function that would stop the program when it is called through a pointer, although a
        direct call to it works: those of libm.a that no branch reaches, and those of LIB_NO_STUB. Their addresses are
        looked for in the program's relocated data and in its ADRP and ADD pairs."""
        libm = [(a, a + n) for _name, a, n, f in entries if LIBM in f and n]
        library = [(a, a + n) for name, a, n, f in entries if n and not is_program_file(f) and not name.startswith('.got')]
        names = {}
        for v, all_names in self.by_addr.items():
            if not self.in_code(v) and (all_names & LIB_NO_STUB or (
                    not all_names & self.lib_set and any(lo <= v < hi for lo, hi in libm))):
                names[v] = display_name(all_names)
        found = set(v for at, v in img.relocs if v in names and not any(lo <= at < hi for lo, hi in library))
        pages = {}
        for a, w in words_of(self.prog):
            if w & 0x9f000000 == 0x90000000:
                pages[w & 0x1f] = (a & ~0xfff) + (sext((((w >> 5) & 0x7ffff) << 2) | ((w >> 29) & 3), 21) << 12)
            elif w & 0xffc00000 == 0x91000000 and pages.get((w >> 5) & 0x1f, 0) + ((w >> 10) & 0xfff) in names:
                found.add(pages[(w >> 5) & 0x1f] + ((w >> 10) & 0xfff))
        return ['the program takes the address of %s, which works only when it is called by name: a call through a pointer '
                'to it stops' % n for n in sorted(names[v] for v in found)]

    def in_code(self, a):
        return any(lo <= a < hi for lo, hi in self.ranges)

    def word_at(self, a):
        for vaddr, _memsz, _flags, fbytes in self.segments:
            if vaddr <= a and a + 4 <= vaddr + len(fbytes):
                return struct.unpack_from('<I', fbytes, a - vaddr)[0]
        return None

    def names_at(self, t):
        """The symbols of the function at t; a .plt stub resolves through its .got slot and IRELATIVE relocation."""
        if any(lo <= t < hi for lo, hi in self.plt):
            w0, w1 = self.word_at(t), self.word_at(t + 4)
            if w0 is None or w1 is None or w0 & 0x9f00001f != 0x90000010 or w1 & 0xffc003ff != 0xf9400211:
                return set()  # not adrp x16 / ldr x17, [x16, #off]
            imm = sext((((w0 >> 5) & 0x7ffff) << 2) | ((w0 >> 29) & 3), 21) << 12
            got = ((t & ~0xfff) + imm + ((w1 >> 10) & 0xfff) * 8) & MASK64
            resolver = self.irelative.get(got)
            return set(self.by_addr.get(resolver, ())) if resolver is not None else set()
        return set(self.by_addr.get(t, ()))

    def calls(self):
        """{call address: wrapper name} for every direct branch from the program's code to outside it."""
        out = {}
        for a, w in words_of(self.prog):
            ins = decode(w, a)
            if ins is None or ins.target is None or self.in_code(ins.target):
                continue
            names = self.names_at(ins.target)
            if not names:
                fail('the branch at 0x%x goes to 0x%x, outside the program\'s code, where no function starts'
                     % (a, ins.target))
            hits = [n for n in names if n in self.lib_set]
            if not hits:
                raise PlainError('library function %s called at 0x%x is not replaced' % (display_name(names), a))
            out[a] = display_name(hits)
        return out

    def entries(self):
        """{address: wrapper name}: the replaced functions' addresses and their .plt stubs, for indirect calls."""
        out = {}
        for v, names in self.by_addr.items():
            hits = [n for n in names if n in self.lib_set - LIB_NO_STUB]
            if hits and not self.in_code(v):
                out[v] = display_name(hits)
        for lo, hi in self.plt:
            for t in range(lo, hi, 16):
                hits = [n for n in self.names_at(t) if n in self.lib_set]
                if hits:
                    out[t] = display_name(hits)
        return out


def display_name(names):
    """The shortest name that does not start with '_' (else the shortest name); ties in alphabetical order."""
    plain = [n for n in names if not n.startswith('_')]
    return min(plain or list(names), key=lambda n: (len(n), n))


def data_runs(data):
    """[(address, bytes)]: the runs of non-zero bytes, joined across gaps of fewer than DATA_GAP zero bytes."""
    runs = []
    for vaddr, b in data:
        i, n = 0, len(b)
        while i < n:
            while i < n and b[i] == 0:
                i += 1
            if i == n:
                break
            start = i
            last = i
            while i < n and i - last <= DATA_GAP:
                if b[i]:
                    last = i
                i += 1
            runs.append((vaddr + start, b[start:last + 1]))
            i = last + 1
    return runs


def generate_lib(lp, counting=False):
    """counting: False, True (--count) or 'words' (--count=words)."""
    calls = lp.calls()
    THREADS[0] = any(n in LIB_THREADS_SET for n in calls.values())
    try:
        return generate_lib_body(lp, calls, counting)
    finally:
        THREADS[0] = False


def tls_used(prog):
    """(031) Whether the program's code reads or writes TPIDR_EL0."""
    return any(w & 0xffdfffe0 == 0xd51bd040 for _a, w in words_of(prog))


def generate_lib_body(lp, calls, counting):
    prog = lp.prog
    chunks = chunks_of(prog)
    stubs = lp.entries()
    if not THREADS[0]:
        stubs = {a: n for a, n in stubs.items() if n not in LIB_THREADS_SET}
    count = Counting(lp, set(calls.values()) | set(stubs.values()), counting == 'words') if counting else None
    out = ['/* Generated by translator/recomp.py from an ARM64 program and its linker map: the program\'s own code;',
           ' * its C library calls go to the runtime (see docs/translator.md, "C library"). Do not edit. */',
           '/* Compiled after translator/runtime/guest.h (see docs/translator.md). */', '']
    if lp.nx_entry is not None:
        out[:2] = ['/* Generated by translator/recomp.py from a libnx program and its linker map, loaded at 0x%x: '
                   'the' % NX_BASE,
                   ' * program\'s own code; its libnx and C library calls go to the runtime (see docs/translator.md,',
                   ' * "libnx programs (024)"). Do not edit. */']
    if THREADS[0]:
        out += ['/* (031) A threaded program: the runtime must be built with RT_THREADS (docs/translator.md, "Threads',
                ' * (031)"). */', '#if !defined(RT_THREADS)',
                '#error "this program uses threads: define RT_THREADS before including translator/runtime/runtime.c"',
                '#endif', '']
    if count is not None:
        out += count.declarations()
    runs = data_runs(lp.data)
    total = sum(len(b) for _a, b in runs)
    out.append('static const unsigned char guest_bytes[%d] = {' % max(total, 1))
    blob = b''.join(b for _a, b in runs) or b'\0'
    for j in range(0, len(blob), 16):
        out.append('  ' + ', '.join('0x%02x' % c for c in blob[j:j + 16]) + ',')
    out.append('};')
    out.append('')
    out.append('static const rt_bytes guest_runs[%d] = {' % max(len(runs), 1))
    off = 0
    for a, b in runs:
        out.append('  { UINT64_C(0x%x), UINT64_C(0x%x), UINT64_C(0x%x) },' % (a, len(b), off))
        off += len(b)
    if not runs:
        out.append('  { UINT64_C(0), UINT64_C(0), UINT64_C(0) },')
    out.append('};')
    out.append('')
    out.append('static const rt_segment guest_segments[%d] = {' % len(prog.segments))
    for vaddr, memsz, flags, _fbytes in prog.segments:
        out.append('  { UINT64_C(0x%x), UINT64_C(0x%x), UINT64_C(0), 0, 0x%xu },' % (vaddr, memsz, flags))
    out.append('};')
    out.append('')

    # (051) A BL to a translated libm function calls its chunk at once. If PC is then not the return address (the function
    # went on in another chunk, or stops there), this chunk returns too, and rt_run goes on from PC.
    direct = [s for s, _e in chunks if any(lo <= s < hi for lo, hi in lp.libm)]
    out += ['static void chunk_%x(guest_cpu *cpu);' % s for s in direct] + ([''] if direct else [])

    def outside(ins, a):
        name = calls.get(a)
        if name is None and ins.link is not None and ins.target in direct:
            return 'cpu->pc = %s; chunk_%x(cpu); if (cpu->pc != %s) return;' % (
                cst(1, ins.target), ins.target, cst(1, ins.link))
        if name is None:
            return None
        call = '%s(cpu, %s);' % (wrapper_c(name), cst(1, a))
        return call if count is None else count.wrapper(name, call)
    emit_chunks(out, prog, chunks, outside, count)
    for name in sorted(set(stubs.values())):
        out.append('static void lib_%s(guest_cpu *cpu) /* %s reached by an indirect branch */' % (
            name.lstrip('_'), name))
        out.append('{')
        if count is not None:
            out.append('  rt_count_dispatches++;')
            out.append('  ' + count.wrapper(name, '%s(cpu, cpu->pc);' % wrapper_c(name)))
        else:
            out.append('  %s(cpu, cpu->pc);' % wrapper_c(name))
        out.append('  cpu->pc = cpu->x[30];')
        out.append('}')
        out.append('')
    table = sorted([(s, e, 'chunk_%x' % s) for s, e in chunks] +
                   [(a, a + 4, 'lib_%s' % n.lstrip('_')) for a, n in stubs.items()])
    start = lp.main
    if lp.nx_entry is not None:  # main(0, 0), as libnx's start-up calls it, without running that start-up
        out.append('static void nx_entry(guest_cpu *cpu) /* the start: main(0, 0) */')
        out.append('{')
        if count is not None:
            out.append('  rt_count_dispatches++;')
        out.append('  cpu->x[0] = 0;')
        out.append('  cpu->x[1] = 0;')
        out.append('  cpu->pc = %s;' % cst(1, lp.main))
        out.append('}')
        out.append('')
        table = sorted(table + [(lp.nx_entry, lp.nx_entry + 4, 'nx_entry')])
        start = lp.nx_entry
    out.append('static const rt_chunk guest_chunks[%d] = {' % len(table))
    for s, e, fn in table:
        out.append('  { UINT64_C(0x%x), UINT64_C(0x%x), %s },' % (s, e, fn))
    out.append('};')
    out.append('')
    out.append('static const rt_program guest_program = {')
    out.append('  guest_segments, %d, guest_runs, %d, guest_bytes, guest_chunks, %d,' % (
        len(prog.segments), len(runs), len(table)))
    out.append('  UINT64_C(0x%x), UINT64_C(0x%x), UINT64_C(0x%x)' % (start, lp.stdout, lp.stderr))
    out.append('};')
    out.append('')
    tls = prog.tls if tls_used(prog) else None
    if tls is not None:
        out.append('/* (031) The PT_TLS image: each thread\'s block is made from it (docs/translator.md, "Threads (031)"). */')
        out.append('static const rt_tls guest_tls = { UINT64_C(0x%x), UINT64_C(0x%x), UINT64_C(0x%x), UINT64_C(0x%x) };'
                   % tls)
        out.append('')
    out.append('int main(void)')
    out.append('{')
    out.append('  static guest_cpu cpu;')
    if tls is not None:
        out.append('  rt_set_tls(&guest_tls);')
    out.append('  rt_start(&cpu, &guest_program);')
    out.append('}')
    return ('\n'.join(out) + '\n').encode('ascii')


# ---------------------------------------------------------------------------------------------------------------
# libnx programs (ticket 024): with --nx-map, a position-independent devkitA64 ELF is loaded at NX_BASE with its RELR
# relocations applied, its own code is translated as with --map, and each libnx call goes to a wrapper in the runtime
# (docs/translator.md, "libnx programs (024)").

ET_DYN = 3
SHN_UNDEF, SHN_ABS = 0, 0xfff1
DT_NULL, DT_PLTRELSZ, DT_RELA, DT_RELASZ, DT_REL, DT_RELSZ, DT_JMPREL = 0, 2, 7, 8, 17, 18, 23
DT_RELRSZ, DT_RELR, DT_RELRENT = 35, 36, 37
NX_BASE = 0x10000000  # the load address: 64 KiB aligned, so the segments keep their alignment and adrp stays right
NX_ENTRY = NX_BASE - 0x10  # the generated start (main(0, 0)): an address below the image, where nothing else is
# The libnx wrapper list: exactly the libnx functions 005's hello world calls, then those 026's switch-breakout port
# calls (the framebuffer), then the two behind romfsInit and romfsExit (039). Each name goes to rt_nx_<name>.
NX_LIB = ['consoleInit', 'consoleUpdate', 'consoleExit', 'padConfigureInput', 'padInitializeWithMask', 'padUpdate',
          'appletMainLoop',
          'nwindowGetDefault', 'framebufferCreate', 'framebufferMakeLinear', 'framebufferBegin', 'framebufferEnd',
          'framebufferClose',
          'romfsMountSelf', 'romfsUnmount']
NX_SET = frozenset(NX_LIB)
# The SDL2 wrapper list: the SDL2 video and render functions 034's test program calls (tests/switch/sdlrender), then
# 035's render part 2 (tests/switch/sdlview), 036's surfaces (tests/switch/sdlsurface), 037's subsystems, time,
# events, joysticks and controllers (tests/switch/sdlinput), 038's audio (tests/switch/sdlaudio), 039's files, images
# and sounds (tests/switch/sdlfiles) and the two more that 040's Starfall calls.
# With --nx-map, each name goes to rt_sdl_<name> (translator/runtime/sdl.c); SDL2's
# own code is never translated.
SDL_LIB = ['SDL_Init', 'SDL_Quit', 'SDL_GetError',
           'SDL_CreateWindow', 'SDL_DestroyWindow',
           'SDL_CreateRenderer', 'SDL_DestroyRenderer',
           'SDL_CreateTexture', 'SDL_DestroyTexture', 'SDL_UpdateTexture', 'SDL_LockTexture', 'SDL_UnlockTexture',
           'SDL_SetTextureBlendMode', 'SDL_SetTextureAlphaMod',
           'SDL_SetRenderDrawColor', 'SDL_SetRenderDrawBlendMode', 'SDL_RenderClear', 'SDL_RenderFillRect',
           'SDL_RenderFillRects', 'SDL_RenderCopy', 'SDL_RenderPresent',
           'SDL_RenderCopyEx', 'SDL_SetTextureColorMod', 'SDL_QueryTexture',
           'SDL_RenderDrawPoint', 'SDL_RenderDrawPoints', 'SDL_RenderDrawLine', 'SDL_RenderDrawLines',
           'SDL_RenderDrawRect', 'SDL_RenderDrawRects',
           'SDL_RenderSetScale', 'SDL_RenderSetLogicalSize', 'SDL_RenderSetViewport', 'SDL_RenderSetClipRect',
           'SDL_SetRenderTarget', 'SDL_GetRendererOutputSize',
           'SDL_CreateRGBSurface', 'SDL_CreateRGBSurfaceWithFormat', 'SDL_FreeSurface',
           'SDL_LockSurface', 'SDL_UnlockSurface', 'SDL_FillRect', 'SDL_MapRGB', 'SDL_MapRGBA',
           'SDL_SetColorKey', 'SDL_SetSurfaceBlendMode', 'SDL_SetSurfaceAlphaMod', 'SDL_SetSurfaceColorMod',
           'SDL_UpperBlit', 'SDL_CreateTextureFromSurface',
           'SDL_InitSubSystem', 'SDL_QuitSubSystem', 'SDL_WasInit',
           'SDL_GetTicks', 'SDL_GetTicks64', 'SDL_GetPerformanceCounter', 'SDL_GetPerformanceFrequency', 'SDL_Delay',
           'SDL_PumpEvents', 'SDL_PollEvent', 'SDL_WaitEvent', 'SDL_WaitEventTimeout', 'SDL_PushEvent',
           'SDL_FlushEvent', 'SDL_EventState',
           'SDL_NumJoysticks', 'SDL_JoystickOpen', 'SDL_JoystickClose', 'SDL_JoystickUpdate',
           'SDL_JoystickGetAttached', 'SDL_JoystickInstanceID', 'SDL_JoystickName', 'SDL_JoystickGetAxis',
           'SDL_JoystickGetButton', 'SDL_JoystickNumAxes', 'SDL_JoystickNumButtons', 'SDL_JoystickNumHats',
           'SDL_JoystickEventState',
           'SDL_IsGameController', 'SDL_GameControllerOpen', 'SDL_GameControllerClose',
           'SDL_GameControllerGetAttached', 'SDL_GameControllerName', 'SDL_GameControllerGetJoystick',
           'SDL_GameControllerGetAxis', 'SDL_GameControllerGetButton', 'SDL_GameControllerFromInstanceID',
           'SDL_GetNumAudioDrivers', 'SDL_GetAudioDriver', 'SDL_GetCurrentAudioDriver', 'SDL_GetNumAudioDevices',
           'SDL_GetAudioDeviceName',
           'SDL_OpenAudio', 'SDL_OpenAudioDevice', 'SDL_CloseAudio', 'SDL_CloseAudioDevice',
           'SDL_GetAudioStatus', 'SDL_GetAudioDeviceStatus', 'SDL_PauseAudio', 'SDL_PauseAudioDevice',
           'SDL_LockAudio', 'SDL_LockAudioDevice', 'SDL_UnlockAudio', 'SDL_UnlockAudioDevice',
           'SDL_QueueAudio', 'SDL_GetQueuedAudioSize', 'SDL_ClearQueuedAudio',
           'SDL_MixAudio', 'SDL_MixAudioFormat',
           'SDL_RWFromFile', 'SDL_RWFromMem', 'SDL_RWFromConstMem', 'SDL_RWsize', 'SDL_RWseek', 'SDL_RWtell',
           'SDL_RWread', 'SDL_RWwrite', 'SDL_RWclose',
           'SDL_ReadU8', 'SDL_ReadLE16', 'SDL_ReadLE32', 'SDL_ReadLE64', 'SDL_ReadBE16', 'SDL_ReadBE32',
           'SDL_ReadBE64',
           'SDL_LoadFile', 'SDL_LoadFile_RW',
           'SDL_malloc', 'SDL_calloc', 'SDL_realloc', 'SDL_free',
           'SDL_GetBasePath', 'SDL_GetPrefPath',
           'SDL_LoadBMP_RW', 'SDL_ConvertSurface', 'SDL_ConvertSurfaceFormat', 'SDL_GetRGB', 'SDL_GetRGBA',
           'SDL_LoadWAV_RW', 'SDL_FreeWAV',
           'SDL_GetRenderDrawBlendMode', 'SDL_memset',
           'SDL_GetWindowSize', 'SDL_SetWindowSize', 'SDL_SetWindowFullscreen', 'SDL_GetWindowFlags',
           'SDL_GetNumDisplayModes', 'SDL_GetDisplayMode', 'SDL_GetCurrentDisplayMode', 'SDL_GetDesktopDisplayMode']
SDL_SET = frozenset(SDL_LIB)


class NxImage:
    """A libnx program's ELF as --nx-map loads it: the file's bytes with every RELR location relocated for NX_BASE
    (data), its PT_LOAD segments at their link address plus NX_BASE (segments, as read_elf gives them) and the
    relocated words (relocs: [(address plus NX_BASE, new value)])."""

    def __init__(self, data):
        if len(data) < 4 or data[:4] != b'\x7fELF':
            fail('not an ELF file')
        if len(data) < 64:
            fail('truncated ELF header')
        if data[4] != 2:
            fail('not a 64-bit ELF (EI_CLASS %d)' % data[4])
        if data[5] != 1:
            fail('not a little-endian ELF (EI_DATA %d)' % data[5])
        (e_type, e_machine, _version, _entry, e_phoff, e_shoff, _flags, _ehsize, e_phentsize, e_phnum, e_shentsize,
         e_shnum, _shstrndx) = struct.unpack_from('<HHIQQQIHHHHHH', data, 16)
        if e_machine != EM_AARCH64:
            fail('not an ARM64 ELF (e_machine %d)' % e_machine)
        if e_type != ET_DYN:
            fail('not a position-independent executable (e_type %d, ET_DYN needed with --nx-map)' % e_type)
        if e_phnum == 0:
            fail('no program headers')
        if e_phentsize != 56:
            fail('bad program header size %d' % e_phentsize)
        if e_phoff + e_phnum * 56 > len(data):
            fail('program headers past the end of the file')
        if e_shoff == 0 or e_shnum == 0:
            fail('no section headers')
        if e_shentsize != 64:
            fail('bad section header size %d' % e_shentsize)
        if e_shoff + e_shnum * 64 > len(data):
            fail('section headers past the end of the file')
        loads = []  # [(link address, memsz, flags, file offset, filesz)]
        dynamic = None
        for i in range(e_phnum):
            p_type, p_flags, p_offset, p_vaddr, _paddr, p_filesz, p_memsz, _align = struct.unpack_from(
                '<IIQQQQQQ', data, e_phoff + i * 56)
            if p_type == PT_INTERP:
                fail('has a PT_INTERP segment (dynamically linked)')
            if p_type == PT_TLS:
                fail('has a PT_TLS segment (thread-local storage is not supported)')
            if p_type == PT_DYNAMIC:
                if p_offset + p_filesz > len(data):
                    fail('the dynamic segment points past the end of the file')
                dynamic = (p_offset, p_filesz)
            if p_type != PT_LOAD:
                continue
            if p_filesz and p_offset + p_filesz > len(data):
                fail('segment %d points past the end of the file' % i)
            if p_filesz > p_memsz:
                fail('segment %d has a file size above its memory size' % i)
            if NX_BASE + p_vaddr + p_memsz > MASK64:
                fail('segment %d wraps the address space' % i)
            loads.append((p_vaddr, p_memsz, p_flags, p_offset, p_filesz))
        if not loads:
            fail('no PT_LOAD segment')
        self.loads = loads
        dyn = {}
        if dynamic is not None:
            off, size = dynamic
            for j in range(off, off + size - size % 16, 16):
                tag, val = struct.unpack_from('<qQ', data, j)
                if tag == DT_NULL:
                    break
                dyn.setdefault(tag, val)
        if dyn.get(DT_RELASZ, 0):
            fail('has RELA relocations (DT_RELASZ %d); only RELR relocations are supported' % dyn[DT_RELASZ])
        if DT_REL in dyn or dyn.get(DT_RELSZ, 0):
            fail('has REL relocations (DT_REL); only RELR relocations are supported')
        if DT_JMPREL in dyn or dyn.get(DT_PLTRELSZ, 0):
            fail('has PLT relocations (DT_JMPREL); only RELR relocations are supported')
        patched = bytearray(data)
        self.relocs = []
        if DT_RELR in dyn:
            if DT_RELRSZ not in dyn:
                fail('DT_RELR without DT_RELRSZ')
            if dyn.get(DT_RELRENT, 8) != 8:
                fail('bad DT_RELRENT %d' % dyn[DT_RELRENT])
            size = dyn[DT_RELRSZ]
            if size % 8:
                fail('bad DT_RELRSZ %d' % size)
            table = self.file_offset(dyn[DT_RELR], size, 'the RELR table')
            done = set()
            for loc in self.relr_locations(data, table, size):
                if loc in done:
                    fail('RELR relocates 0x%x twice' % loc)
                done.add(loc)
                off = self.file_offset(loc, 8, 'the RELR location 0x%x' % loc)
                v = (struct.unpack_from('<Q', patched, off)[0] + NX_BASE) & MASK64
                struct.pack_into('<Q', patched, off, v)  # guest words stay little-endian
                self.relocs.append((NX_BASE + loc, v))
        self.data = bytes(patched)
        self.segments = [(NX_BASE + va, memsz, flags, self.data[off:off + filesz])
                         for va, memsz, flags, off, filesz in loads]

    def file_offset(self, addr, size, what):
        """The file offset of [addr, addr + size) at link addresses: all of it in one segment's file bytes."""
        for va, _memsz, _flags, off, filesz in self.loads:
            if va <= addr and addr + size <= va + filesz:
                return off + addr - va
        fail('%s is outside every PT_LOAD segment\'s file bytes' % what)

    @staticmethod
    def relr_locations(data, table, size):
        """The locations of a RELR table (ELF gABI): an even entry is an address and relocates it; an odd entry is a
        bitmap whose bit i (1 to 63) relocates the (i - 1)th word after the last address entry's run."""
        where = None
        out = []
        for j in range(table, table + size, 8):
            e = struct.unpack_from('<Q', data, j)[0]
            if e & 1 == 0:
                if e & 7:
                    fail('RELR address 0x%x is not 8-byte aligned' % e)
                out.append(e)
                where = e + 8
            else:
                if where is None:
                    fail('the RELR table starts with a bitmap, before any address')
                for i in range(63):
                    if (e >> (i + 1)) & 1:
                        out.append(where + 8 * i)
                where += 8 * 63
        return out

    def details(self):
        """read_elf_details at the load address: allocated sections and defined symbols (but absolute ones) moved by
        NX_BASE; undefined symbols left out."""
        data = self.data
        det = read_elf_details(data)
        sections = [(nm, t, fl, a + NX_BASE if fl & SHF_ALLOC else a, n, off)
                    for (nm, t, fl, a, n, off) in det.sections]
        e_shoff, e_shnum = struct.unpack_from('<Q', data, 40)[0], struct.unpack_from('<H', data, 60)[0]
        raw = [struct.unpack_from('<IIQQQQIIQQ', data, e_shoff + i * 64) for i in range(e_shnum)]
        symbols = []
        for (_name, sh_type, _fl, _a, sh_offset, sh_size, sh_link, _info, _align, _entsize) in raw:
            if sh_type != SHT_SYMTAB:
                continue
            names = raw[sh_link][4]
            for j in range(sh_offset, sh_offset + sh_size - sh_size % 24, 24):
                st_name, st_info, _other, st_shndx, st_value = struct.unpack_from('<IBBHQ', data, j)
                if st_shndx == SHN_UNDEF:
                    continue
                symbols.append((cstr_at(data, names + st_name),
                                st_value if st_shndx == SHN_ABS else (st_value + NX_BASE) & MASK64, st_info & 0xf))
        irelative = {(a + NX_BASE) & MASK64: (r + NX_BASE) & MASK64 for a, r in det.irelative.items()}
        return ElfDetails(sections, symbols, irelative)

    def map_entries(self, text):
        """read_map's entries at the load address, only those inside allocated output sections (the debug sections
        are at address 0 too)."""
        alloc = {nm for (nm, _t, fl, _a, n, _off) in read_elf_details(self.data).sections if fl & SHF_ALLOC and n}
        return [(name, a + NX_BASE, n, f) for (name, a, n, f, out) in read_map(text, outputs=True) if out in alloc]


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


def regions_of(prog):
    """[(start, end)]: the functions as chunks_of cuts them (symbol to symbol or section end), before the split
    into chunks of at most CHUNK_WORDS words."""
    out = []
    for base, data in prog.code:
        end = base + len(data)
        cuts = [base] + [f for f in prog.funcs if base < f < end and f % 4 == 0] + [end]
        out += list(zip(cuts, cuts[1:]))
    return out


class Entries:
    """(028) The addresses where control can enter translated code from outside a chunk (docs/translator.md, "Entry
    points (028)"): chunk starts, function symbols, the program's start, the word after each BL and BLR, ADR values,
    ADRP+ADD pairs, aligned 8-byte data words, direct branches from another chunk, and every word of a function that
    holds a BR (its targets are not known: GCC's jump tables). Only addresses of translated words are kept."""

    def __init__(self, prog, chunks, decoded):
        words = set(a for a, _w, _i in decoded)
        chunk_of = {}
        for s, e in chunks:
            for a in range(s, e, 4):
                chunk_of[a] = s
        found = set(s for s, _e in chunks) | set(prog.funcs) | {prog.entry}
        word = {a: w for a, w, _i in decoded}
        ins_at = {a: ins for a, _w, ins in decoded}
        self.whole = 0
        for lo, hi in regions_of(prog):
            pages = {}
            keep = False
            for a in range(lo, hi, 4):
                w = word[a]
                ins = ins_at[a]
                if w & 0xfffffc1f == 0xd61f0000:  # BR
                    keep = True
                if w & 0x9f000000 == 0x10000000:  # ADR
                    found.add((a + sext((((w >> 5) & 0x7ffff) << 2) | ((w >> 29) & 3), 21)) & MASK64)
                elif w & 0x9f000000 == 0x90000000:  # ADRP: its page, for an ADD later in the function
                    v = ((a & ~0xfff) + (sext((((w >> 5) & 0x7ffff) << 2) | ((w >> 29) & 3), 21) << 12)) & MASK64
                    pages.setdefault(w & 0x1f, set()).add(v)
                elif w & 0xff800000 == 0x91000000:  # ADD (immediate), 64-bit, no flags (either shift)
                    for v in pages.get((w >> 5) & 0x1f, ()):
                        found.add((v + (((w >> 10) & 0xfff) << (12 if (w >> 22) & 1 else 0))) & MASK64)
                if ins is not None:
                    if ins.link is not None:
                        found.add(ins.link)
                    if ins.target is not None and ins.target in chunk_of and chunk_of[ins.target] != chunk_of[a]:
                        found.add(ins.target)
            if keep:
                self.whole += 1
                found.update(range(lo, hi, 4))
        for vaddr, b in prog.scan:
            for off in range((-vaddr) % 8, len(b) - 7, 8):
                a = vaddr + off
                if any(s <= a < e for s, e in prog.skip):
                    continue
                v = struct.unpack_from('<Q', b, off)[0]
                if v in words:
                    found.add(v)
        self.addrs = frozenset(a for a in found if a in words)


# (028) Locals, flag liveness and the arena (docs/translator.md, "Locals and flags (028)"). decode() writes guest state
# as cpu->x[n], cpu->sp and cpu->nf..vf; emit_chunk turns them into C locals of the chunk function, loaded at its
# entry and written back to cpu before it returns and around every call that receives cpu.
FLAGS = ('nf', 'zf', 'cf', 'vf')
ALL_FLAGS = frozenset(FLAGS)
FLAG_READ = re.compile(r'cpu->([nzcv]f)\b(?!\s*=[^=])')
FLAG_SET = re.compile(r'cpu->[nzcv]f\s*=[^=]')
FLAG_WRITER = re.compile(r'\b(g_adc64|g_adc32|g_nz64|g_nz32|g_setnzcv)\(cpu, ')
CPU_ARG = re.compile(r'\bcpu\b(?!->)')
REG_X = re.compile(r'cpu->x\[(\d+)\]')
MEM_HELPER = re.compile(r'\bg_(ld|st)(8|16|32|64)\(')
LOCAL_X = re.compile(r'\bx(\d+)\b')
LOCAL_SET = re.compile(r'\b(x\d+|xsp|[nzcv]f) = |&([nzcv]f)\b')
WB = '@WB@'  # placeholder: write the locals the chunk changes back to cpu
RL = '@RL@'  # placeholder: load every local again from cpu
EXIT = -1    # successor: leaves the chunk (all flags live)


def leave(expr):
    return '{ %s cpu->pc = %s; return; }' % (WB, expr)


def localize(stmt):
    stmt = REG_X.sub(r'x\1', stmt)
    stmt = stmt.replace('cpu->sp', 'xsp')
    stmt = re.sub(r'cpu->([nzcv]f)\b', r'\1', stmt)
    return MEM_HELPER.sub(r'g_\1\2m(mem, mem_lo, mem_n, ', stmt)


def emit_chunk(out, decoded, i, start, end, entries, outside=None, count=None):
    """Appends the C function of chunk [start, end) whose first word is decoded[i]. entries (an Entries' addrs) are
    the words control can enter at from outside the chunk: only they get a case in the switch. outside(ins, a),
    when given, returns the statements for a direct branch whose target is not translated code (023: a library
    call). count, a Counting, adds its counters (--count, ticket 027)."""
    words = decoded[i:i + (end - start) // 4]
    index = {a: k for k, (a, _w, _ins) in enumerate(words)}
    cases = [a for a, _w, _ins in words if a in entries]
    labels = set(cases)
    # Each word's statements (still on cpu->...), successors, and the flags it reads and writes.
    items = []
    for k, (a, w, ins) in enumerate(words):
        nxt = [k + 1 if k + 1 < len(words) else EXIT]
        if ins is None:
            items.append((['rt_unsupported(UINT64_C(0x%x), 0x%08xu);' % (a, w)], [], set(), set(), False))
            continue
        stmts = []
        call = False
        for x in ins.code:  # a call that receives cpu (rt_syscall) sees the guest state in cpu, and may change it
            if not x:
                continue
            x = x if count is None else count.helpers(x)
            if CPU_ARG.search(FLAG_WRITER.sub('', x)):
                stmts += [WB, x, RL]
                call = True
            else:
                stmts.append(x)
        succ = list(nxt)
        if ins.indirect is not None:
            stmts = ['uint64_t t = %s;' % ins.indirect]
            if ins.link is not None:
                stmts.append('cpu->x[30] = %s;' % cst(1, ins.link))
            stmts += [WB, 'cpu->pc = t;', 'return;']
            succ = [EXIT]
        elif ins.target is not None and outside is not None and outside(ins, a) is not None:
            wcall = [WB, outside(ins, a), RL]
            call = True
            if ins.link is not None:  # BL: the wrapper returns to x30, which is the next word
                stmts.append('cpu->x[30] = %s;' % cst(1, ins.link))
                if start <= ins.link < end:
                    ret, rsucc = 'goto L_%x;' % ins.link, index[ins.link]
                    labels.add(ins.link)
                else:
                    ret, rsucc = leave(cst(1, ins.link)), EXIT
            else:  # B and the conditional branches: a tail call, back to the caller's x30
                ret, rsucc = leave('cpu->x[30]'), EXIT
            if ins.cond is None:
                stmts += wcall + [ret]
                succ = [rsucc]
            else:
                stmts += ['if (%s) {' % ins.cond] + wcall + [ret, '}']
                succ = nxt + [rsucc]
        elif ins.target is not None:
            if ins.link is not None:  # BL
                stmts.append('cpu->x[30] = %s;' % cst(1, ins.link))
            if start <= ins.target < end:
                jump, jsucc = 'goto L_%x;' % ins.target, index[ins.target]
                labels.add(ins.target)
            else:
                jump, jsucc = leave(cst(1, ins.target)), EXIT
            if ins.cond is None:
                stmts.append(jump)
                succ = [jsucc]
            else:
                stmts += ['if (%s)' % ins.cond, '  ' + jump]
                succ = nxt + [jsucc]
        text = ' '.join(stmts) + ' ' + (ins.cond or '')
        reads = set(FLAG_READ.findall(FLAG_WRITER.sub('', text)))
        writes = ALL_FLAGS if FLAG_WRITER.search(text) or FLAG_SET.search(text) else set()
        items.append((stmts, succ, reads | (ALL_FLAGS if call else set()), writes, call))
    # Flag liveness, per flag, backward to a fixed point: all four are live where the chunk is left and at calls.
    live_in = [set() for _ in items]
    changed = True
    while changed:
        changed = False
        for k in range(len(items) - 1, -1, -1):
            _st, succ, uses, defs, _c = items[k]
            lo = set()
            for s in succ:
                lo |= ALL_FLAGS if s == EXIT else live_in[s]
            li = uses | (lo - defs)
            if li != live_in[k]:
                live_in[k] = li
                changed = True
    bodies = []
    for k, (stmts, succ, _u, _d, _c) in enumerate(items):
        lo = set()
        for s in succ:
            lo |= ALL_FLAGS if s == EXIT else live_in[s]
        ptrs = ', '.join('&' + f if f in lo else '0' for f in FLAGS)
        bodies.append([localize(FLAG_WRITER.sub(lambda m: '%s(%s, ' % (m.group(1), ptrs), x))
                       if x not in (WB, RL) else x for x in stmts])
    # The locals: those the statements use, loaded at entry; those they set, written back at exits and calls.
    used_x, set_x, used_f, set_f = set(), set(), set(), set()
    sp = sp_set = mem = False
    for st in bodies:
        for x in st:
            if x in (WB, RL):
                continue
            used_x.update(int(n) for n in LOCAL_X.findall(x))
            sp = sp or bool(re.search(r'\bxsp\b', x))
            used_f.update(re.findall(r'\b([nzcv]f)\b', x))
            mem = mem or 'mem_lo' in x
            for m in LOCAL_SET.finditer(x):
                v = m.group(1) or m.group(2)
                if v == 'xsp':
                    sp_set = True
                elif v[0] == 'x':
                    set_x.add(int(v[1:]))
                else:
                    set_f.add(v)
    wb = ' '.join(['cpu->x[%d] = x%d;' % (n, n) for n in sorted(set_x)] + (['cpu->sp = xsp;'] if sp_set else []) +
                  ['cpu->%s = %s;' % (f, f) for f in FLAGS if f in set_f])
    rl = ' '.join(['x%d = cpu->x[%d];' % (n, n) for n in sorted(used_x)] + (['xsp = cpu->sp;'] if sp else []) +
                  ['%s = cpu->%s;' % (f, f) for f in FLAGS if f in used_f])

    def fill(x):
        return x.replace(WB, wb).replace(RL, rl).replace('{  cpu->pc', '{ cpu->pc')
    out.append('static void chunk_%x(guest_cpu *cpu)' % start)
    out.append('{')
    for n in sorted(used_x):
        out.append('  uint64_t x%d = cpu->x[%d];' % (n, n))
    if sp:
        out.append('  uint64_t xsp = cpu->sp;')
    for f in FLAGS:
        if f in used_f:
            out.append('  uint32_t %s = cpu->%s;' % (f, f))
    if mem:
        out.append('  unsigned char *const mem = rt_mem;')
        out.append('  const uint64_t mem_lo = rt_mem_start, mem_n = rt_mem_size;')
    if count is not None:
        out.append('  rt_count_dispatches++;%s' % count.chunk(start))
    out.append('  switch (cpu->pc) {')
    for a in cases:
        out.append('  case UINT64_C(0x%x): goto L_%x;' % (a, a))
    out.append('  default: rt_stop_dispatch(cpu->pc);')
    out.append('  }')
    # (031) In a threaded program, a compiler barrier at every backward-branch target: a loop's plain guest loads are
    # read again on each turn, so a spin-wait on a flag another thread sets ends (docs/translator.md, "Threads (031)").
    loops = set()
    if THREADS[0]:
        loops = set(ins.target for a, _w, ins in words
                    if ins is not None and ins.target is not None and start <= ins.target <= a and
                    (outside is None or outside(ins, a) is None))
    for (a, w, ins), stmts in zip(words, bodies):
        out.append('  /* %x: %08x  %s */' % (a, w, ins.text if ins else '(unsupported)'))
        if a in labels:
            out.append('L_%x:' % a)
        if a in loops:
            out.append('  __atomic_signal_fence(__ATOMIC_SEQ_CST);')
        if count is not None:  # every word: exact whatever word the chunk is entered at
            out.append('  rt_guest_insns[%d]++;%s' % (count.object_of(start), count.word(a)))
        if ins is None:
            out.append('  ' + stmts[0])
            continue
        stmts = [y for y in (fill(x).strip() for x in stmts) if y]
        if not stmts:
            out.append('  ;')
        else:
            out.append('  {')
            out.extend('    ' + y for y in stmts)
            out.append('  }')
    if wb:
        out.append('  ' + wb)
    out.append('  cpu->pc = UINT64_C(0x%x);' % end)
    out.append('}')
    out.append('')


def emit_chunks(out, prog, chunks, outside=None, count=None):
    decoded = [(a, w, decode(w, a)) for a, w in words_of(prog)]
    entries = Entries(prog, chunks, decoded).addrs
    i = 0
    for start, end in chunks:
        while decoded[i][0] != start:
            i += 1
        emit_chunk(out, decoded, i, start, end, entries, outside, count)


# ---------------------------------------------------------------------------------------------------------------
# Counting (ticket 027): with --count, the generated C also counts, in variables it defines (declared in
# translator/runtime/guest.h): the guest instructions run, one counter per object file of the map (rt_guest_insns,
# incremented at every L_<addr> label, so a chunk entered mid-way after a call or an indirect branch is still exact);
# the chunks dispatched by rt_run (rt_count_dispatches, at each chunk, stub and entry function); the calls to each
# runtime wrapper and out-of-line helper (rt_count_calls); and the bytes passed to memset and memcpy. The generated
# C then defines RT_COUNTING. Without --count nothing of this is emitted.

COUNT_HELPER = re.compile(r'\b(rt_(?:f|icvtf_|v_|syscall)\w*)\(')  # the out-of-line helpers the code calls


def c_string(text):
    return '"%s"' % ''.join(c if c.isalnum() or c in '._+-/ ' else '\\%03o' % ord(c) for c in text)


class Counting:
    def __init__(self, lp, wrappers, words=False):
        self.words = None
        if words:  # --count=words (028): one counter per guest word and per chunk, for tools/expansion.py
            self.words = {a: i for i, (a, _w) in enumerate(words_of(lp.prog))}
            self.chunks = {s: i for i, (s, _e) in enumerate(chunks_of(lp.prog))}
        self.files = sorted(lp.code_files)
        self.objects = sorted(set(f for _a, _b, f in self.files))
        helpers = set()
        for a, w in words_of(lp.prog):
            ins = decode(w, a)
            if ins is not None:
                for s in ins.code:
                    helpers.update(COUNT_HELPER.findall(s or ''))
        self.calls = sorted(helpers | set(wrapper_c(n) for n in wrappers))
        self.index = {n: i for i, n in enumerate(self.calls)}

    def object_of(self, a):
        for lo, hi, f in self.files:
            if lo <= a < hi:
                return self.objects.index(f)
        fail('no object file of the map holds 0x%x' % a)

    def helpers(self, stmt):
        """The statement with each helper call counted: rt_x(...) becomes (rt_count_calls[i]++, rt_x)(...), so a
        call made only on one side of a condition is counted only when it is made."""
        return COUNT_HELPER.sub(lambda m: '(rt_count_calls[%d]++, %s)(' % (self.index[m.group(1)], m.group(1)), stmt)

    def word(self, a):
        return '' if self.words is None else ' rt_count_word[%d]++;' % self.words[a]

    def chunk(self, start):
        return '' if self.words is None else ' rt_count_chunk[%d]++;' % self.chunks[start]

    def wrapper(self, name, call):
        """The statements for a wrapper call, counted."""
        c = wrapper_c(name)
        pre = 'rt_count_calls[%d]++; ' % self.index[c]
        if c in ('rt_c_memset', 'rt_c_memcpy'):
            pre += '%s_bytes += cpu->x[2]; ' % c.replace('rt_c_', 'rt_count_')
        return pre + call

    def declarations(self):
        n, m = len(self.objects), len(self.calls)
        out = ['#define RT_COUNTING 1 /* recomp.py --count (ticket 027; docs/translator.md, "Counting (027)") */',
               'uint64_t rt_guest_insns[%d];' % n,
               'const char *const rt_count_objects[%d] = {%s};' % (n, ', '.join(c_string(f) for f in self.objects)),
               'const unsigned rt_count_nobjects = %d;' % n,
               'uint64_t rt_count_calls[%d];' % max(m, 1),
               'const char *const rt_count_call_names[%d] = {%s};' % (
                   max(m, 1), ', '.join(c_string(f) for f in self.calls) or '""'),
               'const unsigned rt_count_ncalls = %d;' % m,
               'uint64_t rt_count_dispatches, rt_count_memset_bytes, rt_count_memcpy_bytes;', '']
        if self.words is not None:
            out += ['/* --count=words (028): runs of each guest word, dispatches of each chunk (tools/expansion.py) */',
                    '#define RT_COUNT_WORDS 1',
                    'uint64_t rt_count_word[%d];' % len(self.words),
                    'const uint64_t rt_count_word_addr[%d] = {' % len(self.words)]
            out += ['  UINT64_C(0x%x),' % a for a in sorted(self.words)]
            out += ['};', 'const unsigned rt_count_nwords = %d;' % len(self.words),
                    'uint64_t rt_count_chunk[%d];' % len(self.chunks),
                    'const uint64_t rt_count_chunk_addr[%d] = {' % len(self.chunks)]
            out += ['  UINT64_C(0x%x),' % a for a in sorted(self.chunks)]
            out += ['};', 'const unsigned rt_count_nchunks = %d;' % len(self.chunks), '']
        return out


def generate(prog):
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
    emit_chunks(out, prog, chunks)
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
    decoded = []
    for a, w in words_of(prog):
        ins = decode(w, a)
        decoded.append((a, w, ins))
        if ins is None:
            unsupported += 1
        else:
            kinds.add('%s %s %s' % (ins.name, ins.width, ins.form))
    ent = Entries(prog, chunks_of(prog), decoded)
    return ''.join(k + '\n' for k in sorted(kinds)) + 'entries: %d of %d words\nfunctions kept whole: %d\n' % (
        len(ent.addrs), len(decoded), ent.whole) + 'unsupported: %d\n' % unsupported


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


USAGE = ('usage: recomp.py [--count|--count=words] <in.elf> <out.c> [--map|--nx-map <map>] | --stats <in.elf> [--map|--nx-map <map>] | '
         '--vector-list | --lib-list | --nx-list | --sdl-list | --functions <in.elf> --map|--nx-map <map> | '
         '--lib-calls <in.elf> --map|--nx-map <map> | --relocs <in.elf> | --raw <in.bin> <hex base> <out.c>')


def read_text(path):
    with open(path, 'rb') as f:
        return f.read().decode('latin-1')


def lib_program(elf, mapfile, nx=False):
    NX_MODE[0] = nx
    return LibProgram(read_file(elf), read_text(mapfile), nx)


def run(argv):
    args = argv[1:]
    mapfile = None
    nx = False
    if len(args) >= 2 and args[-2] in ('--map', '--nx-map'):
        mapfile = args[-1]
        nx = args[-2] == '--nx-map'
        args = args[:-2]
    counting = 'words' if '--count=words' in args else '--count' in args
    if counting:
        args = [a for a in args if a not in ('--count', '--count=words')]
        if mapfile is None or len(args) != 2 or args[0].startswith('--'):
            fail(USAGE)  # --count is for a translation with --map or --nx-map only
    if args == ['--vector-list'] and mapfile is None:
        sys.stdout.write(''.join(e + '\n' for e in VECTOR_LIST))
    elif args == ['--lib-list'] and mapfile is None:
        sys.stdout.write(''.join(e + '\n' for e in LIB_LIST))
    elif args == ['--nx-list'] and mapfile is None:
        sys.stdout.write(''.join(e + '\n' for e in NX_LIB))
    elif args == ['--sdl-list'] and mapfile is None:
        sys.stdout.write(''.join(e + '\n' for e in SDL_LIB))
    elif len(args) == 2 and args[0] == '--relocs' and mapfile is None:
        img = NxImage(read_file(args[1]))
        sys.stdout.write(''.join('%016x %016x\n' % (a, v) for a, v in sorted(img.relocs)))
    elif len(args) == 2 and args[0] == '--stats':
        prog = lib_program(args[1], mapfile, nx).prog if mapfile is not None else read_elf(read_file(args[1]))
        sys.stdout.write(stats(prog))
    elif len(args) == 2 and args[0] == '--functions' and mapfile is not None:
        sys.stdout.write(''.join(n + '\n' for n in lib_program(args[1], mapfile, nx).functions))
    elif len(args) == 2 and args[0] == '--lib-calls' and mapfile is not None:
        names = sorted(set(lib_program(args[1], mapfile, nx).calls().values()))
        sys.stdout.write(''.join(n + '\n' for n in names))
    elif len(args) == 4 and args[0] == '--raw' and mapfile is None:
        try:
            base = int(args[2], 16)
        except ValueError:
            fail('bad base address %r' % args[2])
        write_atomic(args[3], generate(raw_program(read_file(args[1]), base)))
    elif len(args) == 2 and not args[0].startswith('--'):
        if mapfile is not None:
            lp = lib_program(args[0], mapfile, nx)
            write_atomic(args[1], generate_lib(lp, counting))
            for note in lp.notes:
                print('recomp: note: %s' % note, file=sys.stderr)
        else:
            write_atomic(args[1], generate(read_elf(read_file(args[0]))))
    else:
        fail(USAGE)


def main(argv):
    subject = argv[2] if len(argv) > 2 and argv[1].startswith('--') else (argv[1] if len(argv) > 1 else 'recomp')
    try:
        run(argv)
    except PlainError as e:
        print('recomp: %s' % e, file=sys.stderr)
        return 2
    except RecompError as e:
        print('recomp: %s: %s' % (subject, e), file=sys.stderr)
        return 2
    except Exception as e:  # any other failure is still one clean line, never a traceback
        print('recomp: %s: %s: %s' % (subject, type(e).__name__, e), file=sys.stderr)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
