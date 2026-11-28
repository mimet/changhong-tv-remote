"""Icona: telecomando su sfondo blu. Genera foreground/background adattivi (432 px) e icona legacy (192 px)."""
from PIL import Image, ImageDraw
import sys
SS = 4  # supersampling

def background(n):
    im = Image.new('RGB', (n, n))
    d = ImageDraw.Draw(im)
    for y in range(n):  # gradiente diagonale semplice (verticale)
        t = y / (n - 1)
        c = tuple(int(a + (b - a) * t) for a, b in zip((48, 104, 226), (22, 44, 120)))
        d.line([(0, y), (n, y)], fill=c)
    return im

def remote(n, scale):
    """telecomando centrato; scale = frazione del lato occupata in altezza"""
    S = n * SS
    im = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    h = S * scale; w = h * 0.42
    x0, y0 = (S - w) / 2, (S - h) / 2
    r = w * 0.28
    # ombra
    d.rounded_rectangle([x0 + S * 0.012, y0 + S * 0.02, x0 + w + S * 0.012, y0 + h + S * 0.02], r, fill=(0, 0, 0, 90))
    d.rounded_rectangle([x0, y0, x0 + w, y0 + h], r, fill=(30, 34, 42, 255), outline=(225, 230, 238, 255), width=int(S * 0.012))
    cx = S / 2
    # accensione
    pr = w * 0.12
    py = y0 + h * 0.12
    d.ellipse([cx + w * 0.18 - pr, py - pr, cx + w * 0.18 + pr, py + pr], fill=(226, 60, 60, 255))
    # croce direzionale
    dr = w * 0.33; dy = y0 + h * 0.36
    d.ellipse([cx - dr, dy - dr, cx + dr, dy + dr], fill=(206, 212, 222, 255))
    ir = dr * 0.42
    d.ellipse([cx - ir, dy - ir, cx + ir, dy + ir], fill=(52, 98, 196, 255))
    # tastierino
    br = w * 0.075
    for row in range(3):
        for col in range(3):
            bx = cx + (col - 1) * w * 0.25; by = y0 + h * (0.62 + row * 0.1)
            d.ellipse([bx - br, by - br, bx + br, by + br], fill=(150, 158, 172, 255))
    return im.resize((n, n), Image.LANCZOS)

out = sys.argv[1]
background(432).save(out + '/ic_bg.png', optimize=True)
remote(432, 0.56).save(out + '/ic_fg.png', optimize=True)
# legacy: quadrato arrotondato con lo stesso disegno
L = 192
mask = Image.new('L', (L * SS, L * SS), 0)
ImageDraw.Draw(mask).rounded_rectangle([0, 0, L * SS - 1, L * SS - 1], L * SS * 0.22, fill=255)
mask = mask.resize((L, L), Image.LANCZOS)
leg = background(L).convert('RGBA')
leg.alpha_composite(remote(L, 0.78))
leg.putalpha(mask)
leg.save(out + '/ic_launcher.png', optimize=True)
# anteprima per controllo: icona adattiva ritagliata a cerchio
pv = background(432).convert('RGBA'); pv.alpha_composite(remote(432, 0.56))
m = Image.new('L', (432, 432), 0); ImageDraw.Draw(m).ellipse([72, 72, 360, 360], fill=255)
pv.putalpha(m); pv.crop((72, 72, 360, 360)).save(out + '/preview_round.png')
