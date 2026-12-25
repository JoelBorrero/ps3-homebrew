"""The few Pillow calls that Capture the Flag's asset tools use, with the standard library only (ticket 053), written for
this project: the lanes container has no Pillow. Every picture is RGBA, 8 bits a channel, in rows from the top.

It stops on what it does not know: another mode, another scaling than nearest, a PNG that is interlaced or grey. It was
not compared with Pillow itself."""
import struct
import zlib


class _Pixels:
    """What Image.load() gives: pixels[x, y], read and write."""

    def __init__(self, im):
        self.im = im

    def _at(self, p):
        x, y = p
        if not (0 <= x < self.im.width and 0 <= y < self.im.height):
            raise IndexError(p)
        return (y * self.im.width + x) * 4

    def __getitem__(self, p):
        i = self._at(p)
        return tuple(self.im.data[i:i + 4])

    def __setitem__(self, p, color):
        i = self._at(p)
        if len(color) != 4:
            raise ValueError(color)
        self.im.data[i:i + 4] = bytes(color)


class _Image:
    mode = "RGBA"

    def __init__(self, size, data=None):
        self.width, self.height = self.size = tuple(size)
        self.data = bytearray(self.width * self.height * 4) if data is None else data

    def convert(self, mode):
        if mode != "RGBA":
            raise NotImplementedError(mode)
        return self.copy()

    def copy(self):
        return _Image(self.size, bytearray(self.data))

    def load(self):
        return _Pixels(self)

    def getpixel(self, p):
        return _Pixels(self)[p]

    def putpixel(self, p, color):
        _Pixels(self)[p] = color

    def tobytes(self):
        return bytes(self.data)

    def crop(self, box):
        """What lies outside the picture is clear."""
        out = _Image((box[2] - box[0], box[3] - box[1]))
        out.paste(self, (-box[0], -box[1]))
        return out

    def _rows(self, im, at):
        """For each row of im that falls into this picture: where it starts in im and here, and its bytes."""
        x, y = at
        first, end = max(0, -x), min(im.width, self.width - x)
        if first < end:
            for r in range(max(0, -y), min(im.height, self.height - y)):
                yield (r * im.width + first) * 4, ((y + r) * self.width + x + first) * 4, (end - first) * 4

    def paste(self, im, at=(0, 0)):
        """Copies im, a picture or, with a box of 4, one color; alpha is copied too."""
        if isinstance(im, tuple):
            im = new("RGBA", (at[2] - at[0], at[3] - at[1]), im)
        for source, target, n in self._rows(im, at[:2]):
            self.data[target:target + n] = im.data[source:source + n]

    def alpha_composite(self, im, at=(0, 0)):
        """Draws im over this picture."""
        for source, target, n in self._rows(im, at):
            for k in range(0, n, 4):
                alpha = im.data[source + k + 3]
                if alpha == 255:
                    self.data[target + k:target + k + 4] = im.data[source + k:source + k + 4]
                elif alpha:
                    below = self.data[target + k + 3] * (255 - alpha)
                    total = alpha * 255 + below
                    for c in range(3):
                        self.data[target + k + c] = (im.data[source + k + c] * alpha * 255 +
                                                     self.data[target + k + c] * below + total // 2) // total
                    self.data[target + k + 3] = (total + 127) // 255

    def resize(self, size, how=0):
        if how != Image.NEAREST:
            raise NotImplementedError("a scaling that is not nearest")
        w, h = size
        out = _Image(size)
        columns = [(2 * x + 1) * self.width // (2 * w) * 4 for x in range(w)]
        for y in range(h):
            start = (2 * y + 1) * self.height // (2 * h) * self.width * 4
            row = self.data[start:start + self.width * 4]
            out.data[y * w * 4:(y + 1) * w * 4] = b"".join(row[c:c + 4] for c in columns)
        return out

    def save(self, path):
        def chunk(kind, data):
            return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
        rows = b"".join(b"\0" + bytes(self.data[y * self.width * 4:(y + 1) * self.width * 4]) for y in range(self.height))
        with open(path, "wb") as f:
            f.write(SIGNATURE + chunk(b"IHDR", struct.pack(">IIBBBBB", *self.size, 8, 6, 0, 0, 0)) +
                    chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


SIGNATURE = b"\x89PNG\r\n\x1a\n"


def new(mode, size, color=(0, 0, 0, 0)):
    if mode != "RGBA" or len(color) != 4:
        raise NotImplementedError((mode, color))
    return _Image(size, bytearray(bytes(color) * (size[0] * size[1])))


def _unfilter(raw, height, row, bpp):
    """PNG's five row filters, undone."""
    before, out = bytearray(row), []
    for y in range(height):
        kind, line = raw[y * (row + 1)], bytearray(raw[y * (row + 1) + 1:(y + 1) * (row + 1)])
        if kind > 4:
            raise NotImplementedError(f"PNG filter {kind}")
        for i in range(row):
            left = line[i - bpp] if i >= bpp else 0
            up, corner = before[i], before[i - bpp] if i >= bpp else 0
            if kind == 1:
                line[i] = (line[i] + left) & 255
            elif kind == 2:
                line[i] = (line[i] + up) & 255
            elif kind == 3:
                line[i] = (line[i] + (left + up) // 2) & 255
            elif kind == 4:
                p = left + up - corner
                nearest = min((abs(p - left), 0, left), (abs(p - up), 1, up), (abs(p - corner), 2, corner))
                line[i] = (line[i] + nearest[2]) & 255
        out.append(line)
        before = line
    return out


def open_png(path):
    """A PNG with a palette, or 8 bits a channel in RGB or RGBA."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != SIGNATURE:
        raise NotImplementedError(f"{path}: not a PNG")
    at, packed, palette, clear = 8, b"", b"", b""
    while at < len(data):
        n, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + n]
        at += 12 + n
        if kind == b"IHDR":
            w, h, bits, color, _, _, interlaced = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE":
            palette = body
        elif kind == b"tRNS":
            clear = body
        elif kind == b"IDAT":
            packed += body
    if interlaced or color not in (2, 3, 6) or (bits != 8 and (color != 3 or bits > 8)):
        raise NotImplementedError(f"{path}: color type {color}, {bits} bits, interlaced {interlaced}")
    channels = {2: 3, 3: 1, 6: 4}[color]
    rows = _unfilter(zlib.decompress(packed), h, (w * bits * channels + 7) // 8, max(1, bits * channels // 8))
    out = bytearray()
    for line in rows:
        if color == 6:
            out += line
        elif color == 2:
            for x in range(w):
                rgb = bytes(line[x * 3:x * 3 + 3])
                out += rgb + (b"\0" if clear and rgb == clear[1::2] else b"\xff")
        else:
            for x in range(w):
                k = line[x * bits // 8] >> (8 - bits - x * bits % 8) & (1 << bits) - 1
                out += palette[k * 3:k * 3 + 3] + bytes([clear[k] if k < len(clear) else 255])
    return _Image((w, h), out)


class Image:
    """The module PIL.Image."""
    NEAREST = 0
    LANCZOS = 1
    new = staticmethod(new)
    open = staticmethod(open_png)
