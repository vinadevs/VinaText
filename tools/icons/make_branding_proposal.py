"""Generates the VinaText application icon. Copy the .ico to res/app.ico and webpage/img/app.ico to use it.

usage: python tools/icons/make_branding_proposal.py <output dir>
Writes vinatext-icon-proposal.svg (vector source), vinatext-icon-proposal.ico (16..256 px candidate),
preview PNGs of every size on light and dark backgrounds, and a contact sheet.
Design: the recognizable "V" of the current icon, drawn as two bold strokes, with a text caret (an editor's
cursor) on a rounded tile with an indigo -> sky gradient. Original artwork; no third-party logo is used.
"""
import os
import sys
from PIL import Image, ImageDraw

SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]
TOP, BOTTOM = (30, 58, 138), (14, 165, 233)      # indigo-800 -> sky-500
CARET = (251, 191, 36)                            # amber
SVG = '''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256">
  <defs>
    <linearGradient id="bg" x1="0" y1="0" x2="1" y2="1">
      <stop offset="0" stop-color="#1E3A8A"/>
      <stop offset="1" stop-color="#0EA5E9"/>
    </linearGradient>
  </defs>
  <rect x="8" y="8" width="240" height="240" rx="56" fill="url(#bg)"/>
  <path d="M58 62 L104 62 L128 150 L152 62 L198 62 L148 196 L108 196 Z" fill="#FFFFFF"/>
  <rect x="186" y="150" width="18" height="46" rx="4" fill="#FBBF24"/>
</svg>
'''


def draw(size):
    s = 1024
    img = Image.new('RGBA', (s, s), (0, 0, 0, 0))
    # gradient tile
    grad = Image.new('RGBA', (s, s))
    gp = grad.load()
    for y in range(s):
        for x in range(s):
            t = (x + y) / (2 * (s - 1))
            gp[x, y] = tuple(int(TOP[i] + (BOTTOM[i] - TOP[i]) * t) for i in range(3)) + (255,)
    mask = Image.new('L', (s, s), 0)
    ImageDraw.Draw(mask).rounded_rectangle([32, 32, s - 32, s - 32], radius=224, fill=255)
    img.paste(grad, (0, 0), mask)
    d = ImageDraw.Draw(img)
    k = s / 256.0
    d.polygon([(58 * k, 62 * k), (104 * k, 62 * k), (128 * k, 150 * k), (152 * k, 62 * k), (198 * k, 62 * k), (148 * k, 196 * k), (108 * k, 196 * k)],
              fill=(255, 255, 255, 255))
    d.rounded_rectangle([186 * k, 150 * k, 204 * k, 196 * k], radius=4 * k, fill=CARET + (255,))
    if size <= 24:
        # small sizes: thicker strokes keep the V readable after downsampling
        d.polygon([(48 * k, 56 * k), (110 * k, 56 * k), (128 * k, 130 * k), (146 * k, 56 * k), (208 * k, 56 * k), (154 * k, 204 * k), (102 * k, 204 * k)],
                  fill=(255, 255, 255, 255))
    return img.resize((size, size), Image.LANCZOS)


def main(out):
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, 'vinatext-icon-proposal.svg'), 'w', encoding='utf-8').write(SVG)
    images = {sz: draw(sz) for sz in SIZES}
    images[256].save(os.path.join(out, 'vinatext-icon-proposal.ico'), sizes=[(sz, sz) for sz in SIZES])
    # contact sheet: every size on a light and on a dark background
    pad = 16
    width = sum(SIZES) + pad * (len(SIZES) + 1)
    sheet = Image.new('RGBA', (width, 2 * (256 + 2 * pad)), (255, 255, 255, 255))
    ImageDraw.Draw(sheet).rectangle([0, 256 + 2 * pad, width, sheet.height], fill=(32, 32, 32, 255))
    x = pad
    for sz in SIZES:
        for row in range(2):
            y = row * (256 + 2 * pad) + pad + (256 - sz)
            sheet.alpha_composite(images[sz], (x, y))
        x += sz + pad
    sheet.save(os.path.join(out, 'vinatext-icon-proposal-sheet.png'))
    for sz in (16, 32, 256):
        images[sz].save(os.path.join(out, 'vinatext-icon-proposal-%d.png' % sz))
    print('proposal written to', out)


if __name__ == '__main__':
    main(sys.argv[1])
