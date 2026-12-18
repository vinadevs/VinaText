"""Inventory of the graphical resources of VinaText (icons, bitmaps, toolbars, image lists, markers).

usage: python tools/icons/audit_icons.py <repo root> <output .json>
The JSON is the input of tools/icons/build_inventory.py, which adds the replacement mapping and writes
doc/dev/icon_inventory.md.
"""
import glob
import json
import os
import re
import struct
import sys


def ico_sizes(path):
    try:
        data = open(path, 'rb').read()
        reserved, kind, count = struct.unpack_from('<HHH', data, 0)
        sizes = []
        for i in range(count):
            w, h, colors, _, planes, bpp, size, offset = struct.unpack_from('<BBBBHHII', data, 6 + i * 16)
            sizes.append('%dx%d/%dbpp' % (w or 256, h or 256, bpp))
        return sizes
    except Exception as e:
        return ['unreadable: %s' % e]


def bmp_size(path):
    try:
        data = open(path, 'rb').read(54)
        w, h = struct.unpack_from('<ii', data, 18)
        bpp = struct.unpack_from('<H', data, 28)[0]
        return '%dx%d/%dbpp' % (w, abs(h), bpp)
    except Exception as e:
        return 'unreadable: %s' % e


def main(root, out):
    rc = open(os.path.join(root, 'src', 'VinaText.rc'), encoding='utf-8', errors='replace').read()
    sources = {}
    for f in glob.glob(os.path.join(root, 'src', '*.cpp')) + glob.glob(os.path.join(root, 'src', '*.h')) + glob.glob(os.path.join(root, 'src', 'PromptStudio', 'UI', '*.cpp')):
        name = os.path.basename(f)
        if name.lower() in ('resource.h',):
            continue
        sources[name] = open(f, encoding='utf-8', errors='replace').read().split('\n')

    def usages(symbol):
        hits = []
        rx = re.compile(r'\b' + re.escape(symbol) + r'\b')
        for name, lines in sources.items():
            for i, line in enumerate(lines):
                if rx.search(line):
                    hits.append('%s:%d' % (name, i + 1))
        return hits

    resources = []
    for m in re.finditer(r'^(\w+)\s+(ICON|BITMAP|CURSOR)\s+"([^"]+)"', rc, re.M):
        rid, kind, file = m.groups()
        path = os.path.normpath(os.path.join(root, 'src', file.replace('\\\\', os.sep)))
        info = {'id': rid, 'kind': kind, 'file': os.path.relpath(path, root).replace(os.sep, '/'),
                'exists': os.path.exists(path), 'usages': usages(rid)}
        if kind == 'ICON' and os.path.exists(path):
            info['sizes'] = ico_sizes(path)
        elif kind == 'BITMAP' and os.path.exists(path):
            info['sizes'] = [bmp_size(path)]
        resources.append(info)

    toolbars = []
    for m in re.finditer(r'^(\w+)\s+TOOLBAR\s+(\d+),\s*(\d+)\s*\nBEGIN\n(.*?)^END', rc.replace('\r\n', '\n'), re.M | re.S):
        rid, w, h, body = m.groups()
        buttons = []
        image = 0
        for line in body.split('\n'):
            line = line.strip()
            if line.startswith('BUTTON'):
                cmd = line.split()[1]
                buttons.append({'command': cmd, 'image': image})
                image += 1
            elif line.startswith('SEPARATOR'):
                buttons.append({'separator': True})
        toolbars.append({'id': rid, 'button_size': '%sx%s' % (w, h), 'buttons': buttons, 'usages': usages(rid)})

    code = {}
    patterns = {
        'LoadIcon': r'LoadIcon\(\s*(\w+)',
        'LoadImage': r'LoadImage\(',
        'LoadBitmap': r'LoadBitmap\(\s*(\w+)?',
        'CImageList::Create': r'\.Create\(\s*\d+\s*,\s*\d+\s*,\s*ILC_',
        'SetImageList': r'SetImageList\(',
        'SHGetFileInfo icon': r'SHGetFileInfo\(',
        'SetIcon': r'SetIcon\(',
        'SCI_MARKERDEFINE': r'SCI_MARKERDEFINE\w*',
        'ExtractIcon': r'ExtractIcon\w*\(',
    }
    for label, pat in patterns.items():
        rx = re.compile(pat)
        hits = []
        for name, lines in sources.items():
            for i, line in enumerate(lines):
                if rx.search(line):
                    hits.append({'at': '%s:%d' % (name, i + 1), 'code': line.strip()[:160]})
        code[label] = hits

    json.dump({'resources': resources, 'toolbars': toolbars, 'code': code}, open(out, 'w', encoding='utf-8'), indent=1)
    print('%d resources, %d toolbars, %d code sites' % (len(resources), len(toolbars), sum(len(v) for v in code.values())))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
