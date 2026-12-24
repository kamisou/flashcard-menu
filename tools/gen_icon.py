#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Generates icon.bmp (DS banner, 32x32, 16 colors) and docs/icon.png (enlarged).
Original drawing: three covers in a carousel, the front one with a play button."""
import os
from PIL import Image, ImageDraw

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
# color 0 is transparent in the banner
colors = [(255, 0, 255), (28, 32, 66), (255, 255, 255), (70, 190, 190), (44, 130, 150),
         (250, 190, 70), (200, 135, 40), (240, 90, 110), (180, 55, 90), (255, 150, 160)]
OUTLINE, WHITE, TEAL, TEAL_D, YELLOW, YELLOW_D, PINK, PINK_D, PINK_L = range(1, 10)
im = Image.new("P", (32, 32), 0)
d = ImageDraw.Draw(im)

def card(x0, y0, x1, y1, color, shade):
    d.rounded_rectangle((x0, y0, x1, y1), 2, fill=color, outline=OUTLINE)
    d.rectangle((x0 + 1, y1 - 4, x1 - 1, y1 - 1), fill=shade)

card(1, 6, 13, 25, TEAL, TEAL_D)
card(18, 6, 30, 25, YELLOW, YELLOW_D)
d.rounded_rectangle((7, 2, 24, 29), 3, fill=WHITE, outline=OUTLINE)
d.rectangle((9, 4, 22, 23), fill=PINK)
d.rectangle((9, 19, 22, 23), fill=PINK_D)
d.line((9, 4, 22, 4), fill=PINK_L)
d.polygon([(13, 8), (13, 18), (19, 13)], fill=WHITE)
for x in (12, 15, 18):                       # carousel dots
    d.rectangle((x, 26, x + 1, 27), fill=PINK if x == 15 else OUTLINE)

pal = [v for c in colors for v in c]
im.putpalette(pal + [0] * (768 - len(pal)))
im.save(os.path.join(root, "icon.bmp"), bits=4)
large = im.convert("RGBA")
large.putdata([(0, 0, 0, 0) if i == 0 else colors[i] + (255,) for i in list(im.getdata())])
large.resize((256, 256), Image.NEAREST).save(os.path.join(root, "docs", "icon.png"))
