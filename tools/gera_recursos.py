#!/usr/bin/env python3
"""Gera arm9/source/recursos.h: fontes, texturas e icone do menu.
Uso: gera_recursos.py Nunito.ttf"""
import sys, os
from PIL import Image, ImageDraw, ImageFont, ImageFilter
ttf = sys.argv[1]
raiz = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
chars = [chr(c) for c in list(range(0x20, 0x7F)) + list(range(0xA0, 0x180))] + list("–—‘’“”•…™€")
chars = sorted(set(chars))
cab = ["// Gerado por tools/gera_recursos.py. Nao edite.", "#pragma once", "#include <nds/ndstypes.h>",
       "typedef struct { u16 cod; u8 w, h; s8 x, y; u8 av; u32 off; } Glifo;",
       "typedef struct { const Glifo *g; const u8 *px; u16 n; u8 altura, asc; } Fonte;"]
out = ["// Gerado por tools/gera_recursos.py. Nao edite.", '#include "recursos.h"', "#include <nds.h>"]

def arr(tipo, nome, vals):
    out.append(f"const {tipo} {nome}[] ALIGN(4) = {{" + ",".join(map(str, vals)) + "};")
    cab.append(f"extern const {tipo} {nome}[{len(vals)}];")

def fonte(nome, tam, peso):
    f = ImageFont.truetype(ttf, tam)
    f.set_variation_by_axes([peso])
    asc, desc = f.getmetrics()
    px, gl = [], []
    for c in chars:
        x0, y0, x1, y1 = f.getbbox(c)
        w, h = max(0, x1 - x0), max(0, y1 - y0)
        off = len(px)
        if c in " \u00a0":
            w = h = 0
        if w and h:
            im = Image.new("L", (w, h))
            ImageDraw.Draw(im).text((-x0, -y0), c, font=f, fill=255)
            px += [min(32, (v * 32 + 127) // 255) for v in im.tobytes()]
        gl.append(f"{{{ord(c)},{w},{h},{x0},{y0},{round(f.getlength(c))},{off}}}")
    arr("u8", f"px_{nome}", px)
    out.append(f"static const Glifo gl_{nome}[] = {{" + ",".join(gl) + "};")
    cab.append(f"extern const Fonte fonte_{nome};")
    out.append(f"const Fonte fonte_{nome} = {{gl_{nome}, px_{nome}, {len(gl)}, {asc+desc}, {asc}}};")

fonte("grande", 17, 800)
fonte("media", 13, 800)
fonte("pequena", 11, 700)

def a5i3(nome, im):  # mascara branca com 5 bits de alfa
    arr("u8", nome, [(v >> 3) << 3 for v in im.tobytes()])

S = 8
def mascara(w, h, fn):
    im = Image.new("L", (w * S, h * S))
    fn(ImageDraw.Draw(im), S)
    return im.resize((w, h), Image.LANCZOS)

def coracao(d, s):
    d.ellipse((3*s, 5*s, 17*s, 19*s), fill=255)
    d.ellipse((15*s, 5*s, 29*s, 19*s), fill=255)
    d.polygon([(4.4*s, 15.5*s), (27.6*s, 15.5*s), (16*s, 28*s)], fill=255)
    d.rectangle((10*s, 10*s, 22*s, 17*s), fill=255)
cor = mascara(32, 32, coracao)
a5i3("tex_coracao", cor)
a5i3("tex_disco", mascara(32, 32, lambda d, s: d.ellipse((s, s, 31*s, 31*s), fill=255)))
a5i3("tex_bolinhas", mascara(32, 32, lambda d, s: (d.ellipse((5*s, 5*s, 12*s, 12*s), fill=255), d.ellipse((21*s, 21*s, 28*s, 28*s), fill=255))))
p = cor.resize((12, 12), Image.LANCZOS)
arr("u8", "px_coracao", [min(32, (v * 32 + 127) // 255) for v in p.tobytes()])
som = Image.new("L", (64, 64)); ImageDraw.Draw(som).rounded_rectangle((9, 9, 54, 54), 6, fill=255)
a5i3("tex_sombra", som.filter(ImageFilter.GaussianBlur(4)))
# moldura 128x128, 2 bits por pixel, cantos arredondados
m = Image.new("L", (128, 128)); ImageDraw.Draw(m).rounded_rectangle((0, 0, 127, 127), 7, fill=255)
b = m.tobytes()
arr("u8", "tex_moldura", [sum((1 if b[i+k] > 127 else 0) << (2*k) for k in range(4)) for i in range(0, len(b), 4)])
for arq, linhas in (("recursos.h", cab), ("recursos.c", out)):
    with open(os.path.join(raiz, "arm9/source", arq), "w") as f:
        f.write("\n".join(linhas) + "\n")

# icone do menu: duas capas e um coracao
ic = Image.new("RGB", (32*S, 32*S), (255, 0, 255)); d = ImageDraw.Draw(ic)
d.rounded_rectangle((9*S, 3*S, 29*S, 23*S), 3*S, fill=(70, 150, 190))
d.rounded_rectangle((3*S, 7*S, 25*S, 29*S), 3*S, fill=(255, 255, 255))
d.rounded_rectangle((5*S, 9*S, 23*S, 27*S), 2*S, fill=(240, 100, 110))
d.ellipse((8*S, 13*S, 14.6*S, 19.6*S), fill=(255,)*3); d.ellipse((13.4*S, 13*S, 20*S, 19.6*S), fill=(255,)*3)
d.polygon([(8.6*S, 17.8*S), (19.4*S, 17.8*S), (14*S, 24*S)], fill=(255,)*3)
ic = ic.resize((32, 32), Image.NEAREST).quantize(15)
pal = ic.getpalette()[:45]; pal += [0] * (45 - len(pal)); idx = ic.tobytes()
mag = min(range(15), key=lambda i: abs(pal[i*3]-255)+pal[i*3+1]+abs(pal[i*3+2]-255))
novo = Image.new("P", (32, 32)); troca = lambda v: 0 if v == mag else (v + 1)
novo.putdata([troca(v) for v in idx]); novo.putpalette([255, 0, 255] + pal + [0]*(768-48))
novo.save(os.path.join(raiz, "icone.bmp"), bits=4)
