"""What the localization tests share: switching the language as a person does (Settings > Language > Apply), pictures of
windows and the texts they show. Window messages go to the test's own VinaText only (tests/release/vt.py)."""
import ctypes as C
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'tests', 'release'))
import vt  # noqa: E402
from vt import H, R, cls, gettext, kids, post, send, txt, u, visible, wait  # noqa: E402,F401

g = C.windll.gdi32
TAGS = ['en-US', 'vi-VN', 'zh-CN', 'ja-JP', 'ko-KR', 'es-ES', 'fr-FR', 'de-DE', 'ru-RU']
PACKS = os.path.join(os.path.dirname(vt.EXE), 'Packages', 'localization')
CB_GETCOUNT, CB_GETCURSEL, CB_SETCURSEL, LB_GETCOUNT, LB_SETCURSEL, LB_GETTEXT = 0x146, 0x147, 0x14E, 0x18B, 0x186, 0x189
WM_COMMAND = 0x111


def pack(tag): return json.load(open(os.path.join(PACKS, tag + '.json'), encoding='utf-8'))['strings']


def picture(h):
    from PIL import Image
    for d, f in ((u, 'GetDC'), (g, 'CreateCompatibleDC'), (g, 'CreateCompatibleBitmap'), (g, 'SelectObject')): getattr(d, f).restype = H
    class RECT(C.Structure): _fields_ = [(n, C.c_long) for n in ('left', 'top', 'right', 'bottom')]
    r = RECT(); u.GetWindowRect(H(h), C.byref(r)); w, n = r.right - r.left, r.bottom - r.top
    dc = u.GetDC(None); m = g.CreateCompatibleDC(H(dc)); b = g.CreateCompatibleBitmap(H(dc), w, n); g.SelectObject(H(m), H(b))
    u.PrintWindow(H(h), H(m), 2)
    info, data = C.create_string_buffer(struct.pack('<IiiHHIIiiII', 40, w, -n, 1, 32, 0, 0, 0, 0, 0, 0)), C.create_string_buffer(w * n * 4)
    g.GetDIBits(H(m), H(b), 0, n, data, info, 0)
    g.DeleteObject(H(b)); g.DeleteDC(H(m)); u.ReleaseDC(None, H(dc))
    return Image.frombuffer('RGB', (w, n), data, 'raw', 'BGRX', 0, 1)


def id_of(h): return u.GetDlgCtrlID(H(h))


class Settings:
    """the open Settings window"""
    def __init__(self, app):
        self.app = app; before = app.dialogs()
        app.post_cmd(R['ID_VIEW_APP_SETTINGS'])
        self.h = wait(lambda: next((d for d in app.dialogs(before)), None), 20)
        assert self.h, 'the Settings window did not open'
        self.nav = wait(lambda: next((c for c in kids(self.h) if id_of(c) == 2001), None), 5)

    def count(self): return send(self.nav, LB_GETCOUNT)

    def category(self, i):
        send(self.nav, LB_SETCURSEL, i); send(u.GetParent(H(self.nav)), WM_COMMAND, (1 << 16) | id_of(self.nav), self.nav)

    def combos(self): return [c for c in kids(self.h) if cls(c) == 'ComboBox' and visible(c)]

    def choose(self, combo, i):
        send(combo, CB_SETCURSEL, i); send(u.GetParent(H(combo)), WM_COMMAND, (1 << 16) | id_of(combo), combo)

    def language(self, tag):
        self.category(1); c = self.combos()[0]
        assert send(c, CB_GETCOUNT) == len(TAGS), 'the list of languages'
        self.choose(c, TAGS.index(tag)); return c

    def button(self, i): post(self.h, WM_COMMAND, i)
    def apply(self): return send(self.h, WM_COMMAND, 2005, 0, 60000) is not None
    def close(self, ok=True):
        self.button(1 if ok else 2); return bool(wait(lambda: not u.IsWindow(H(self.h)), 30))


def switch(app, tag):
    s = Settings(app); s.language(tag); return s.close()
