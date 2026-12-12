#!/usr/bin/env python3
"""Genere les images du menu PSP (ICON0.PNG 144x80, PIC1.PNG 480x272) de facon procedurale.
Aucune image externe : formes dessinees et police par defaut de Pillow (Aileron, domaine public CC0).
Usage : python3 scripts/make_assets.py  (necessite Pillow)"""
import math
import os
from PIL import Image, ImageDraw, ImageFont

OUT = os.path.join(os.path.dirname(__file__), "..", "assets")


def font(size):
    try:
        return ImageFont.load_default(size=size)
    except TypeError:  # Pillow ancien
        return ImageFont.load_default()


def scene(w, h, title_size, sub_size, show_sub):
    img = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(img)
    # ciel couchant
    for y in range(h):
        t = y / h
        r = int(240 - 150 * t); g = int(150 - 90 * t); b = int(80 + 40 * t)
        d.line([(0, y), (w, y)], fill=(r, g, b))
    # immeubles
    bx = 0
    k = 0
    while bx < w:
        bw = int(w * (0.08 + 0.04 * ((k * 7) % 3)))
        bh = int(h * (0.25 + 0.12 * ((k * 5) % 4)))
        col = [(60, 40, 50), (80, 50, 55), (50, 35, 45)][k % 3]
        d.rectangle([bx, int(h * 0.62) - bh, bx + bw, int(h * 0.62)], fill=col)
        for wy in range(int(h * 0.62) - bh + 6, int(h * 0.62) - 6, max(6, h // 30)):
            for wx in range(bx + 4, bx + bw - 4, max(6, w // 50)):
                if (wx * 13 + wy * 7) % 5 == 0:
                    d.rectangle([wx, wy, wx + 2, wy + 2], fill=(250, 210, 120))
        bx += bw + 2
        k += 1
    # terrain de terre battue avec lignes
    d.polygon([(0, h), (w, h), (int(w * 0.85), int(h * 0.6)), (int(w * 0.15), int(h * 0.6))], fill=(176, 104, 58))
    d.line([(int(w * 0.5), int(h * 0.6)), (int(w * 0.5), h)], fill=(250, 245, 230), width=max(1, w // 200))
    cx, cy = int(w * 0.5), int(h * 0.8)
    d.ellipse([cx - w // 10, cy - h // 18, cx + w // 10, cy + h // 18], outline=(250, 245, 230), width=max(1, w // 240))
    # but de handball a gauche
    gx, gy = int(w * 0.14), int(h * 0.66)
    d.rectangle([gx, gy - h // 7, gx + w // 9, gy], outline=(255, 255, 255), width=max(1, w // 160))
    # ballon
    r = max(4, h // 16)
    bxc, byc = int(w * 0.72), int(h * 0.74)
    d.ellipse([bxc - r, byc - r + h // 40, bxc + r, byc + r + h // 40], fill=(90, 50, 30))
    d.ellipse([bxc - r, byc - r, bxc + r, byc + r], fill=(250, 250, 250), outline=(20, 20, 20))
    for a in range(5):
        ang = a * 2 * math.pi / 5
        px, py = bxc + math.cos(ang) * r * 0.5, byc + math.sin(ang) * r * 0.5
        d.ellipse([px - r * 0.2, py - r * 0.2, px + r * 0.2, py + r * 0.2], fill=(20, 20, 20))
    # titre
    f1 = font(title_size)
    title = "DEKI"
    tw = d.textlength(title, font=f1)
    tx, ty = (w - tw) / 2, h * 0.06
    d.text((tx + 3, ty + 3), title, font=f1, fill=(0, 0, 0))
    d.text((tx, ty), title, font=f1, fill=(255, 200, 40))
    f2 = font(sub_size)
    sub = "FOOTBALL STREET"
    sw = d.textlength(sub, font=f2)
    d.text(((w - sw) / 2 + 2, ty + title_size * 1.05 + 2), sub, font=f2, fill=(0, 0, 0))
    d.text(((w - sw) / 2, ty + title_size * 1.05), sub, font=f2, fill=(255, 255, 255))
    if show_sub:
        f3 = font(max(10, sub_size // 2))
        t3 = "Football de rue africain - du 2v2 au 6v6"
        w3 = d.textlength(t3, font=f3)
        d.text(((w - w3) / 2, h * 0.50), t3, font=f3, fill=(255, 240, 220))
    return img


def main():
    os.makedirs(OUT, exist_ok=True)
    scene(144, 80, 30, 12, False).save(os.path.join(OUT, "ICON0.PNG"), optimize=True)
    scene(480, 272, 72, 28, True).save(os.path.join(OUT, "PIC1.PNG"), optimize=True)
    print("assets/ICON0.PNG et assets/PIC1.PNG generes")


if __name__ == "__main__":
    main()
