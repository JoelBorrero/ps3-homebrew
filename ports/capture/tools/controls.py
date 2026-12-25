"""Picture of a PS3 controller for the CONTROLS screen, drawn for this project from plain shapes (ticket 053).

pad() returns it as upstream's tools/controls.py did: W x H sim px, where a sim px shows half as wide as tall. It is
drawn in art px (W / 2 wide) and stretched. platform/common/scene.c's callouts keeps the places of its parts.
"""
from PIL import Image

W, H = 232, 108                 # sim px
OUTLINE = (20, 16, 36, 255)
BODY, EDGE, DARK, KNOB = (72, 74, 88, 255), (104, 106, 124, 255), (38, 38, 50, 255), (128, 130, 148, 255)
CROSS, CIRCLE, SQUARE, TRIANGLE = (140, 180, 255, 255), (255, 120, 120, 255), (255, 160, 216, 255), (120, 224, 170, 255)


def ellipse(cx, cy, rx, ry):
    return lambda x, y: ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1


def box(x0, y0, x1, y1):
    return lambda x, y: x0 <= x < x1 and y0 <= y < y1


def grip(x0, y0, x1, y1, r):
    """A thick line from (x0, y0) to (x1, y1) with round ends."""
    dx, dy = x1 - x0, y1 - y0

    def inside(x, y):
        t = max(0.0, min(1.0, ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy)))
        return (x - x0 - t * dx) ** 2 + (y - y0 - t * dy) ** 2 <= r * r
    return inside


def pad():
    im = Image.new("RGBA", (W // 2, H))
    px = im.load()

    def draw(shape, color):
        for y in range(im.height):
            for x in range(im.width):
                if shape(x, y):
                    px[x, y] = color

    body = [ellipse(23, 38, 20, 20), ellipse(93, 38, 20, 20), box(23, 20, 94, 60), grip(17, 44, 12, 84, 9.5),
            grip(99, 44, 104, 84, 9.5), ellipse(41, 58, 13, 13), ellipse(75, 58, 13, 13)]
    shoulders = [box(13, 8, 34, 20), box(83, 8, 104, 20)]
    for shape in shoulders:
        draw(shape, EDGE)
    for shape in body:
        draw(shape, BODY)
    draw(box(23, 18, 94, 20), EDGE)
    draw(box(20, 29, 27, 48), DARK)             # D-pad
    draw(box(14, 35, 33, 42), DARK)
    for cx in (41, 75):                         # sticks
        draw(ellipse(cx, 58, 9.5, 9.5), DARK)
        draw(ellipse(cx, 58, 6.5, 6.5), KNOB)
    draw(box(47, 32, 53, 35), DARK)             # SELECT, START
    draw(box(63, 32, 69, 35), DARK)
    for cx, cy in ((93, 29), (102, 38), (93, 47), (84, 38)):
        draw(ellipse(cx, cy, 4.6, 4.6), DARK)
    for i in range(-2, 3):                      # the four signs, 5 x 5
        for x, y, color in ((93 + i, 47 + i, CROSS), (93 + i, 47 - i, CROSS), (84 + i, 36, SQUARE), (84 + i, 40, SQUARE),
                            (82, 38 + i, SQUARE), (86, 38 + i, SQUARE), (93 + i, 31, TRIANGLE),
                            (93 - (i + 2) // 2, 29 + i, TRIANGLE), (93 + (i + 2) // 2, 29 + i, TRIANGLE)):
            px[x, y] = color
    for i in range(-1, 2):
        for x, y in ((102 + i, 36), (102 + i, 40), (100, 38 + i), (104, 38 + i)):
            px[x, y] = CIRCLE

    solid = {(x, y) for y in range(im.height) for x in range(im.width) if px[x, y][3]}
    for x, y in {(x + dx, y + dy) for x, y in solid for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))} - solid:
        if 0 <= x < im.width and 0 <= y < im.height:
            px[x, y] = OUTLINE
    return im.resize((W, H), Image.NEAREST)
