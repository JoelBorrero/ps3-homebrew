#!/usr/bin/env python3
"""fpgen: writes a random differential test of the translator's floating point and vector list (written for this
project; see docs/translator.md, "Floating point and vectors").

  python3 tests/translator/fpgen.py <seed> <out.S>

The program runs, for every scalar FP instruction kind of ticket 022 in single and double precision and for every
entry of the vector list (translator/recomp.py --vector-list), CASES random cases. Each operand comes, with equal
chance, from a list of special values (zeros, infinities, extreme normals and subnormals, quiet and signalling NaNs
with payloads, halfway cases, conversion boundaries) or from random bits. The operands are a table in .data: each
case is 64 bytes, loaded into q0 (the destination's old value, so the zeroing of the upper bits shows), q1, q2 and
q3; integer operands are the low 64 bits of q1. Every result is printed in hex (both halves of a V register), and
every compare as NZCV, with the macros of print.inc. Build and run it like the other assembly tests:

  aarch64-linux-gnu-gcc -nostdlib -static -no-pie -Wl,--build-id=none -I tests/translator -o fpgen.elf out.S

The output depends only on the seed. Python 3 standard library only.
"""
import random
import struct
import sys

CASES = 20

SPECIAL_D = [
    0x0000000000000000, 0x8000000000000000, 0x7ff0000000000000, 0xfff0000000000000, 0x7fefffffffffffff,
    0xffefffffffffffff, 0x0010000000000000, 0x8010000000000000, 0x0000000000000001, 0x8000000000000001,
    0x000fffffffffffff, 0x7ff8000000000000, 0x7ff8000000000123, 0xfff800000000abcd, 0x7ff0000000000456,
    0xfff4000000000789, 0x3fe0000000000000, 0x3ff8000000000000, 0x4004000000000000, 0xc004000000000000,
    0xbfd999999999999a, 0x3ff0000000000000, 0xbff0000000000000, 0x43e0000000000000, 0xc3e0000000000000,
    0x43f0000000000000, 0x41e0000000000000, 0xc1e0000000000000, 0x41f0000000000000, 0x41effffffff00000,
    0x43dfffffffffffff, 0x432fffffffffffff, 0x4330000000000001, 0x3fdfffffffffffff,
]
SPECIAL_S = [
    0x00000000, 0x80000000, 0x7f800000, 0xff800000, 0x7f7fffff, 0xff7fffff, 0x00800000, 0x80800000, 0x00000001,
    0x80000001, 0x007fffff, 0x7fc00000, 0x7fc00123, 0xffc0abcd, 0x7f800456, 0xffa00789, 0x3f000000, 0x3fc00000,
    0x40200000, 0xc0200000, 0xbecccccd, 0x3f800000, 0xbf800000, 0x5f000000, 0xdf000000, 0x5f800000, 0x4f000000,
    0xcf000000, 0x4f800000, 0x4b7fffff, 0x4b000001, 0x3effffff,
]
SPECIAL_I = [
    0, 1, 0xffffffffffffffff, 0x7fffffffffffffff, 0x8000000000000000, 0xffffffff, 0x80000000, 0x7fffffff,
    0x0020000000000001, 0x0020000000000003, 0x1000001000000001, 0x8000008000000001, 0xfffffe8000000001,
    0x0000000001000001, 0x0000000081000001, 0x00000000ffffff81, 0xffffffff80000001,
]
SPECIAL_32 = [0, 1, 0x7fffffff, 0x80000000, 0xffffffff, 0x80000001, 0x7ffffffe]
SPECIAL_8 = [0, 1, 0x7f, 0x80, 0xff, 0xfe]
COND = ['eq', 'ne', 'cs', 'cc', 'mi', 'pl', 'vs', 'vc', 'hi', 'ls', 'ge', 'lt', 'gt', 'le']


class Gen:
    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.data = []   # 64-byte cases, as bytes
        self.code = []
        self.n = 0

    def fp(self, sz, toint=False):
        """An S or D value: half from the specials, half random bits (for conversions to integers, half of the
        random values have an exponent in the integer range)."""
        r = self.rng
        if r.random() < 0.5:
            return r.choice(SPECIAL_S if sz == 's' else SPECIAL_D)
        bits = 32 if sz == 's' else 64
        v = r.getrandbits(bits)
        if toint and r.random() < 0.5:
            fb, bias = (23, 127) if sz == 's' else (52, 1023)
            e = bias + r.randrange(-3, 70)
            v = (v & ~(((1 << (bits - fb - 1)) - 1) << fb)) | (e << fb)
        return v

    def integer(self):
        r = self.rng
        if r.random() < 0.5:
            return r.choice(SPECIAL_I)
        return r.getrandbits(64) >> r.randrange(64)

    def lanes(self, esize):
        r = self.rng
        out = 0
        for i in range(128 // esize):
            if esize == 8:
                x = r.choice(SPECIAL_8) if r.random() < 0.5 else r.getrandbits(8)
            elif self.fplanes:
                x = self.fp('s')
            else:
                x = r.choice(SPECIAL_32) if r.random() < 0.5 else r.getrandbits(32)
            out |= x << (i * esize)
        return out

    def scalar(self, sz, toint=False):
        """A 128-bit operand whose low S or D bits are the value and the rest random."""
        bits = 32 if sz == 's' else 64
        return (self.rng.getrandbits(128) & ~((1 << bits) - 1)) | self.fp(sz, toint)

    def table(self, rows):
        label = '.Lt%d' % len(self.data)
        self.data.append((label, rows))
        return label

    def loop(self, tag, rows, body, prints):
        """One loop over len(rows) cases: q0..q3 (and x14 from q1's low 64 bits) are loaded, then body runs, then
        each print in prints: ('q', 'label') prints v0 as two lines, 'q1' and 'q2' v1 and v2; ('x', 'label') prints x13; ('f', 'label')
        prints NZCV (it must come straight after the body)."""
        t = self.table(rows)
        self.n += 1
        c = self.code
        c += ['        // %s' % tag,
              '        adrp    x19, %s' % t, '        add     x19, x19, :lo12:%s' % t,
              '        mov     x20, #%d' % len(rows),
              '.Ll%d:' % self.n,
              '        ldp     q0, q1, [x19]', '        ldp     q2, q3, [x19, #32]', '        fmov    x14, d1']
        c += ['        ' + b for b in body]
        for kind, label in prints:
            if kind == 'f':
                c.append('        CHECKF  "%s", xzr' % label)
            elif kind == 'x':
                c.append('        CHECK   "%s", x13' % label)
            else:
                v = kind[1:] or '0'
                c += ['        fmov    x13, d%s' % v, '        CHECK   "%s", x13' % label,
                      '        fmov    x13, v%s.d[1]' % v, '        CHECK   "%s+", x13' % label]
        c += ['        add     x19, x19, #64', '        subs    x20, x20, #1', '        b.ne    .Ll%d' % self.n]

    def rows(self, make):
        out = []
        for _ in range(CASES):
            q = make()
            q = list(q) + [self.rng.getrandbits(128) for _ in range(4 - len(q))]
            out.append(q)
        return out

    # ---- scalar kinds
    def scalar_kinds(self):
        r = self.rng
        for sz in 'sd':
            bits = 32 if sz == 's' else 64
            garbage = lambda: r.getrandbits(128)
            two = lambda: self.rows(lambda: [garbage(), self.scalar(sz), self.scalar(sz)])
            for op in ['fadd', 'fsub', 'fmul', 'fdiv', 'fnmul', 'fmax', 'fmin', 'fmaxnm', 'fminnm']:
                self.loop('%s %s' % (op, sz), two(), ['%s %s0, %s1, %s2' % (op, sz, sz, sz)], [('q', '%s.%s' % (op, sz))])
            for op in ['fmadd', 'fmsub', 'fnmadd', 'fnmsub']:
                def three():
                    n, m = self.scalar(sz), self.scalar(sz)
                    a = self.scalar(sz)
                    if r.random() < 0.25:  # near cancellation: a = -(n*m) rounded, or the product exactly
                        a = (a & ~((1 << bits) - 1)) | neg_product(n & ((1 << bits) - 1), m & ((1 << bits) - 1), sz)
                    return [garbage(), n, m, a]
                self.loop('%s %s' % (op, sz), self.rows(three), ['%s %s0, %s1, %s2, %s3' % (op, sz, sz, sz, sz)],
                          [('q', '%s.%s' % (op, sz))])
            one = lambda toint=False: self.rows(lambda: [garbage(), self.scalar(sz, toint)])
            for op in ['fabs', 'fneg', 'fsqrt', 'fmov', 'frintn', 'frinta', 'frintp', 'frintm', 'frintz', 'frintx',
                       'frinti']:
                self.loop('%s %s' % (op, sz), one(op.startswith('frint')), ['%s %s0, %s1' % (op, sz, sz)],
                          [('q', '%s.%s' % (op, sz))])
            other = 'd' if sz == 's' else 's'
            self.loop('fcvt %s' % sz, one(), ['fcvt %s0, %s1' % (other, sz)], [('q', 'fcvt.%s' % sz)])
            for op in ['fcmp', 'fcmpe']:
                self.loop('%s %s' % (op, sz), two(), ['%s %s1, %s2' % (op, sz, sz)], [('f', '%s.%s' % (op, sz))])
                self.loop('%s %s #0' % (op, sz), one(), ['%s %s1, #0.0' % (op, sz)], [('f', '%s0.%s' % (op, sz))])
            for op in ['fccmp', 'fccmpe']:
                for _ in range(2):
                    cond, nzcv = r.choice(COND), r.randrange(16)
                    self.loop('%s %s' % (op, sz), self.rows(lambda: [garbage(), r.randrange(16), self.scalar(sz),
                                                                     self.scalar(sz)]),
                              ['cmp w14, #8', '%s %s2, %s3, #%d, %s' % (op, sz, sz, nzcv, cond)],
                              [('f', '%s.%s.%s' % (op, sz, cond))])
            for _ in range(2):
                cond = r.choice(COND)
                self.loop('fcsel %s' % sz, self.rows(lambda: [garbage(), r.randrange(16), self.scalar(sz),
                                                              self.scalar(sz)]),
                          ['cmp w14, #8', 'fcsel %s0, %s2, %s3, %s' % (sz, sz, sz, cond)], [('q', 'fcsel.%s.%s' % (sz, cond))])
            for op in ['fcvtns', 'fcvtnu', 'fcvtas', 'fcvtau', 'fcvtps', 'fcvtpu', 'fcvtms', 'fcvtmu', 'fcvtzs',
                       'fcvtzu']:
                for g in 'wx':
                    self.loop('%s %s %s' % (op, g, sz), one(True), ['%s %s13, %s1' % (op, g, sz)],
                              [('x', '%s.%s.%s' % (op, g, sz))])
            for op in ['fcvtzs', 'fcvtzu']:
                for g in 'wx':
                    top = 32 if g == 'w' else 64
                    for fb in sorted({1, top, r.randrange(2, top)}):
                        self.loop('%s %s %s #%d' % (op, g, sz, fb), one(True), ['%s %s13, %s1, #%d' % (op, g, sz, fb)],
                                  [('x', '%s.%s.%s.%d' % (op, g, sz, fb))])
            for op in ['scvtf', 'ucvtf']:
                for g in 'wx':
                    ints = lambda: self.rows(lambda: [garbage(), self.integer()])
                    self.loop('%s %s %s' % (op, sz, g), ints(), ['%s %s0, %s14' % (op, sz, g)],
                              [('q', '%s.%s.%s' % (op, sz, g))])
                    top = 32 if g == 'w' else 64
                    for fb in sorted({1, top, r.randrange(2, top)}):
                        self.loop('%s %s %s #%d' % (op, sz, g, fb), ints(), ['%s %s0, %s14, #%d' % (op, sz, g, fb)],
                                  [('q', '%s.%s.%s.%d' % (op, sz, g, fb))])
            # FMOV (immediate): straight-line, imm8 in the encoding
            for imm8 in sorted(r.sample(range(256), 12)):
                lit = fmov_literal(imm8)
                self.code += ['        fmov    %s0, #%s' % (sz, lit), '        fmov    x13, d0',
                              '        CHECK   "fmovi.%s.%d", x13' % (sz, imm8)]
            # FMOV to and from general registers
            g = 'w' if sz == 's' else 'x'
            self.loop('fmov to %s' % g, one(), ['fmov %s13, %s1' % (g, sz)], [('x', 'fmov.to.%s' % sz)])
            self.loop('fmov from %s' % g, self.rows(lambda: [garbage(), self.integer()]),
                      ['fmov %s0, %s14' % (sz, g)], [('q', 'fmov.from.%s' % sz)])
        self.loop('fmov d1', self.rows(lambda: [r.getrandbits(128), r.getrandbits(128)]),
                  ['fmov x13, v1.d[1]', 'fmov v0.d[1], x14'], [('x', 'fmov.to.d1'), ('q', 'fmov.from.d1')])

    # ---- vector list
    def vector_kinds(self):
        r = self.rng
        garbage = lambda: r.getrandbits(128)

        def vec(esize, fp=False):
            self.fplanes = fp
            return self.lanes(esize)
        three = lambda e, fp=False: self.rows(lambda: [garbage(), vec(e, fp), vec(e, fp)])
        for op in ['add', 'and', 'eor', 'orn', 'umax']:
            self.loop('%s 16b' % op, three(8), ['%s v0.16b, v1.16b, v2.16b' % op], [('q', '%s.16b' % op)])
        for op in ['bit', 'bsl']:
            self.loop('%s 16b' % op, self.rows(lambda: [vec(8), vec(8), vec(8)]), ['%s v0.16b, v1.16b, v2.16b' % op],
                      [('q', '%s.16b' % op)])
        for op in ['add', 'sub', 'mul', 'cmgt']:
            self.loop('%s 4s' % op, three(32), ['%s v0.4s, v1.4s, v2.4s' % op], [('q', '%s.4s' % op)])
        for op in ['fadd', 'fmul']:
            self.loop('%s 4s' % op, three(32, True), ['%s v0.4s, v1.4s, v2.4s' % op], [('q', '%s.4s' % op)])
        for i in range(4):
            self.loop('fmul 4s elem', three(32, True), ['fmul v0.4s, v1.4s, v2.s[%d]' % i], [('q', 'fmul.4s.s%d' % i)])
        for sh in sorted({0, 31, r.randrange(1, 31)}):
            self.loop('shl 4s', self.rows(lambda: [garbage(), vec(32)]), ['shl v0.4s, v1.4s, #%d' % sh],
                      [('q', 'shl.4s.%d' % sh)])
        for sh in sorted({1, 32, r.randrange(2, 32)}):
            self.loop('sshr 4s', self.rows(lambda: [garbage(), vec(32)]), ['sshr v0.4s, v1.4s, #%d' % sh],
                      [('q', 'sshr.4s.%d' % sh)])
        self.loop('addv 4s', self.rows(lambda: [garbage(), vec(32)]), ['addv s0, v1.4s'], [('q', 'addv.4s')])
        for i in range(10):
            imm8 = r.randrange(256)
            form = r.choice(['', ', lsl #8', ', lsl #16', ', lsl #24', ', msl #8', ', msl #16'])
            for arr in ['4s', '2s']:
                self.code += ['        mvn     x13, xzr', '        fmov    v0.d[1], x13',
                              '        movi    v0.%s, #%d%s' % (arr, imm8, form),
                              '        fmov    x13, d0', '        CHECK   "movi.%s.%d%s", x13' % (arr, imm8, form[2:].replace(' #', '')),
                              '        fmov    x13, v0.d[1]', '        CHECK   "movi.%s+", x13' % arr]
            mask = r.getrandbits(8)
            imm = sum(0xff << (8 * b) for b in range(8) if (mask >> b) & 1)
            self.code += ['        mvn     x13, xzr', '        fmov    v0.d[1], x13', '        movi    d0, #0x%x' % imm,
                          '        fmov    x13, d0',
                          '        CHECK   "movi.1d.%d", x13' % mask, '        fmov    x13, v0.d[1]',
                          '        CHECK   "movi.1d+", x13']
        self.vector_kinds_051()

    def vector_kinds_051(self):
        """The forms of ticket 051, each also with its result in each source register."""
        r = self.rng

        def places(tag, make, op, d, s, last='', two=True):
            """op with its result in register 0, 1 and (two) 2; d and s are formats of a register's number."""
            rows = self.rows(make)
            for i in range(3 if two else 2):
                args = [d % i, s % 1] + ([s % 2] if two else []) + ([last] if last else [])
                self.loop('%s %d' % (tag, i), rows, ['%s %s' % (op, ', '.join(args))], [('q%d' % i, '%s.%d' % (tag, i))])

        def ints():
            return [r.getrandbits(128), self.vec(32), self.vec(32)]
        for op in ['add', 'sub']:
            places(op + ' 2s', ints, op, 'v%d.2s', 'v%d.2s')
            places(op + ' d', ints, op, 'd%d', 'd%d')
        places('umaxp 4s', ints, 'umaxp', 'v%d.4s', 'v%d.4s')
        places('uqsub h', ints, 'uqsub', 'h%d', 'h%d')
        for op in ['and', 'bic', 'orr', 'orn', 'eor', 'bsl', 'bit', 'bif']:
            places(op + ' 8b', ints, op, 'v%d.8b', 'v%d.8b')
        for sz in 'sd':
            places('fabd ' + sz, lambda: [r.getrandbits(128), self.scalar(sz), self.scalar(sz)], 'fabd', sz + '%d', sz + '%d')
        places('fcmlt s', lambda: [r.getrandbits(128), self.scalar('s')], 'fcmlt', 's%d', 's%d', '#0.0', two=False)
        places('neg 2s', ints, 'neg', 'v%d.2s', 'v%d.2s', two=False)
        places('cnt 8b', ints, 'cnt', 'v%d.8b', 'v%d.8b', two=False)
        places('addv 8b', ints, 'addv', 'b%d', 'v%d.8b', two=False)
        for op, first, end in [('shl', 0, 0), ('ushr', 1, 1)]:
            for d, bits in [('v%d.2s', 32), ('d%d', 64)]:
                for sh in sorted({first, bits - 1 + end, r.randrange(first + 1, bits - 1)}):
                    places('%s %d %d' % (op, bits, sh), ints, op, d, d, '#%d' % sh, two=False)
        for size, bits in [('b', 8), ('h', 16), ('s', 32)]:
            for i in range(128 // bits):
                self.loop('umov %s %d' % (size, i), self.rows(ints)[:4], ['mvn x13, xzr', 'umov w13, v1.%s[%d]' % (size, i)],
                          [('x', 'umov.%s.%d' % (size, i))])
        for form in ['', ', lsl #8', ', lsl #16', ', lsl #24', ', msl #8', ', msl #16']:
            for arr in ['4s', '2s']:
                self.immediate('mvni', arr, '#%d%s' % (r.randrange(256), form))
        for _ in range(6):
            mask = r.getrandbits(8)
            self.immediate('movi', '2d', '#0x%x' % sum(0xff << (8 * b) for b in range(8) if (mask >> b) & 1))

    def vec(self, esize):
        self.fplanes = False
        return self.lanes(esize)

    def immediate(self, op, arr, imm):
        label = '%s.%s.%s' % (op, arr, imm.replace('#', '').replace(', ', '.').replace(' ', ''))
        self.code += ['        mvn     x13, xzr', '        fmov    v0.d[1], x13', '        %s    v0.%s, %s' % (op, arr, imm),
                      '        fmov    x13, d0', '        CHECK   "%s", x13' % label,
                      '        fmov    x13, v0.d[1]', '        CHECK   "%s+", x13' % label]

    def program(self):
        self.fplanes = False
        self.code = []
        self.scalar_kinds()
        self.vector_kinds()
        out = ['// Generated by tests/translator/fpgen.py. Do not edit.', '#include "print.inc"', '',
               '        .text', '        .globl  _start', '_start:']
        out += self.code
        out += ['        EXIT0', '', '        .data', '        .balign 16']
        for label, rows in self.data:
            out.append('%s:' % label)
            for q in rows:
                for v in q:
                    out.append('        .quad   0x%x, 0x%x' % (v & ((1 << 64) - 1), v >> 64))
        return '\n'.join(out) + '\n'


def neg_product(n, m, sz):
    """-(n * m) rounded to the format, for non-NaN finite operands (else a random special)."""
    if sz == 'd':
        x, y = struct.unpack('<d', struct.pack('<Q', n))[0], struct.unpack('<d', struct.pack('<Q', m))[0]
        p = x * y
        if p != p or p in (float('inf'), float('-inf')):
            return SPECIAL_D[0]
        return struct.unpack('<Q', struct.pack('<d', -p))[0]
    x, y = struct.unpack('<f', struct.pack('<I', n))[0], struct.unpack('<f', struct.pack('<I', m))[0]
    p = x * y  # exact in double
    if p != p or abs(p) > 3.4e38:
        return SPECIAL_S[0]
    return struct.unpack('<I', struct.pack('<f', -p))[0]


def fmov_literal(imm8):
    """The value VFPExpandImm(imm8) gives, as a literal the assembler reads exactly."""
    sign = -1.0 if imm8 & 0x80 else 1.0
    b6 = (imm8 >> 6) & 1
    exp = (((imm8 >> 4) & 3) - 4 if b6 else ((imm8 >> 4) & 3)) + 1  # unbiased exponent: -3 to 4
    frac = 16 + (imm8 & 0xf)
    return repr(sign * frac / 16.0 * 2.0 ** exp)


def main(argv):
    if len(argv) != 3:
        print('usage: fpgen.py <seed> <out.S>', file=sys.stderr)
        return 2
    text = Gen(int(argv[1])).program()
    with open(argv[2], 'w') as f:
        f.write(text)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
