#!/usr/bin/env python3
"""Genere src/font_data.c : deux planches de glyphes lisses (4 bits d'alpha) a partir d'Inter
(SIL Open Font License 1.1). Petite police : texte courant ; grande : titres en gras italique.
Usage : python3 scripts/make_font.py [dossier_des_polices_inter]"""
import sys, os
from PIL import Image, ImageDraw, ImageFont

FONT_DIR = sys.argv[1] if len(sys.argv) > 1 else "/usr/share/fonts/opentype/inter"
CHARS = [chr(c) for c in range(32, 127)] + list("àâäçéèêëîïôöùûüÿÀÂÄÇÉÈÊËÎÏÔÖÙÛÜŸœŒæÆ«»°’…•ñÑáíóúÁÍÓÚ€")
SIZES = [  # nom, fichier, taille em (px), largeur de la planche
    ("small", "Inter-SemiBold.otf", 11, 256),
    ("large", "InterDisplay-ExtraBoldItalic.otf", 30, 512),
]

def build(name, file, em, tex_w):
    font = ImageFont.truetype(os.path.join(FONT_DIR, file), em)
    ascent, descent = font.getmetrics()
    glyphs, x, y, row_h = [], 1, 1, 0
    images = []
    for ch in CHARS:
        bbox = font.getbbox(ch, anchor="ls")          # par rapport a la ligne de base
        adv = font.getlength(ch)
        if bbox[2] <= bbox[0]:
            bbox = (0, 0, 0, 0)
        w, h = bbox[2] - bbox[0] + 2, bbox[3] - bbox[1] + 2
        if x + w + 1 > tex_w:
            x, y, row_h = 1, y + row_h + 1, 0
        img = Image.new("L", (max(w, 1), max(h, 1)), 0)
        ImageDraw.Draw(img).text((1 - bbox[0], 1 - bbox[1]), ch, font=font, fill=255, anchor="ls")
        images.append((img, x, y))
        glyphs.append((ord(ch), x, y, w, h, bbox[0] - 1, bbox[1] - 1, round(adv * 4)))
        x += w + 1
        row_h = max(row_h, h)
    tex_h = 1
    while tex_h < y + row_h + 1:
        tex_h *= 2
    atlas = Image.new("L", (tex_w, tex_h), 0)
    for img, gx, gy in images:
        atlas.paste(img, (gx, gy))
    px = atlas.load()
    data = bytearray()
    for yy in range(tex_h):
        for xx in range(0, tex_w, 2):
            lo = (px[xx, yy] + 8) // 17
            hi = (px[xx + 1, yy] + 8) // 17
            data.append(min(lo, 15) | (min(hi, 15) << 4))
    cap = -font.getbbox("H", anchor="ls")[1]
    return glyphs, tex_w, tex_h, data, cap, atlas

out = ['/* Genere par scripts/make_font.py a partir d\'Inter (SIL Open Font License 1.1). Ne pas modifier. */',
       '#include "font.h"', '']
codes = None
for name, file, em, tw in SIZES:
    glyphs, w, h, data, cap, atlas = build(name, file, em, tw)
    atlas.save(f"/tmp/font_{name}.png") if os.access("/tmp", os.W_OK) else None
    codes = [g[0] for g in glyphs]
    out.append(f"static const unsigned char {name}_tex[{len(data)}] __attribute__((aligned(16))) = {{")
    for i in range(0, len(data), 24):
        out.append("    " + ", ".join(str(b) for b in data[i:i + 24]) + ",")
    out.append("};")
    out.append(f"static const FontGlyph {name}_glyphs[FONT_GLYPHS] = {{")
    for g in glyphs:
        out.append(f"    {{ {g[1]}, {g[2]}, {g[3]}, {g[4]}, {g[5]}, {g[6]}, {g[7]} }},")
    out.append("};")
    out.append(f"const FontFace font_{name} = {{ {name}_tex, {name}_glyphs, {w}, {h}, {em}, {cap} }};")
    out.append("")
out.insert(3, f"const unsigned short font_codes[FONT_GLYPHS] = {{ {', '.join(str(c) for c in codes)} }};\n")
src = "\n".join(out) + "\n"
open(os.path.join(os.path.dirname(__file__), "..", "src", "font_data.c"), "w").write(src)
print(f"{len(CHARS)} glyphes")
