#!/usr/bin/env python3
"""Reference image and screenshot check for Switch Hello (apps/nxhello, ticket 025).

  python3 tools/nxhello-reference.py draw <out.png> [<frame>]   writes the 1280x720 screen after frame n (default 0)
  python3 tools/nxhello-reference.py check <screenshot.png>      compares a screenshot, 13600 samples

The screen is the program's text console after the hello world (tests/switch/hello) has drawn frame n: 80 columns
by 45 rows of 16x16 cells on a 1280x720 virtual screen, white text on black, each character the project's 8x8 font
at scale 2. Row 1 holds 'hello from libnx', row 2 'press + to exit' and row 4 'frame <n>'; every other cell is
blank. The glyphs are read from engine/src/font8x8.c by tools/sprites-reference.py's reader (imported, so the file
format has one parser). docs/images/nxhello-reference.png is 'draw' at frame 0, made in the lanes container (the
PNG bytes depend on zlib's version).

check takes the screenshot's size as the screen's (the program maps the 1280x720 virtual screen to the whole video
mode; RPCS3 at 1280x720 and resolution scale 100% gives it 1:1) and maps each sample point from the virtual screen
to it. It samples every glyph pixel of every cell of rows 1 and 2 (spaces and the blank rest of the rows
included), each at the centre of its 2x2 block, and the centre of every cell of every other row except row 4, the
frame counter's, which changes from frame to frame and is not checked. A sample passes when R, G and B are each
within TOLERANCE of the reference at frame 0 (alpha is ignored). It prints FAIL lines for at most the first 20
failures, then 'nxhello-reference: N passed, M failed', and exits 0 when M is 0, 1 when not, and 2 when the file
cannot be read. Standard library only. PNG integers are big-endian (struct '>').
"""
import importlib.util
import os
import struct
import sys
import zlib

sys.dont_write_bytecode = True  # importing sprites-reference.py must not write tools/__pycache__
HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location('sprites_reference', os.path.join(HERE, 'sprites-reference.py'))
S = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(S)

SCREEN_W, SCREEN_H = 1280, 720
COLS, ROWS = 80, 45
SCALE = 2
CELL = 8 * SCALE
BACKGROUND = (0, 0, 0)
INK = (255, 255, 255)
TOLERANCE = 24
MAX_FAIL_LINES = 20
COUNTER_ROW = 3  # 0-based: row 4
CHECKED_TEXT_ROWS = (0, 1)
MIN_W, MIN_H = 320, 180  # below this a glyph pixel is smaller than a quarter of a screenshot pixel


def lines(frame):
    """The console's rows (0-based index -> text) after frame n."""
    return {0: 'hello from libnx', 1: 'press + to exit', COUNTER_ROW: f'frame {frame}'}


def render(glyphs, frame):
    """The 1280x720 virtual screen as rows of [r, g, b] lists."""
    img = [[list(BACKGROUND) for _ in range(SCREEN_W)] for _ in range(SCREEN_H)]
    for r, text in lines(frame).items():
        for i, ch in enumerate(text):
            if ch == ' ':
                continue
            glyph = glyphs[ord(ch) - 32]
            left, top = i * CELL, r * CELL
            for gy in range(8):
                for gx in range(8):
                    if glyph[gy] & (0x80 >> gx):
                        for py in range(SCALE):
                            row = img[top + gy * SCALE + py]
                            for px in range(SCALE):
                                row[left + gx * SCALE + px] = list(INK)
    return img


def samples():
    """(name, x, y) of every sample point on the virtual screen; x and y are the centres of their blocks."""
    out = []
    text = lines(0)
    for r in CHECKED_TEXT_ROWS:
        for c in range(COLS):
            ch = text[r][c] if c < len(text[r]) else ' '
            for gy in range(8):
                for gx in range(8):
                    out.append((f'row {r + 1} column {c + 1} {ch!r} pixel ({gx},{gy})',
                                c * CELL + gx * SCALE + SCALE / 2, r * CELL + gy * SCALE + SCALE / 2))
    for r in range(ROWS):
        if r in CHECKED_TEXT_ROWS or r == COUNTER_ROW:
            continue
        for c in range(COLS):
            out.append((f'row {r + 1} column {c + 1} blank', c * CELL + CELL / 2, r * CELL + CELL / 2))
    return out


def draw(path, frame):
    img = render(S.read_font(), frame)
    raw = b''.join(b'\x00' + bytes(c for p in row for c in p) for row in img)  # filter 0 on every row
    ihdr = struct.pack('>IIBBBBB', SCREEN_W, SCREEN_H, 8, 2, 0, 0, 0)  # 8 bits, RGB, deflate, no interlace
    data = (S.PNG_SIGNATURE + S.chunk(b'IHDR', ihdr) + S.chunk(b'IDAT', zlib.compress(raw, 9)) +
            S.chunk(b'IEND', b''))
    with open(path, 'wb') as f:
        f.write(data)


def check(path):
    try:
        w, h, bpp, rows = S.read_png(path)
        if w < MIN_W or h < MIN_H:
            raise S.InputError(f'{path} is {w}x{h}, smaller than {MIN_W}x{MIN_H}')
        img = render(S.read_font(), 0)
    except S.InputError as e:
        print(f'nxhello-reference: {e}')
        return 2
    passed = failed = 0
    for name, vx, vy in samples():
        x = min(w - 1, int(vx * w / SCREEN_W))
        y = min(h - 1, int(vy * h / SCREEN_H))
        got = tuple(rows[y][x * bpp:x * bpp + 3])
        want = tuple(img[int(vy)][int(vx)])
        if all(abs(got[i] - want[i]) <= TOLERANCE for i in range(3)):
            passed += 1
        else:
            failed += 1
            if failed <= MAX_FAIL_LINES:
                print('FAIL %s at (%d,%d) got (%d,%d,%d) want (%d,%d,%d)' % ((name, x, y) + got + want))
    print(f'nxhello-reference: {passed} passed, {failed} failed')
    return 0 if failed == 0 else 1


def usage():
    print('usage: nxhello-reference.py draw <out.png> [<frame>] | check <screenshot.png>', file=sys.stderr)
    return 2


def main(argv):
    if len(argv) in (2, 3) and argv[0] == 'draw':
        frame = 0
        if len(argv) == 3:
            try:
                frame = int(argv[2])
            except ValueError:
                return usage()
            if frame < 0 or frame > 0xffffffff:
                print('nxhello-reference: the frame must be 0 to 4294967295 (the program prints an unsigned)',
                      file=sys.stderr)
                return 2
        try:
            draw(argv[1], frame)
        except S.InputError as e:
            print(f'nxhello-reference: {e}', file=sys.stderr)
            return 2
        return 0
    if len(argv) == 2 and argv[0] == 'check':
        return check(argv[1])
    return usage()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
