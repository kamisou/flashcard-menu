#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generates icon.bmp (DS banner, 32x32, 16 colors) and docs/icon.png (enlarged).
Original drawing: an open dual screen handheld with a cover carousel on top
and the game list below. Short color ramps, hard bands lit from the top left,
1 px outlines and no dithering."""
import os
from PIL import Image, ImageDraw

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")

# color 0 is transparent in the banner; ramps go from dark to light
colors = [(255, 0, 255),
          (30, 26, 48),                                        # outline
          (112, 112, 146), (176, 180, 204), (236, 234, 232),   # shell
          (38, 44, 86), (66, 82, 138),                         # screen
          (148, 40, 78), (226, 76, 88), (255, 220, 150),       # front cover
          (34, 100, 118), (72, 176, 164),                      # left cover
          (164, 92, 44), (240, 172, 62)]                       # right cover
OUT, S1, S2, S3, BG1, BG2, RED1, RED2, CREAM, TEAL1, TEAL2, AMB1, AMB2 = range(1, 14)

im = Image.new("P", (32, 32), 0)
d = ImageDraw.Draw(im)

def box(x0, y0, x1, y1, color):
    d.rectangle((x0, y0, x1, y1), fill=color)

def shell(x0, y0, x1, y1):
    """A rounded half of the handheld: outline, lit edge, face and shadow."""
    box(x0 + 1, y0, x1 - 1, y1, OUT)
    box(x0, y0 + 1, x1, y1 - 1, OUT)
    box(x0 + 1, y0 + 1, x1 - 1, y1 - 1, S2)
    box(x0 + 1, y0 + 1, x1 - 2, y0 + 1, S3)
    box(x0 + 1, y0 + 1, x0 + 1, y1 - 2, S3)
    box(x1 - 1, y0 + 2, x1 - 1, y1 - 1, S1)
    box(x0 + 2, y1 - 1, x1 - 1, y1 - 1, S1)

# lid and top screen
shell(1, 0, 30, 17)
box(3, 2, 28, 15, OUT)
box(4, 3, 27, 14, BG1)
box(4, 12, 27, 14, BG2)                      # floor under the covers

# side covers, turned away: the outer edge is one step shorter
def side(xs, edge, dark, light):
    box(edge, 5, edge, 12, OUT)
    for i, x in enumerate(xs):               # from the outer edge inwards
        top, bottom = (5, 12) if i < 2 else (4, 13)
        box(x, top - 1, x, bottom + 1, OUT)
        box(x, top, x, bottom, light)
        box(x, bottom - 3, x, bottom, dark)

side((5, 6, 7, 8, 9), 4, TEAL1, TEAL2)
side((26, 25, 24, 23, 22), 27, AMB1, AMB2)

# front cover, with a little sunset
box(10, 2, 21, 14, OUT)
box(11, 3, 20, 13, S3)                       # white frame
box(12, 4, 19, 12, RED2)
box(16, 5, 17, 6, CREAM)                     # sun
d.polygon([(12, 12), (12, 10), (14, 8), (19, 12)], fill=RED1)

# hinge
box(5, 18, 26, 18, OUT)
box(7, 18, 9, 18, S1)
box(22, 18, 24, 18, S1)

# base and bottom screen
shell(0, 19, 31, 31)
box(8, 21, 23, 29, OUT)
box(9, 22, 22, 28, BG1)
box(10, 23, 21, 24, S3)                      # selected game
box(10, 23, 11, 24, RED2)
for y in (26, 28):
    box(10, y, 11, y, BG2)
    box(13, y, 20, y, BG2)

# d-pad and buttons
box(3, 23, 4, 27, OUT)
box(2, 24, 5, 26, OUT)
box(3, 24, 4, 24, S1)
for x, y in ((26, 23), (25, 25), (28, 25), (26, 27)):
    box(x, y, x + 1, y, OUT)

pal = [v for c in colors for v in c]
im.putpalette(pal + [0] * (768 - len(pal)))
im.save(os.path.join(root, "icon.bmp"), bits=4)
large = im.convert("RGBA")
large.putdata([(0, 0, 0, 0) if i == 0 else colors[i] + (255,) for i in im.tobytes()])
large.resize((256, 256), Image.NEAREST).save(os.path.join(root, "docs", "icon.png"))
