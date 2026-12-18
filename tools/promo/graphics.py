"""graphics.py: the brand graphics of the promotional video, drawn with Pillow (no third-party images).

Colors: VinaSofts violet #5937CC, ink #181620, off-white #F8F7F3 (the VinaSofts site) and the VinaText logo
(blue gradient #1E3A8A -> #0EA5E9, white V, amber cursor #FBBF24, doc/branding/vinatext-icon-proposal.svg).
Fonts: Segoe UI (the VinaSofts site font, installed with Windows).
"""
import os, math
from PIL import Image, ImageDraw, ImageFilter, ImageFont

FONTS = r'C:\Windows\Fonts'
INK, VIOLET, OFFWHITE = (24, 22, 32), (89, 55, 204), (248, 247, 243)
BLUE1, BLUE2, AMBER = (30, 58, 138), (14, 165, 233), (251, 191, 36)
LAVENDER = (201, 194, 255)


def font(size, weight='regular'):
    name = {'bold': 'segoeuib.ttf', 'semibold': 'seguisb.ttf', 'light': 'segoeuisl.ttf', 'regular': 'segoeui.ttf'}[weight]
    path = os.path.join(FONTS, name)
    if not os.path.exists(path): path = os.path.join(FONTS, 'segoeui.ttf')
    return ImageFont.truetype(path, size)


def logo(size):
    """the VinaText logo from its SVG geometry (viewBox 256), drawn 4x and reduced for smooth edges"""
    s = 4 * size / 256.0
    big = 4 * size
    grad = Image.new('RGBA', (big, big))
    gp = grad.load()
    for y in range(big):
        for x in range(0, big, 4):
            t = (x + y) / (2.0 * big)
            c = tuple(int(BLUE1[i] + (BLUE2[i] - BLUE1[i]) * t) for i in range(3)) + (255,)
            for k in range(4):
                if x + k < big: gp[x + k, y] = c
    mask = Image.new('L', (big, big), 0)
    ImageDraw.Draw(mask).rounded_rectangle((8 * s, 8 * s, 248 * s, 248 * s), radius=56 * s, fill=255)
    img = Image.new('RGBA', (big, big), (0, 0, 0, 0))
    img.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(img)
    d.polygon([(58 * s, 62 * s), (104 * s, 62 * s), (128 * s, 150 * s), (152 * s, 62 * s), (198 * s, 62 * s), (148 * s, 196 * s), (108 * s, 196 * s)], fill=(255, 255, 255, 255))
    d.rounded_rectangle((186 * s, 150 * s, 204 * s, 196 * s), radius=4 * s, fill=AMBER + (255,))
    return img.resize((size, size), Image.LANCZOS)


def background(w, h, seed=0):
    """ink to violet, with two soft glows in the logo blue and the brand violet"""
    img = Image.new('RGB', (w, h))
    px = img.load()
    for y in range(h):
        for x in range(0, w, 2):
            t = 0.55 * x / w + 0.45 * y / h
            c = (int(14 + 30 * t), int(12 + 14 * t), int(30 + 70 * t))
            px[x, y] = c
            if x + 1 < w: px[x + 1, y] = c
    glow = Image.new('RGB', (w, h), (0, 0, 0))
    g = ImageDraw.Draw(glow)
    r = int(max(w, h) * 0.38)
    cx, cy = (int(w * 0.86), int(h * 0.12)) if seed % 2 == 0 else (int(w * 0.14), int(h * 0.88))
    g.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(14, 120, 200))
    cx2, cy2 = (int(w * 0.12), int(h * 0.95)) if seed % 2 == 0 else (int(w * 0.9), int(h * 0.05))
    g.ellipse((cx2 - r, cy2 - r, cx2 + r, cy2 + r), fill=VIOLET)
    glow = glow.filter(ImageFilter.GaussianBlur(r * 0.45))
    return Image.blend(img, Image.composite(glow, img, Image.new('L', (w, h), 255)), 0.30)


def stage(bg, rect, radius=18):
    """a shadow and a thin border around the place of the application footage"""
    x, y, w, h = rect
    sh = Image.new('L', bg.size, 0)
    ImageDraw.Draw(sh).rounded_rectangle((x - 6, y + 10, x + w + 6, y + h + 22), radius=radius + 6, fill=150)
    sh = sh.filter(ImageFilter.GaussianBlur(22))
    out = Image.composite(Image.new('RGB', bg.size, (4, 3, 10)), bg, sh)
    ImageDraw.Draw(out).rounded_rectangle((x - 2, y - 2, x + w + 2, y + h + 2), radius=radius, outline=(120, 105, 220), width=2)
    return out


def text_layer(w, h, items):
    """items: (text, font, (x, y), color, anchor). A soft shadow under every text."""
    img = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    shadow = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    ds, d = ImageDraw.Draw(shadow), ImageDraw.Draw(img)
    for text, f, (x, y), color, anchor in items:
        ds.text((x, y + 3), text, font=f, fill=(0, 0, 0, 170), anchor=anchor)
        d.text((x, y), text, font=f, fill=color, anchor=anchor)
    shadow = shadow.filter(ImageFilter.GaussianBlur(5))
    return Image.alpha_composite(shadow, img)


def title(w, h, heading, sub, size=50, sub_size=28, x=0, y=0):
    """a scene title: an amber accent bar, the heading and a lavender secondary line"""
    img = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    fh, fs = font(size, 'bold'), font(sub_size, 'semibold')
    bar_h = size + (sub_size + 10 if sub else 0)
    d.rounded_rectangle((x, y + 6, x + 7, y + 6 + bar_h), radius=3, fill=AMBER + (255,))
    t = text_layer(w, h, [(heading, fh, (x + 24, y), (255, 255, 255, 255), 'la')] +
                   ([(sub, fs, (x + 26, y + size + 12), LAVENDER + (255,), 'la')] if sub else []))
    return Image.alpha_composite(img, t)


def pill(text, size=30, fg=(255, 255, 255), bg=VIOLET, pad=(26, 12)):
    f = font(size, 'semibold')
    l, t, r, b = f.getbbox(text)
    w, h = r - l + 2 * pad[0] + 22, size + 2 * pad[1] + 6
    img = Image.new('RGBA', (w + 20, h + 20), (0, 0, 0, 0))
    sh = Image.new('L', img.size, 0)
    ImageDraw.Draw(sh).rounded_rectangle((10, 14, 10 + w, 14 + h), radius=h // 2, fill=120)
    img.putalpha(sh.filter(ImageFilter.GaussianBlur(6)))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((10, 10, 10 + w, 10 + h), radius=h // 2, fill=bg + (240,), outline=(255, 255, 255, 60), width=1)
    d.ellipse((10 + pad[0] - 2, 10 + h // 2 - 6, 10 + pad[0] + 10, 10 + h // 2 + 6), fill=AMBER + (255,))
    d.text((10 + pad[0] + 22, 10 + h // 2), text, font=f, fill=fg + (255,), anchor='lm')
    return img


def rounded(img, radius):
    m = Image.new('L', img.size, 0)
    ImageDraw.Draw(m).rounded_rectangle((0, 0, img.size[0] - 1, img.size[1] - 1), radius=radius, fill=255)
    out = img.convert('RGBA'); out.putalpha(m)
    return out


def ease(t):
    t = max(0.0, min(1.0, t))
    return 1 - (1 - t) ** 3
