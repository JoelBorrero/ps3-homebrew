#!/usr/bin/env python3
"""Makes the files of the SDL2 files test program (ticket 039): python3 assets.py <folder>

Original pictures, sounds and text of this project, made from integers only, so every run gives the same bytes: no time,
no random numbers and no floating point. The folder is the program's romfs:/. tests/switch-host/xlat_sdlfiles/generate.sh
runs this; none of the files is committed."""
import os
import struct
import sys


def bmp(width, height, bits, rows, colours=(), masks=None, down=False):
    """A BMP file. rows: each row's bytes, from the top, without padding. colours: (r, g, b). masks: the R, G, B and A
    masks, in a header of 108 bytes, else the header has 40."""
    palette = b''.join(struct.pack('<BBBB', b, g, r, 0) for r, g, b in colours)
    size = 108 if masks else 40
    offset = 14 + size + len(palette)
    pixels = b''.join(r + bytes(-len(r) % 4) for r in (rows if down else reversed(rows)))
    head = struct.pack('<2sIHHI', b'BM', offset + len(pixels), 0, 0, offset)
    head += struct.pack('<IiiHHIIiiII', size, width, -height if down else height, 1, bits, 3 if masks else 0,
                        len(pixels), 2835, 2835, len(colours), 0)
    if masks:
        head += struct.pack('<4I', *masks) + b'BGRs' + bytes(48)
    return head + palette + pixels


def packed(indexes, bits):
    """A row of indexes as bytes, the first in the top bits."""
    out = bytearray((len(indexes) * bits + 7) // 8)
    for i, v in enumerate(indexes):
        out[i * bits // 8] |= v << (8 - bits - i * bits % 8)
    return bytes(out)


def wav(tag, channels, rate, bits, samples, extra=b''):
    """A WAV file, with the chunks in extra before its sound."""
    block = channels * bits // 8
    chunks = b'fmt ' + struct.pack('<IHHIIHH', 16, tag, channels, rate, rate * block, block, bits) + extra
    chunks += b'data' + struct.pack('<I', len(samples)) + samples + bytes(len(samples) % 2)
    return b'RIFF' + struct.pack('<I', 4 + len(chunks)) + b'WAVE' + chunks


def stamp():
    """1 bit, 90x60: a diamond in a frame, over stripes."""
    rows = []
    for y in range(60):
        row = []
        for x in range(90):
            inside = abs(x - 45) * 2 + abs(y - 30) * 3 < 66
            frame = x < 3 or y < 3 or x > 86 or y > 56
            row.append(1 if frame or inside or (x + y) % 12 == 0 else 0)
        rows.append(packed(row, 1))
    return bmp(90, 60, 1, rows, [(30, 26, 60), (250, 214, 120)])


def tiles():
    """4 bits, 61x48: 16 colours in rings; the program changes one colour every frame."""
    rows = []
    for y in range(48):
        rows.append(packed([(max(abs(x - 30), abs(y - 24) * 5 // 4) // 2 + (x * y // 97) % 2) % 16 for x in range(61)], 4))
    return bmp(61, 48, 4, rows, [(16 * i, 255 - 12 * i, (90 + 40 * i) % 256) for i in range(16)])


def ball():
    """8 bits, 63x63, from the top down: a shaded ball on index 0, the colour key; 40 colours."""
    rows = []
    for y in range(63):
        row = []
        for x in range(63):
            far = (x - 31) ** 2 + (y - 31) ** 2
            light = (x - 20) ** 2 + (y - 18) ** 2
            row.append(0 if far > 30 * 30 else 1 + min(38, light * 38 // 2000))
        rows.append(bytes(row))
    return bmp(63, 63, 8, rows, [(255, 0, 255)] + [(255 - 5 * i, 190 - 4 * i, 60 + i) for i in range(39)], down=True)


def hills():
    """24 bits, 201x111: a sky and two ranges of hills. Rows of 603 bytes, so padding."""
    rows = []
    for y in range(111):
        row = bytearray()
        for x in range(201):
            near = 80 - abs((x * 2) % 160 - 80) // 3
            far = 50 - abs((x * 3 + 60) % 220 - 110) // 4
            if y > near:
                r, g, b = 40 + y, 120 + x // 4, 50
            elif y > far:
                r, g, b = 70, 90 + y // 2, 120
            else:
                r, g, b = 120 + y, 170 + y // 2, 250 - y
            row += bytes((b, g, r))
        rows.append(bytes(row))
    return bmp(201, 111, 24, rows)


def glow():
    """32 bits with masks for R, G, B, A bytes, 64x64: a soft square, see-through at its edge."""
    rows = []
    for y in range(64):
        row = bytearray()
        for x in range(64):
            edge = min(x, y, 63 - x, 63 - y)
            row += bytes((120 + 2 * x, 255 - 2 * y, 200, min(255, edge * 9)))
        rows.append(bytes(row))
    return bmp(64, 64, 32, rows, masks=(0xff, 0xff00, 0xff0000, 0xff000000))


def triangle(phase, period, peak):
    """A triangle wave between -peak and peak."""
    p = phase % period
    return (4 * p - period if 2 * p < period else 3 * period - 4 * p) * peak // period


def tune():
    """16 bits, stereo, 24,000 Hz, 2 seconds: eight notes, with a lower one beside them that moves over to the right."""
    periods = [92, 73, 61, 46, 61, 73, 82, 92]
    out = bytearray()
    for i in range(48000):
        note = i // 6000
        fade = 6000 - i % 6000
        high = triangle(i, periods[note], 11000) * fade // 6000
        low = triangle(i, periods[note // 4 * 4] * 2, 7000)
        out += struct.pack('<hh', high + low * (48000 - i) // 48000, high + low * i // 48000)
    return wav(1, 2, 24000, 16, bytes(out), b'LIST' + struct.pack('<I', 5) + b'INFOx' + b'\0')


def blip24():
    """24 bits, mono, 48,000 Hz, a tenth of a second."""
    values = [triangle(i, 109, 6000000) * (4800 - i) // 4800 for i in range(4800)]
    return wav(1, 1, 48000, 24, b''.join(struct.pack('<i', v)[:3] for v in values))


def click8():
    """8 bits, mono, 11,025 Hz, an odd number of samples."""
    return wav(1, 1, 11025, 8, bytes(128 + triangle(i, 25, 100) * (501 - i) // 501 for i in range(501)))


def main():
    if len(sys.argv) != 2:
        sys.exit('usage: python3 assets.py <folder>')
    hill, sound = hills(), tune()
    files = {
        'img/stamp1.bmp': stamp(),
        'img/tiles4.bmp': tiles(),
        'img/Ball8.bmp': ball(),
        'img/hills24.bmp': hill,
        'img/glow32.bmp': glow(),
        'snd/tune16.wav': sound,
        'snd/blip24.wav': blip24(),
        'snd/click8.wav': click8(),
        'text/hello.txt': b'These lines were read from romfs:/.\nThe second one ends the file.\n',
        'data/numbers.bin': bytes(range(1, 25)),
        'bad/cut.bmp': hill[:-1],
        'bad/text.bmp': b'BMnot a picture, whatever its name says.\n',
        'bad/header.wav': sound[:44],
        'bad/empty.bmp': b'',
    }
    for name, data in files.items():
        path = os.path.join(sys.argv[1], *name.split('/'))
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'wb') as f:
            f.write(data)


main()
