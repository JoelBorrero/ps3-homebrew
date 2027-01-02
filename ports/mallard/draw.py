#!/usr/bin/env python3
"""Draws the game's pictures (ticket 063), which are this project's own: python3 draw.py <out folder>

Four ducks, the snowman, the park and the players' marks, as <name>.rgba: "RGBA", width and height as two big-endian 16-bit numbers,
then the pixels, 4 bytes each. Everything is made with whole numbers, so that every machine makes the same bytes. main.c knows the
places in the sheets.
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'hydra'))
import sheets  # noqa: E402  Hydra Harmonics' marks: heart, clover, diamond, star


def colour(text):
    return bytes.fromhex(text) + b'\xff'


EDGE = colour('1c1824')

# ---- the ducks. They look to the left; the sheet has them in both directions.

SIDE = 32  # of a duck's picture
STEPS = 8  # the most in one row
DUCK_X, DUCK_Y = 4, 6  # where the body stands in its picture
HEAD_ROWS, NECK_ROWS = 7, 11  # of BODY, from the top
GROUND = 22

BODY = (
    '....KKKKK.............',
    '...KHHHHHK............',
    '..KHhhHHHHK...........',
    '..KHWEHHHHK...........',
    'KKBBBHHHHHK........KK.',
    'KBBBBHHHHHK.......KDK.',
    '.KKKbKHHHHK.....KKDDK.',
    '....KSSSSSSKKKKKDDDDK.',
    '....KsSSSSSDDDDDDDDK..',
    '...KDDsSDLLLLLLLDDDK..',
    '...KDDSSLLLLLLLLDDK...',
    '...KDDSsLLdLLLdLDDK...',
    '...KDDDDDdddddddDK....',
    '....KDDDDDDDDDDDK.....',
    '.....KKDDDDDDDKK......',
    '.......KKKKKKK........',
)
# The wing of a slap: up, out to the front, down again. With the place of each in the picture.
WINGS = (
    (11, 3, ('......KK.....',
             '.....KLLK....',
             '....KLLLK....',
             '...KLLLLK....',
             '..KLLLLK.....',
             '..KLLLLK.....',
             '...KLLLK.....',
             '....KKK......')),
    (0, 12, ('KKKK.........',
             'KLLLKKKK.....',
             'KLLLLLLLKKK..',
             '.KLdLLLLLLLK.',
             '..KKLLdLLLLLK',
             '....KKKLLLLK.',
             '.......KKKK..')),
    (0, 13, ('.............',
             'KKKKKKK......',
             'KLLLLLLKKK...',
             'KLLLdLLLLLK..',
             '.KKLLLLdLLLK.',
             '...KKKLLLLLK.',
             '......KKKKK..')),
)
# H, h: head; D, L, d: body, wing, feathers; S, s: scarf, in the player's colour; B, b: beak.
DUCKS = (
    dict(H='2e9e5b', h='6fd08f', D='b9bcc9', L='e4e6ee', d='85899a', S='e8344a', s='a81c30', B='f7c23c', b='c98a1c'),
    dict(H='8a5a34', h='b98552', D='8a5a34', L='b98552', d='5e3a20', S='46c24a', s='258a30', B='e59a3a', b='a8641c'),
    dict(H='f4f1e6', h='ffffff', D='e4dfcf', L='ffffff', d='b9b29c', S='3f7df0', s='2450b4', B='f58a2c', b='b85a14'),
    dict(H='3a3d55', h='666b8c', D='3a3d55', L='666b8c', d='23253a', S='ffd23f', s='c8941c', B='a9b4c8', b='727e96'),
)
ACTS = (('walk', 8), ('run', 8), ('idle', 4), ('slap', 3), ('hurt', 3), ('miss', 4))


def canvas(w, h):
    return [[None] * w for _ in range(h)]


def stamp(c, rows, left, top, paint):
    for y, row in enumerate(rows):
        for x, letter in enumerate(row):
            if letter != '.' and 0 <= top + y < len(c) and 0 <= left + x < len(c[0]):
                c[top + y][left + x] = paint[letter]


def draw_foot(c, x, lifted, orange):
    for i in range(3 - lifted):
        c[GROUND + i][x] = orange
    for i in range(3):
        c[GROUND + 2 - lifted][x - 2 + i] = orange


def draw_feathers(c, step, paint):
    for x, y in ((6, 3), (24, 5), (27, 11)):
        x += step if x > SIDE // 2 else -step
        y -= step
        if 0 < x < SIDE - 1 and 0 < y < SIDE - 1:
            c[y][x] = c[y - 1][x + 1] = paint


def whiten(c):
    for row in c:
        for x, p in enumerate(row):
            if p and p != EDGE:
                row[x] = bytes(v + (255 - v) * 3 // 4 for v in p[:3]) + b'\xff'


def duck(kind, act, step):
    paint = {letter: colour(text) for letter, text in DUCKS[kind].items()}
    paint.update(K=EDGE, E=EDGE, W=colour('ffffff'))
    orange = colour('f0841e')
    c = canvas(SIDE, SIDE)
    body = list(BODY)
    top = DUCK_Y
    head = neck = 0  # how far they are in front of the body
    if act in ('walk', 'run'):
        top += (0, 1, 1, 0)[step % 4]
        swing = (0, 1, 2, 1, 0, -1, -2, -1)[step] * (2 if act == 'run' else 1)
        lift = (1, 1, 0, -1, -1, -1, 0, 1)[step]
        draw_foot(c, DUCK_X + 10 + swing, int(lift > 0), orange)
        draw_foot(c, DUCK_X + 14 - swing, int(lift < 0), orange)
        if act == 'run':  # it leans forward
            head, neck = 2, 1
    else:
        draw_foot(c, DUCK_X + 10, 0, orange)
        draw_foot(c, DUCK_X + 14, 0, orange)
    if act == 'idle':
        top += step // 2
    if act == 'miss':  # it shakes its head, with closed eyes
        head = (2, -1, 2, -1)[step]
    if act == 'miss' or (act == 'idle' and step == 3):
        body[3] = body[3].replace('WE', 'KK')
    if act == 'hurt':
        top += (1, 2, 1)[step]
        body[2] = body[2].replace('hh', 'Kh')
        body[3] = body[3].replace('WE', 'KW')
    stamp(c, body[NECK_ROWS:], DUCK_X, top + NECK_ROWS, paint)
    stamp(c, body[HEAD_ROWS:NECK_ROWS], DUCK_X - neck, top + HEAD_ROWS, paint)
    stamp(c, [row[:11] for row in body[:HEAD_ROWS]], DUCK_X - head, top, paint)
    stamp(c, ['.' * 11 + row[11:] for row in body[:HEAD_ROWS]], DUCK_X, top, paint)  # the tail stays
    if act == 'slap':
        left, down, wing = WINGS[step]
        stamp(c, wing, left, down, paint)
    if act == 'hurt':
        if step == 1:
            whiten(c)
        draw_feathers(c, step, paint['L'])
    return c


def duck_sheet(kind):
    c = canvas(SIDE * STEPS, 2 * SIDE * len(ACTS))
    for row, (act, steps) in enumerate(ACTS):
        for step in range(steps):
            for y, line in enumerate(duck(kind, act, step)):
                c[2 * SIDE * row + y][SIDE * step:SIDE * (step + 1)] = line
                c[2 * SIDE * row + SIDE + y][SIDE * step:SIDE * (step + 1)] = line[::-1]
    return c


# ---- the snowman: whole, and broken after the first slap

SNOW_W, SNOW_H = 15, 17
SNOW_HEAD = 9  # rows
WHOLE = (
    '....KKKKKKK....',
    '....KRRRRRK....',
    '....KRrrrRK....',
    '..KKKKKKKKKKK..',
    '...KWWWWWWWK...',
    '...KKWWWWKKK...',
    '...KWKWWKWWK...',
    '...KWWOOOWWK...',
    '..KKWWKKWWWKK..',
    '.KWWWWWWWWWWWK.',
    'KWWWWWKWWWWWWWK',
    'KWWWWWWWWWWWWcK',
    'KcWWWWKWWWWWccK',
    'KccWWWWWWWWcccK',
    '.KcccccccccccK.',
    '..KKKKKKKKKKK..',
)
BROKEN = (
    '...............',
    '...............',
    '...............',
    '....KKKK.KKK...',
    '...KWWWKKWWWK..',
    '...KKWKWWKWKK..',
    '...KWKWWWWKWK..',
    '...KWWOOOKWWK..',
    '..KKWWKKKKWWK..',
    '.KWWWWKWWWWWWK.',
    'KWWWWKWWWWWWWWK',
    'KWWWWWKWWWWWWcK',
    'KcWWWKWWWWWWccK',
    'KccWWWWWWWWcccK',
    '.KcccccccccccK.',
    '..KKKKKKKKKKK..',
)


def snowman(broken, hit, step):
    paint = dict(K=colour('2a3350'), W=colour('ffffff'), c=colour('b4d2ee'), O=colour('f57c1f'), R=colour('5b4a8a'), r=colour('8d7cc0'))
    c = canvas(SNOW_W, SNOW_H)
    rows = BROKEN if broken else WHOLE
    shake = sink = 0
    if hit:
        paint['W'] = colour('ff9d9d' if step == 1 else 'ffe3e3')
        shake = (1, -1, 1)[step]
    else:  # it breathes: the head sinks a little
        sink = (0, 1, 1, 0)[step]
    stamp(c, rows[SNOW_HEAD + sink:], 0, 1 + SNOW_HEAD + sink, paint)
    stamp(c, rows[:SNOW_HEAD], shake, 1 + sink, paint)
    return c


def snowman_sheet():
    c = canvas(4 * SNOW_W, 4 * SNOW_H)
    for broken in (0, 1):
        for hit, steps in ((0, 4), (1, 3)):
            for step in range(steps):
                for y, line in enumerate(snowman(broken, hit, step)):
                    c[SNOW_H * (2 * broken + hit) + y][SNOW_W * step:SNOW_W * (step + 1)] = line
    return c


# ---- the park

PARK_W, PARK_H = 320, 240
GREEN = tuple(map(colour, ('5dbf6a', '3c9d55', '2b7a48', '17452f')))  # light, middle, dark, edge
SNOWY = tuple(map(colour, ('ffffff', 'e6f2fa', '3c9d55', '17452f')))
TREES_END = 20  # of the row of trees at the top


class Park:
    def __init__(self):
        self.pixels = canvas(PARK_W, PARK_H)
        self.dice = 63

    def roll(self, n):
        self.dice = (self.dice * 1664525 + 1013904223) & 0xffffffff
        return (self.dice >> 16) % n

    def put(self, x, y, paint):
        if 0 <= x < PARK_W and 0 <= y < PARK_H:
            self.pixels[y][x] = paint

    def round(self, cx, cy, rx, ry):
        """The points of an ellipse and around it, each with its distance from the middle: 256 at the edge."""
        for y in range(cy - ry - 1, cy + ry + 2):
            for x in range(cx - rx - 1, cx + rx + 2):
                yield x, y, (x - cx) ** 2 * 256 // rx ** 2 + (y - cy) ** 2 * 256 // ry ** 2

    def bush(self, cx, cy, rx, ry, paints):
        """Round, with an edge and light from the upper left."""
        for x, y, far in self.round(cx, cy, rx, ry):
            if far <= 256:
                shade = (x - cx) * 3 * 64 // rx + (y - cy) * 4 * 64 // ry + self.roll(50) - 25
                self.put(x, y, paints[3] if far > 205 else paints[0] if shade < -150 else paints[1] if shade < 70 else paints[2])

    def grass(self):
        fields, dark, light = (colour('7cc052'), colour('86c95a')), colour('68ab45'), colour('a5dd74')
        for y in range(PARK_H):
            for x in range(PARK_W):
                self.put(x, y, fields[(x // 32 + y // 32) & 1])
        for _ in range(330):
            x, y = self.roll(320), 30 + self.roll(200)
            paint = dark if self.roll(3) else light
            for i, j in ((0, 0), (1, -1), (2, 0)):
                self.put(x + i, y + j, paint)
        for _ in range(26):  # flowers
            x, y = self.roll(312) + 4, 34 + self.roll(184)
            paint = colour(('fff6c8', 'f7a8c8', 'ffffff')[self.roll(3)])
            for i, j in ((0, -1), (0, 1), (-1, 0), (1, 0)):
                self.put(x + i, y + j, paint)
            self.put(x, y, colour('f0b429'))

    def old_snow(self):
        for place in ((58, 70, 20, 6), (252, 58, 24, 7), (200, 196, 26, 7), (110, 150, 16, 5), (290, 150, 18, 6)):
            for x, y, far in self.round(*place):
                far += self.roll(70)
                if far < 256:
                    self.put(x, y, colour('e9f4fb' if far < 190 else 'c9e2ef'))

    def pond(self):
        """Frozen, in the corner: ducks walk on it."""
        for x, y, far in self.round(20, 226, 92, 40):
            if far < 256:
                streak = (x + 2 * y) % 41 < 3 and (x // 9 + y // 7) % 3 == 0
                self.put(x, y, colour('8a7a4e' if far > 232 else '8fb9cf' if far > 205 else 'f2fbff' if streak else 'c3e4f1'))

    def hedges(self):
        for y in range(TREES_END):
            for x in range(PARK_W):
                self.put(x, y, GREEN[2] if (x + y) % 3 else GREEN[3])
        for i in range(30):
            x = 11 * i + self.roll(6) - 4
            y = 8 + self.roll(5)
            self.bush(x, y, 11 + self.roll(4), 10, GREEN if i % 3 else SNOWY)
        for i in range(30):
            x = 11 * i + self.roll(4)
            rx = 8 + self.roll(3)
            self.bush(x, 238, rx, 7 + self.roll(2), GREEN if i % 4 else SNOWY)


def park():
    p = Park()
    p.grass()
    p.old_snow()
    p.pond()
    p.hedges()
    return p.pixels


# ---- the marks: white for the signs, and in the players' colours, which are text.c's

MARK_COLOURS = ('ff5a5a', '78e65a', '6eaaff', 'ffcd46')


def write_marks(out):
    w, side = len(MARK_COLOURS) * sheets.MARK, sheets.MARK
    white = bytearray(4 * w * side)
    coloured = bytearray(4 * w * side)
    for i, text in enumerate(MARK_COLOURS):
        sheets.draw_mark(white, w, side * i, 0, i)
        sheets.draw_mark(coloured, w, side * i, 0, i)
        for y in range(side):
            for p in range(4 * (y * w + side * i), 4 * (y * w + side * (i + 1)), 4):
                if coloured[p:p + 4] == sheets.WHITE:
                    coloured[p:p + 4] = colour(text)
    sheets.write(out, 'marks', w, 2 * side, bytes(white + coloured))


def write(out, name, c):
    sheets.write(out, name, len(c[0]), len(c), b''.join(p or bytes(4) for row in c for p in row))


def main(out):
    for kind in range(len(DUCKS)):
        write(out, 'duck-%d' % kind, duck_sheet(kind))
    write(out, 'snowman', snowman_sheet())
    write(out, 'park', park())
    write_marks(out)


if __name__ == '__main__':
    main(*sys.argv[1:])
