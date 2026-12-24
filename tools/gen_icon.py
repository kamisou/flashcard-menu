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

def shell(y0, y1):
    """One half of the handheld: outline, lit top left, shadow bottom right."""
    box(2, y0, 29, y1, OUT)
    box(0, y0 + 2, 31, y1 - 2, OUT)
    box(1, y0 + 1, 30, y1 - 1, OUT)
    box(2, y0 + 1, 29, y1 - 1, S3)
    box(1, y0 + 2, 30, y1 - 2, S3)
    box(30, y0 + 2, 30, y1 - 2, S2)
    box(2, y1 - 1, 29, y1 - 1, S2)

# both halves have the same size and both screens are 4:3, as on the real thing
shell(0, 14)
shell(17, 31)
for y0 in (1, 18):
    box(7, y0, 24, y0 + 12, OUT)              # bezel

# hinge: a narrower barrel between the halves
box(3, 15, 28, 16, OUT)
box(4, 15, 27, 15, S2)
for x in (8, 23):
    box(x, 15, x, 16, OUT)

# top screen: the carousel
box(8, 2, 23, 12, BG1)
box(8, 4, 10, 10, TEAL2)
box(8, 8, 10, 10, TEAL1)
box(21, 4, 23, 10, AMB2)
box(21, 8, 23, 10, AMB1)
box(11, 2, 20, 12, OUT)
box(12, 3, 19, 11, S3)                        # front cover, white frame
box(13, 4, 18, 10, RED2)
box(16, 5, 17, 6, CREAM)
d.polygon([(13, 10), (13, 9), (15, 7), (18, 10)], fill=RED1)

# bottom screen: the game list
box(8, 19, 23, 29, BG1)
box(9, 20, 22, 22, S3)                        # selected game
box(9, 20, 11, 22, RED2)
for y in (24, 27):
    box(9, y, 11, y + 1, BG2)
    box(13, y, 21, y, BG2)

# speakers beside the top screen
for x in (3, 5):
    for y in (5, 7, 9):
        box(x, y, x, y, S1)
        box(31 - x, y, 31 - x, y, S1)

# d-pad on the left, four buttons on the right
box(3, 21, 4, 25, OUT)
box(2, 22, 5, 24, OUT)
box(1, 23, 6, 23, OUT)
for x, y in ((27, 19), (25, 22), (29, 22), (27, 25)):
    box(x, y, x + 1, y + 1, S1)
box(26, 28, 26, 28, S1)                       # start and select
box(28, 28, 28, 28, S1)

pal = [v for c in colors for v in c]
im.putpalette(pal + [0] * (768 - len(pal)))
im.save(os.path.join(root, "icon.bmp"), bits=4)
large = im.convert("RGBA")
large.putdata([(0, 0, 0, 0) if i == 0 else colors[i] + (255,) for i in im.tobytes()])
large.resize((256, 256), Image.NEAREST).save(os.path.join(root, "docs", "icon.png"))
