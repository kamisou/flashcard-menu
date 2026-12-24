#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generates icon.bmp (DS banner, 32x32, 16 colors) and docs/icon.png (enlarged).
Original drawing: an open dual screen handheld with a cover carousel on top
and the game list below."""
import os
from PIL import Image, ImageDraw

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
# color 0 is transparent in the banner
colors = [(255, 0, 255), (28, 32, 66), (205, 212, 228), (150, 160, 188), (170, 220, 245),
          (255, 255, 255), (240, 90, 110), (70, 180, 180), (250, 185, 60), (90, 105, 135)]
OUTLINE, BODY, SHADE, SKY, WHITE, PINK, TEAL, YELLOW, GRAY = range(1, 10)
im = Image.new("P", (32, 32), 0)
d = ImageDraw.Draw(im)

def box(x0, y0, x1, y1, color, outline=None):
    d.rectangle((x0, y0, x1, y1), fill=color, outline=outline)

# lid and top screen
d.rounded_rectangle((2, 0, 29, 16), 2, fill=BODY, outline=OUTLINE)
box(4, 2, 27, 14, SKY, OUTLINE)
box(5, 5, 9, 11, TEAL)                      # cover on the left, further back
box(22, 5, 26, 11, YELLOW)                  # cover on the right
box(10, 3, 21, 13, WHITE, OUTLINE)          # front cover
box(12, 5, 19, 11, PINK)
# hinge
box(6, 16, 25, 17, SHADE, OUTLINE)
# base and bottom screen
d.rounded_rectangle((0, 17, 31, 31), 2, fill=BODY, outline=OUTLINE)
box(8, 19, 23, 29, WHITE, OUTLINE)
box(10, 21, 21, 23, PINK)                    # selected row
for y in (25, 27):
    d.line((10, y, 21, y), fill=GRAY)
# d-pad and buttons
box(3, 21, 4, 26, OUTLINE)
box(1, 23, 6, 24, OUTLINE)
for x, y in ((27, 21), (25, 23), (29, 23), (27, 25)):
    box(x, y, x + 1, y + 1, OUTLINE)

pal = [v for c in colors for v in c]
im.putpalette(pal + [0] * (768 - len(pal)))
im.save(os.path.join(root, "icon.bmp"), bits=4)
large = im.convert("RGBA")
large.putdata([(0, 0, 0, 0) if i == 0 else colors[i] + (255,) for i in list(im.getdata())])
large.resize((256, 256), Image.NEAREST).save(os.path.join(root, "docs", "icon.png"))
