"""preview_icon_test.py: Preview File mode. Selecting a file in the File Explorer shows it in the preview tab; the tab must
show the icon of that file, the same as the File Explorer does (the bug: it kept another icon).

The icon of the File Explorer is cut from its window, the icon of the tab from the window of the main frame (its own
windows only). Both are compared by their colours, so the test sees what the user sees.
"""
import ctypes as C
from ctypes import wintypes as W
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fixtures  # noqa: E402
import vt  # noqa: E402
from regression_test import grab_rect  # noqa: E402
from vt import H, R, cls, kids, post, send, u, wait  # noqa: E402

TVM_GETNEXTITEM, TVM_SELECTITEM, TVM_GETITEMRECT, TVM_GETITEMW, TVM_ENSUREVISIBLE = 0x110A, 0x110B, 0x1104, 0x113E, 0x1114
WM_GETICON = 0x7F
FILES = ['a.py', 'b.json', 'c.html', 'd.cpp', 'e.css', 'f.js', 'g.xml', 'h.md', 'i.yml', 'j.txt', 'k.java', 'l.sql', 'CMakeLists.txt', 'm.unknownext']


class Tree:
    def __init__(self, app):
        self.app = app
        self.h = [c for c in kids(app.main) if cls(c) == 'SysTreeView32' and vt.visible(c)][0]

    def text(self, item):
        m = self.app.alloc(2048)
        try:
            # TVITEMW: mask, hItem, state, stateMask, pszText, cchTextMax, ...
            b = (1).to_bytes(8, 'little') + item.to_bytes(8, 'little') + bytes(8) + (m + 256).to_bytes(8, 'little') + (500).to_bytes(4, 'little') + bytes(40)
            self.app.write(m, b); send(self.h, TVM_GETITEMW, 0, m)
            return self.app.read(m + 256, 1000).decode('utf-16-le', 'replace').split('\0')[0]
        finally: self.app.free(m)

    def siblings(self):
        i = send(self.h, TVM_GETNEXTITEM, 9, 0)                       # the selected item, then its folder's files
        i = send(self.h, TVM_GETNEXTITEM, 4, send(self.h, TVM_GETNEXTITEM, 3, i))
        r = {}
        while i: r[self.text(i)] = i; i = send(self.h, TVM_GETNEXTITEM, 1, i)
        return r

    def icon_rect(self, item):
        """the screen rectangle of the item's icon: left of its text"""
        m = self.app.alloc(16)
        try:
            self.app.write(m, item.to_bytes(8, 'little') + bytes(8)); send(self.h, TVM_GETITEMRECT, 1, m)
            b = self.app.read(m, 16)
        finally: self.app.free(m)
        l, t, _, e = (int.from_bytes(b[i:i + 4], 'little', signed=True) for i in (0, 4, 8, 12))
        p = W.POINT(l, t); u.ClientToScreen(H(self.h), C.byref(p))
        return p.x - (e - t) - 2, p.y, p.x - 2, p.y + e - t


def grab(app):
    r = W.RECT(); u.GetWindowRect(H(app.main), C.byref(r))
    return grab_rect(app.main, (r.left, r.top, r.right, r.bottom)).convert('RGB'), r.left, r.top


def strip_box(app, x0, y0):
    """the row of the document tabs: above the active document"""
    r = W.RECT(); u.GetWindowRect(H(app.mdi()), C.byref(r))
    f = W.RECT(); u.GetWindowRect(H(app.active_frame()), C.byref(f))
    return r.left - x0, f.top - y0 - 60, r.right - x0, f.top - y0 + 4


def contains(strip, icon):
    """how much of the icon (its pixels that are not background) is found at the best place of the strip: 0 to 1"""
    w, h = icon.size; bg = icon.getpixel((0, 0)); px, st = icon.load(), strip.load()
    far = lambda a, b: max(abs(a[i] - b[i]) for i in range(3)) > 24
    pts = [(x, y) for x in range(w) for y in range(h) if max(px[x, y]) - min(px[x, y]) > 60 and far(px[x, y], bg)]
    if len(pts) < 20: return -1
    x1, y1 = min(x for x, y in pts), min(y for x, y in pts)
    pts = [(x - x1, y - y1) + px[x, y] for x, y in pts]
    iw, ih = max(p[0] for p in pts) + 1, max(p[1] for p in pts) + 1
    best = 0                                        # edges are mixed with the background: the right icon gives 0.75 or more, another one 0.3
    few = pts[::max(1, len(pts) // 12)]
    for oy in range(strip.height - ih):
        for ox in range(strip.width - iw):
            if sum(far(st[ox + a, oy + b], (c, d, e)) for a, b, c, d, e in few) > len(few) // 2: continue
            best = max(best, sum(not far(st[ox + a, oy + b], (c, d, e)) for a, b, c, d, e in pts) / len(pts))
    return best


def main():
    s = vt.Suite('preview_icon', 'regression')
    with vt.Isolation(settings={'EnablePreviewFile': 1}) as iso:
        paths = [iso.file('proj/' + n, 'x = 1\n') for n in FILES]
        fixtures.png(os.path.join(iso.fixtures, 'proj', 'n.png'))
        app = vt.App([iso.file('start.ini', 'start\n')])
        try:
            app.open_files([paths[0]]); wait(lambda: app.activate('a.py'), 10)
            app.cmd(R['ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER'], 1.5)
            t = Tree(app); items = t.siblings()
            # the icons of the File Explorer, all while another row is selected (a blue icon is lost on the blue selection)
            send(t.h, TVM_ENSUREVISIBLE, 0, items['n.png'])
            def cut():
                img, x0, y0 = grab(app); r = {}
                for n in FILES[1:] + ['n.png']:
                    l, a, e, b = t.icon_rect(items[n]); r[n] = img.crop((l - x0, a - y0, e - x0, b - y0))
                # every icon is painted (the tree can still scroll or load): colours, and the same twice
                return r if all(any(max(p) - min(p) > 60 for p in i.getdata()) for i in r.values()) else None
            first = wait(cut, 20); icons = wait(lambda: (lambda c: c if c and first and all(c[n].tobytes() == first[n].tobytes() for n in c) else None)(cut()), 10) or cut()
            if not s.check('the File Explorer shows an icon for every file', icons): return s.finish()
            for n in FILES[1:] + ['n.png', 'b.json', 'd.cpp']:
                send(t.h, TVM_ENSUREVISIBLE, 0, items[n]); send(t.h, TVM_SELECTITEM, 9, items[n])
                if not s.check('%s: previewed' % n, wait(lambda: vt.txt(app.active_frame()) == n, 10), app.titles()): continue
                img, x0, y0 = grab(app)
                if len(sys.argv) > 1: img.save(os.path.join(sys.argv[1], 'icons-%s.png' % n))      # pictures for a look
                score = contains(img.crop(strip_box(app, x0, y0)), icons[n])
                s.check('%s: the tab shows the icon of the File Explorer' % n, score > .6, round(score, 2))
            s.check('one preview tab for the text files, one for the picture', len([x for x in app.titles() if x]) <= 4, app.titles())
        finally:
            s.check('VinaText closes', app.close() == 0)
    return s.finish()


if __name__ == '__main__':
    sys.exit(main())
