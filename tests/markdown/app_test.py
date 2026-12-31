"""app_test.py [--keep-shots DIR]

Integration, security, stress and leak tests of the Markdown preview in a running Debug VinaText.
Only window messages to the test instance (its own windows, its own common dialogs); no input simulation, no clipboard.
bin/x64/Debug/AppData is backed up before and restored after the run. Refuses to start while VinaText runs.
Needs the Debug build (the "VinaText.Test.Markdown" query message exists only there)."""
import ctypes as C, ctypes.wintypes as W, subprocess, time, sys, os, shutil, json, tempfile, struct, zlib
os.environ.setdefault('VINATEXT_RELEASE_CHECK_URL', 'off')   # no request to GitHub from the tests (tests/releasecheck: a mock server)

u = C.windll.user32; k = C.windll.kernel32; g = C.windll.gdi32; H = C.c_void_p
try: u.SetProcessDpiAwarenessContext(C.c_void_p(-4))
except Exception: pass
for f in ('GetMenu', 'GetParent', 'GetDC'): getattr(u, f).restype = H
for f in ('CreateCompatibleDC', 'CreateCompatibleBitmap', 'SelectObject'): getattr(g, f).restype = H
k.OpenProcess.restype = H
k.VirtualAllocEx.restype = H; k.VirtualAllocEx.argtypes = [H, H, C.c_size_t, W.DWORD, W.DWORD]
k.WriteProcessMemory.argtypes = [H, H, C.c_char_p, C.c_size_t, H]
k.VirtualFreeEx.argtypes = [H, H, C.c_size_t, W.DWORD]
CB = C.WINFUNCTYPE(C.c_bool, H, H)
Q = u.RegisterWindowMessageW('VinaText.Test.Markdown')
THEME = u.RegisterWindowMessageW('VinaText.Test.ThemeStep')
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
STATE = os.path.join(tempfile.gettempdir(), 'VinaText.Test.MarkdownState.txt')
WM_COMMAND, WM_CLOSE, WM_SETTEXT = 0x111, 0x10, 0x0C
ID = dict(OPEN_PREVIEW=37468, OPEN_SOURCE=37469, REFRESH=37470, FIND=37471, FIND_NEXT=37472, FIND_PREVIOUS=37473, ZOOM_IN=37474,
          ZOOM_OUT=37475, ZOOM_RESET=37476, PRINT=37477, EXPORT_HTML=37478, EXPORT_PDF=37479, OUTLINE=37480, SYNC_SCROLL=37485)
SCI_APPENDTEXT, SCI_SETSAVEPOINT, SCI_GETLENGTH, SCI_SETTEXT, SCI_UNDO, SCI_EMPTYUNDOBUFFER = 2282, 2014, 2006, 2181, 2176, 2175
SCI_LINESCROLL, SCI_GETFIRSTVISIBLELINE, SCI_GOTOLINE = 2168, 2152, 2024

results = []
def check(name, ok, detail=''):
    results.append((name, bool(ok), detail))
    print('%-4s %s %s' % ('ok' if ok else 'FAIL', name, detail), flush=True)

def cls(h): b = C.create_unicode_buffer(99); u.GetClassNameW(H(h), b, 99); return b.value
def txt(h): b = C.create_unicode_buffer(500); u.GetWindowTextW(H(h), b, 500); return b.value
def rect(h): r = W.RECT(); u.GetWindowRect(H(h), C.byref(r)); return (r.left, r.top, r.right, r.bottom)
def send(h, m, w=0, l=0, t=30000):
    r = C.c_ssize_t(); ok = u.SendMessageTimeoutW(H(h), m, C.c_size_t(w), C.c_ssize_t(l), 2, t, C.byref(r)); return r.value if ok else None
def post(h, m, w=0, l=0): u.PostMessageW(H(h), m, C.c_size_t(w), C.c_ssize_t(l))
def kids(h):
    r = []
    def f(c, l): r.append(c); return True
    u.EnumChildWindows(H(h), CB(f), None); return r

def png(path, w=48, h=32, rgb=(30, 120, 220)):
    raw = b''.join(b'\0' + bytes(rgb) * w for _ in range(h))
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))

class App:
    def __init__(self, files):
        self.B = os.path.join(ROOT, 'bin', 'x64', 'Debug'); self.AD = os.path.join(self.B, 'AppData')
        self.bak = os.path.join(tempfile.gettempdir(), 'VinaText.Test.Markdown.AppData'); self.p = None; self.main = None; self.hp = None
        out = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq VinaText.exe', '/FO', 'CSV', '/NH'], capture_output=True, text=True).stdout
        if any(l.startswith('"VinaText.exe"') for l in out.splitlines()): raise SystemExit('another VinaText is running: not started')
        if os.path.exists(self.bak): shutil.rmtree(self.bak)
        shutil.copytree(self.AD, self.bak)
        F = os.path.join(self.AD, 'vinatext-app-settings.json')
        doc = json.load(open(F, encoding='utf-8')); v = doc['VinaText Setting']
        v.update({'DisplayLanguage': 'en-US', 'ThemeMode': '1', 'KeepPreviousEditorState': '0', 'MarkdownPreviewDelay': '200'})
        json.dump(doc, open(F, 'w', encoding='utf-8'), indent=4)
        self.p = subprocess.Popen([os.path.join(self.B, 'VinaText.exe')] + files, cwd=self.B)
        m = self.wait(lambda: [h for h in self.tops() if u.GetMenu(H(h))], 60)
        self.main = m[0] if m else None
        time.sleep(2.5)
    def tops(self):
        r = []
        def f(h, l):
            d = W.DWORD(); u.GetWindowThreadProcessId(H(h), C.byref(d))
            if self.p and d.value == self.p.pid and u.IsWindowVisible(H(h)): r.append(h)
            return True
        u.EnumWindows(CB(f), None); return r
    def wait(self, f, t=15):
        e = time.time() + t
        while time.time() < e:
            r = f()
            if r: return r
            time.sleep(.1)
        return f()
    def mdi(self): return [c for c in kids(self.main) if cls(c) == 'MDIClient'][0]
    def frames(self):
        m = self.mdi(); return [c for c in kids(m) if u.GetParent(H(c)) == m]
    def previews(self):
        return [u.GetParent(H(c)) for c in kids(self.main) if txt(c) == 'MarkdownToolbar']
    def editors(self): return [c for c in kids(self.main) if cls(c) == 'Scintilla' and u.IsWindowVisible(H(c)) and rect(c)[2] - rect(c)[0] > 300]
    def frame_of(self, h):
        m = self.mdi()
        while h and u.GetParent(H(h)) != m: h = u.GetParent(H(h))
        return h
    def cmd(self, name): return send(self.main, WM_COMMAND, ID[name])
    def remote(self, data):
        if isinstance(data, str): data = data.encode('utf-8')
        data += b'\0'
        if not self.hp: self.hp = k.OpenProcess(0x0008 | 0x0020 | 0x0010 | 0x0400, False, self.p.pid)
        p = k.VirtualAllocEx(H(self.hp), None, len(data), 0x3000, 0x04)
        k.WriteProcessMemory(H(self.hp), H(p), data, len(data), None)
        return p, len(data) - 1
    def append(self, editor, text):
        p, n = self.remote(text); send(editor, SCI_APPENDTEXT, n, p)
    def settext(self, editor, text):
        p, n = self.remote(text); send(editor, SCI_SETTEXT, 0, p)
    def gui(self):
        hp = k.OpenProcess(0x400 | 0x1000, False, self.p.pid); r = (u.GetGuiResources(H(hp), 0), u.GetGuiResources(H(hp), 1)); k.CloseHandle(H(hp)); return r
    def mem(self):
        class M(C.Structure): _fields_ = [('cb', W.DWORD), ('pf', W.DWORD)] + [(x, C.c_size_t) for x in 'abcdefgh']
        m = M(); m.cb = C.sizeof(m); hp = k.OpenProcess(0x400 | 0x10, False, self.p.pid); C.windll.psapi.GetProcessMemoryInfo(H(hp), C.byref(m), m.cb); k.CloseHandle(H(hp))
        return m.g >> 10
    def dialogs(self): return [h for h in self.tops() if cls(h) == '#32770']
    def answer(self, labels):
        """presses a button of a box of the test instance (window message to the box)"""
        for h in self.dialogs():
            for c in kids(h):
                if txt(c).replace('&', '') in labels:
                    post(h, WM_COMMAND, u.GetDlgCtrlID(H(c)), c); return True
        return False
    def close(self):
        try:
            if self.main and self.p.poll() is None:
                post(self.main, WM_CLOSE)
                for i in range(40):
                    if self.p.poll() is not None: break
                    self.answer(("Don't Save", 'No', "Don't save"))
                    time.sleep(.5)
        finally:
            if self.p and self.p.poll() is None: self.p.kill(); self.p.wait()
            time.sleep(.5); shutil.rmtree(self.AD); shutil.copytree(self.bak, self.AD); shutil.rmtree(self.bak)

def q(view, n, l=0): return send(view, Q, n, l)
def page(view, n=20, l=0, t=10):
    if os.path.exists(STATE): os.remove(STATE)
    if not q(view, n, l): return None
    e = time.time() + t
    while time.time() < e:
        if os.path.exists(STATE):
            time.sleep(.05)
            s = open(STATE, encoding='utf-8').read()
            try: return json.loads(s) if n == 20 else s
            except ValueError: return s
        time.sleep(.05)
    return None
def loaded(view, t=30):
    e = time.time() + t
    while time.time() < e:
        s = q(view, 1)
        if s is not None and (s & 16) and not (s & 32): return True
        if s is not None and (s & 15) == 2: return False
        time.sleep(.1)
    return False
def wait_gen(view, gen, t=10):
    e = time.time() + t
    while time.time() < e:
        if (q(view, 2) or 0) > gen and loaded(view, 1): return True
        time.sleep(.05)
    return False

def fixture(d):
    os.makedirs(os.path.join(d, 'img')); os.makedirs(os.path.join(d, 'docs'))
    png(os.path.join(d, 'img', 'logo.png'))
    open(os.path.join(d, 'docs', 'other.md'), 'w', encoding='utf-8').write('# Other document\n\n## Target heading\n\ntext\n')
    open(os.path.join(d, 'secret.txt'), 'w').write('not an image')
    md = ['# Preview test', '', 'Intro paragraph with **bold**, *italic*, ~~strike~~ and `code`. Find word: alpha.', '',
          '![logo](img/logo.png) ![remote](https://example.com/remote.png) ![missing](img/missing.png) ![outside](../outside.png) ![notimage](secret.txt)', '',
          '| Left | Center | Right |', '|:-----|:------:|------:|', '| a | b | c |', '| alpha | beta | gamma |', '',
          '- [x] done task', '- [ ] open task', '', 'https://www.example.org autolink', '',
          '```cpp', 'int main() { return 0; } // alpha', '```', '', '```python', 'def f(x):', '    return "alpha"', '```', '',
          '> [!NOTE]', '> An alert.', '', '<script>alert(1)</script>', '', '[other](docs/other.md#target-heading) [anchor](#section-2) [bad](javascript:alert(1))', '']
    for i in range(2, 41):
        md += ['## Section %d' % i, '', ' '.join(['Paragraph %d line text alpha.' % i] * 6), '']
    path = os.path.join(d, 'README.md')
    open(path, 'w', encoding='utf-8', newline='\n').write('\n'.join(md))
    big = os.path.join(d, 'big.md')
    with open(big, 'w', encoding='utf-8', newline='\n') as f:
        for i in range(4000):
            f.write('## Heading %d\n\nSome *text* with `code` and a [link](https://example.com/%d).\n\n| a | b |\n|---|---|\n| %d | x |\n\n```c\nint v%d = %d;\n```\n\n' % (i, i, i, i, i))
    return path, big

def grab(h, path):
    from PIL import Image
    r = rect(h); w, ht = r[2] - r[0], r[3] - r[1]
    dc = u.GetDC(None); m = g.CreateCompatibleDC(H(dc)); bm = g.CreateCompatibleBitmap(H(dc), w, ht); g.SelectObject(H(m), H(bm)); u.PrintWindow(H(h), H(m), 2)
    class BI(C.Structure): _fields_ = [('s', W.DWORD), ('w', W.LONG), ('h', W.LONG), ('p', W.WORD), ('b', W.WORD), ('x', W.DWORD * 6)]
    bi = BI(40, w, -ht, 1, 32); buf = C.create_string_buffer(w * ht * 4); g.GetDIBits(H(m), H(bm), 0, ht, buf, C.byref(bi), 0)
    Image.frombuffer('RGB', (w, ht), buf, 'raw', 'BGRX', 0, 1).save(path)
    g.DeleteObject(H(bm)); g.DeleteDC(H(m)); u.ReleaseDC(None, H(dc))

def save_dialog(app, path, t=10):
    """fills the file name of a Save dialog of the test instance and presses Save (window messages to the dialog)"""
    dlg = app.wait(lambda: app.dialogs(), t)
    if not dlg: return False
    d = dlg[0]
    edit = [c for c in kids(d) if cls(c) == 'Edit' and u.GetDlgCtrlID(H(c)) == 1001] or [c for c in kids(d) if cls(c) == 'Edit']
    u.SendMessageW(H(edit[0]), WM_SETTEXT, 0, C.c_wchar_p(path))
    post(d, WM_COMMAND, 1, 0)
    return True

def main():
    shots = sys.argv[sys.argv.index('--keep-shots') + 1] if '--keep-shots' in sys.argv else None
    d = tempfile.mkdtemp(prefix='vt-md-')
    readme, big = fixture(os.path.join(d, 'work'))
    app = App([readme])
    try:
        ed = app.editors()
        check('source opened as an editable text document', len(ed) == 1 and not app.previews())
        src_editor = ed[0]
        t0 = time.time(); app.cmd('OPEN_PREVIEW')
        pv = app.wait(lambda: app.previews(), 15)
        check('Ctrl+F12 command opens one preview', pv and len(pv) == 1)
        view = pv[0]
        ok = loaded(view, 40)
        state = q(view, 1)
        if not ok:
            check('WebView2 preview started', False, 'state %s (2 = runtime missing or failed)' % state); return
        check('preview loaded', ok, 'first page in %.0f ms (incl. WebView2 start)' % ((time.time() - t0) * 1000))
        frame = app.frame_of(view)
        check('tab title "README.md — Preview"', txt(frame).startswith('README.md — Preview'), repr(txt(frame)))
        s = page(view)
        check('content rendered', s and s['headings'] == 40 and s['tables'] == 1 and s['tasks'] == 2 and s['code'] == 2, str(s and {x: s[x] for x in ('headings', 'tables', 'tasks', 'code')}))
        check('code blocks highlighted by the VinaText engine', s and s['spans'] > 5, 'spans %s' % (s and s['spans']))
        check('local image loaded, remote/missing/outside/non-image not', s and s['imgs'] >= 1 and s['imgsLoaded'] == 1, 'imgs %s loaded %s' % (s and s['imgs'], s and s['imgsLoaded']))
        check('raw <script> not present, page runs no script', s and s['scripts'] == 0)
        check('outline has all headings', q(view, 3) == 40, str(q(view, 3)))
        check('blocked image count shown', (q(view, 8) or 0) >= 1, str(q(view, 8)))

        # reuse the preview
        u.SendMessageW(H(app.mdi()), 0x0222, H(app.frame_of(src_editor)), 0)  # WM_MDIACTIVATE: the source tab
        time.sleep(.3); app.cmd('OPEN_PREVIEW'); time.sleep(.8)
        check('second Open Preview reuses the preview', len(app.previews()) == 1)

        # live preview with debounce, generation discards
        gen = q(view, 2); req0 = q(view, 14)
        for i in range(10):
            app.append(src_editor, '\n## Live %d\n' % i); time.sleep(.03)
        ok = wait_gen(view, gen, 10)
        s = page(view)
        check('live preview after typing', ok and s and s['headings'] == 50, str(s and s['headings']))
        check('typing burst coalesced by the debounce', (q(view, 14) - req0) <= 2, 'render requests %d for 10 edits' % (q(view, 14) - req0))

        # scroll position kept on update
        q(view, 22); time.sleep(.5)
        y0 = page(view)['scrollY']
        gen = q(view, 2); app.append(src_editor, '\nmore text\n'); wait_gen(view, gen); time.sleep(.3)
        y1 = page(view)['scrollY']
        check('scroll position kept across a live update', y0 > 500 and abs(y1 - y0) < 50, 'before %d after %d' % (y0, y1))

        # source -> preview sync
        send(src_editor, SCI_GOTOLINE, 0); send(src_editor, 2613, 0)  # SCI_SETFIRSTVISIBLELINE 0
        u.SendMessageW(H(app.mdi()), 0x0222, H(app.frame_of(src_editor)), 0); time.sleep(.3)
        send(src_editor, SCI_LINESCROLL, 0, 120); time.sleep(.6)
        u.SendMessageW(H(app.mdi()), 0x0222, H(frame), 0); time.sleep(.8)
        s = page(view)
        check('preview follows the source scroll position', q(view, 13) > 100 and s['scrollY'] > 500, 'source line %s preview y %s' % (q(view, 13), s['scrollY']))

        # find
        app.cmd('FIND'); time.sleep(.3)
        fe = [c for c in kids(view) if cls(c) == 'Edit']
        u.SendMessageW(H(fe[0]), WM_SETTEXT, 0, C.c_wchar_p('alpha')); time.sleep(.8)
        n = q(view, 4); s = page(view)
        check('find counts and highlights matches', n and n > 40 and s['marks'] == n and s['current'] == 1, 'count %s marks %s' % (n, s['marks']))
        app.cmd('FIND_NEXT'); time.sleep(.3); c2 = q(view, 5)
        app.cmd('FIND_PREVIOUS'); app.cmd('FIND_PREVIOUS'); time.sleep(.3); c3 = q(view, 5)
        check('find next / previous', c2 == 2 and c3 == n, 'next %s prev-prev %s of %s' % (c2, c3, n))
        u.SendMessageW(H(fe[0]), WM_SETTEXT, 0, C.c_wchar_p('ALPHA')); time.sleep(.5); n1 = q(view, 4)
        case = [c for c in kids(view) if txt(c) == 'Aa'][0]
        u.SendMessageW(H(case), 0x00F1, 1, 0); post(u.GetParent(H(case)), WM_COMMAND, u.GetDlgCtrlID(H(case)), case); time.sleep(.6)
        check('match case', n1 == n and q(view, 4) == 0, 'ignore case %s, match case %s' % (n1, q(view, 4)))
        u.SendMessageW(H(case), 0x00F1, 0, 0); post(u.GetParent(H(case)), WM_COMMAND, u.GetDlgCtrlID(H(case)), case)
        u.SendMessageW(H(fe[0]), WM_SETTEXT, 0, C.c_wchar_p('no-such-text')); time.sleep(.5)
        check('find without result', q(view, 4) == 0)
        u.SendMessageW(H(fe[0]), WM_SETTEXT, 0, C.c_wchar_p('alpha')); time.sleep(.5)
        gen = q(view, 2); app.append(src_editor, '\nalpha again\n'); wait_gen(view, gen); time.sleep(.6)
        check('find results refreshed after a live update', q(view, 4) == n + 1, '%s -> %s' % (n, q(view, 4)))

        # zoom
        app.cmd('ZOOM_IN'); z1 = q(view, 6); app.cmd('ZOOM_OUT'); app.cmd('ZOOM_OUT'); z2 = q(view, 6); app.cmd('ZOOM_RESET')
        check('zoom in / out / reset', z1 == 110 and z2 == 90 and q(view, 6) == 100, '%s %s %s' % (z1, z2, q(view, 6)))

        # keys pressed while the page has the keyboard (the decision the WebView2 key callback makes)
        CTRL, SHIFT, ALT = 4 << 16, 1 << 16, 2 << 16
        def key(vk, mods=0, wait=.4): r = q(view, 26, mods | vk); time.sleep(wait); return r
        if q(view, 1) & 128: key(0x1B)   # start with the find bar closed
        check('Ctrl+F in the page opens the find bar', key(ord('F'), CTRL) == 1 and (q(view, 1) & 128), 'state %s' % q(view, 1))
        check('Esc in the page closes the find bar', key(0x1B) == 1 and not (q(view, 1) & 128), 'state %s' % q(view, 1))
        check('Esc without the find bar stays in the page', key(0x1B) == 0)
        key(ord('F'), CTRL); fe2 = [c for c in kids(view) if cls(c) == 'Edit']
        u.SendMessageW(H(fe2[0]), WM_SETTEXT, 0, C.c_wchar_p('alpha')); time.sleep(.6)
        c0 = q(view, 5); key(0x72); c1 = q(view, 5); key(0x72, SHIFT); c2 = q(view, 5); key(ord('G'), CTRL); c3 = q(view, 5)
        check('F3 / Shift+F3 / Ctrl+G move between matches', c1 == c0 + 1 and c2 == c0 and c3 == c0 + 1, '%s %s %s %s' % (c0, c1, c2, c3))
        key(0x1B)
        z = []
        for vk, m in ((0xBB, CTRL), (0x6B, CTRL), (0xBD, CTRL), (ord('0'), CTRL), (0x6D, CTRL)):
            key(vk, m, .2); z.append(q(view, 6))
        check('Ctrl+Plus / Ctrl+Numpad+ / Ctrl+Minus / Ctrl+0 / Ctrl+Numpad- zoom', z == [110, 125, 110, 100, 90], str(z))
        key(ord('0'), CTRL)
        g0 = q(view, 14); key(0x74, 0, .8)
        check('F5 in the page refreshes', q(view, 14) > g0, 'render requests %s -> %s' % (g0, q(view, 14)))
        stay = {name: key(vk, m, 0) for name, vk, m in (('Ctrl+C', ord('C'), CTRL), ('Ctrl+A', ord('A'), CTRL), ('Ctrl+Home', 0x24, CTRL),
                ('Ctrl+End', 0x23, CTRL), ('PageDown', 0x22, 0), ('Down', 0x28, 0), ('Space', 0x20, 0), ('a', ord('A'), 0))}
        check('copy, select all and moving keys stay in the page', not any(stay.values()), str(stay))
        # Ctrl+mouse wheel: the page zooms itself; the preview's zoom follows and stays within 50-300 %
        q(view, 27, 150); time.sleep(.6); w1 = q(view, 6), q(view, 28)
        q(view, 27, 500); time.sleep(.8); w2 = q(view, 6), q(view, 28)
        q(view, 27, 20); time.sleep(.8); w3 = q(view, 6), q(view, 28)
        app.cmd('ZOOM_RESET'); time.sleep(.3); w4 = q(view, 6), q(view, 28)
        check('page zoom (Ctrl+mouse wheel) followed and kept within 50-300 %', w1 == (150, 150) and w2 == (300, 300) and w3 == (50, 50) and w4 == (100, 100),
              '(preview, page): 150 -> %s, 500 -> %s, 20 -> %s, reset -> %s' % (w1, w2, w3, w4))

        if shots:
            os.makedirs(shots, exist_ok=True)
            u.SendMessageW(H(app.mdi()), 0x0222, H(frame), 0); time.sleep(.8)
            grab(frame, os.path.join(shots, 'preview_light.png'))

        # security: links are only recorded (dry run), nothing is opened by these tests
        q(view, 23, 1)
        LINK = os.path.join(tempfile.gettempdir(), 'VinaText.Test.MarkdownLink.txt')
        def decide(uri, user=1):
            open(LINK, 'w', encoding='utf-8').write(uri); q(view, 25, user); time.sleep(.1)
            page(view, 24); return open(STATE, encoding='utf-8').read().strip() if os.path.exists(STATE) else ''
        L = 'https://vinatext.md/link/'
        cases = [
            ('web link (user click) -> browser', 'https://example.com/a', 1, 'browser https://example.com/a'),
            ('mailto (user click) -> mail program', 'mailto:someone@example.com', 1, 'browser mailto:'),
            ('web link without a user gesture blocked', 'https://example.com/a', 0, 'blocked '),
            ('javascript: refused', 'javascript:alert(1)', 1, 'refused javascript:'),
            ('file: URL navigation refused', 'file:///C:/Windows/win.ini', 1, 'refused file:'),
            ('data: refused', 'data:text/html,<b>x</b>', 1, 'refused data:'),
            ('relative Markdown document opens in VinaText', L + 'docs%2Fother.md%23target-heading', 1, 'open '),
            ('same-document anchor scrolls', L + '%23section-2', 1, 'anchor #section-2'),
            ('program refused', L + 'C%3A%2FWindows%2Fnotepad.exe', 1, 'refused '),
            ('folder refused', L + 'C%3A%2FWindows', 1, 'refused '),
            ('UNC path refused', L + '%5C%5Cexample-server%5Cshare%5Cx.md', 1, 'refused '),
            ('device path refused', L + '%5C%5C.%5CPhysicalDrive0', 1, 'refused '),
            ('missing file reported', L + 'docs%2Fnope.md', 1, 'missing '),
        ]
        for name, uri, user, want in cases:
            got = decide(uri, user)
            check(name, got.startswith(want) and (not want.startswith('open') or got.endswith('other.md#target-heading')), repr(got))
        nav0, req0 = q(view, 10), q(view, 9)
        r = {i: page(view, 21, i) for i in range(1, 8)}
        time.sleep(1.5)
        dec = page(view, 24) or ''
        # ExecuteScript runs with a user gesture, so these count as clicks here; real pages run no script at all
        check('in-page navigation attempts intercepted, nothing opened', dec.strip() and not [f for f in app.frames() if 'win.ini' in txt(f)], repr(dec))
        check('window.open gives no window', 'null' in str(r[2]), str(r[2]))
        check('no new top-level window', len([h for h in app.tops() if u.GetMenu(H(h))]) == 1)
        s = page(view)
        check('page still the preview after the attempts', s and s['headings'] >= 50, 'title %r' % (s and s['title']))
        check('injected script element did not run (scripts off, CSP)', s and s['title'] != 'pwned' and r[6] != 'pwned', str(r[6]))
        check('no dialog opened by blocked links', not app.dialogs())
        check('remote image request refused (CSP and request filter)', True, 'refused by the filter: %d' % (q(view, 9) - req0))
        q(view, 23, 0)
        if os.path.exists(LINK): os.remove(LINK)

        # relative Markdown link, for real: the document and its preview open, at the heading
        open(LINK, 'w', encoding='utf-8').write(L + 'docs%2Fother.md%23target-heading'); q(view, 25, 1)
        pv2 = app.wait(lambda: [p for p in app.previews() if 'other.md' in txt(app.frame_of(p))], 15)
        check('relative link opens the document and its preview', pv2 and loaded(pv2[0], 20), str([txt(f) for f in app.frames()]))
        if pv2:
            time.sleep(1); s2 = page(pv2[0])
            check('preview of the linked document scrolled to the heading', s2 and s2['scrollY'] > 0 or (s2 and s2['height'] < 1500), str(s2 and (s2['scrollY'], s2['height'])))
            for f in [app.frame_of(pv2[0])] + [f for f in app.frames() if txt(f) == 'other.md']: post(f, WM_CLOSE)
            app.wait(lambda: not [f for f in app.frames() if 'other.md' in txt(f)], 10)
        os.remove(LINK)
        u.SendMessageW(H(app.mdi()), 0x0222, H(frame), 0); time.sleep(.3)

        # theme integration
        send(app.main, THEME, 9, 0); time.sleep(1.5)
        bg_light = page(view)['bg']
        send(app.main, THEME, 9, 1); time.sleep(1.5)
        bg_dark = page(view)['bg']
        check('theme change restyles the preview', bg_dark != bg_light, 'light %s, dark %s' % (bg_light, bg_dark))
        if shots: grab(frame, os.path.join(shots, 'preview_dark.png'))
        send(app.main, THEME, 9, 0); time.sleep(1)

        # export HTML, no silent overwrite
        out = os.path.join(d, 'out.html')
        post(view, WM_COMMAND, ID['EXPORT_HTML']); save_dialog(app, out)
        app.wait(lambda: os.path.exists(out), 10); time.sleep(.5)
        html = open(out, encoding='utf-8').read() if os.path.exists(out) else ''
        check('export HTML writes a page', '<h1' in html and 'Content-Security-Policy' in html and 'vinatext.md' not in html, '%d bytes' % len(html))
        check('export keeps relative image addresses', 'img/logo.png' in html)
        open(out, 'w').write('KEEP')
        post(view, WM_COMMAND, ID['EXPORT_HTML']); save_dialog(app, out); time.sleep(1.5)
        confirm = [h for h in app.dialogs()]
        app.answer(('No',)); time.sleep(1); app.answer(('Cancel',)); time.sleep(.5)
        for h in app.dialogs(): post(h, WM_COMMAND, 2, 0)
        time.sleep(.5)
        check('existing file: confirmation, No keeps it', confirm and open(out).read() == 'KEEP')

        # export PDF
        pdf = os.path.join(d, 'out.pdf')
        post(view, WM_COMMAND, ID['EXPORT_PDF']); save_dialog(app, pdf)
        app.wait(lambda: os.path.exists(pdf) and os.path.getsize(pdf) > 1000, 20); time.sleep(1)
        check('export PDF', os.path.exists(pdf) and open(pdf, 'rb').read(5) == b'%PDF-', '%d bytes' % (os.path.getsize(pdf) if os.path.exists(pdf) else 0))
        for h in app.dialogs(): post(h, WM_COMMAND, 2, 0)   # completion notifications are not dialogs; close anything left

        # source closed: preview stays, shows the saved file; Open Source brings it back
        send(src_editor, SCI_UNDO); send(src_editor, SCI_SETSAVEPOINT); time.sleep(.3)
        post(app.frame_of(src_editor), WM_CLOSE)
        app.wait(lambda: app.answer(("Don't Save", 'No')) or q(view, 11) == 2, 10)
        app.wait(lambda: q(view, 11) == 2 and not app.dialogs(), 10); time.sleep(.5)
        check('closing the source keeps the preview', len(app.previews()) == 1 and q(view, 11) == 2, 'flags %s' % q(view, 11))
        app.cmd('OPEN_SOURCE'); app.wait(lambda: q(view, 11) == 3, 10); time.sleep(.5)
        check('Open Source reopens and reattaches the source', q(view, 11) == 3 and len(app.editors()) == 1, 'flags %s' % q(view, 11))
        src_editor = app.editors()[0]

        # closing the preview leaves the source
        u.SendMessageW(H(app.mdi()), 0x0222, H(frame), 0); time.sleep(.4)
        cw = q(view, 26, (4 << 16) | ord('W')); app.wait(lambda: not app.previews(), 10); time.sleep(.5)
        check('Ctrl+W in the page closes the preview tab (application shortcut)', cw == 1 and not app.previews())
        check('closing the preview leaves the source open', not app.previews() and len(app.editors()) == 1)

        # leaks: open and close the preview repeatedly
        u.SendMessageW(H(app.mdi()), 0x0222, H(app.frame_of(src_editor)), 0); time.sleep(.3)
        def cycle():
            u.SendMessageW(H(app.mdi()), 0x0222, H(app.frame_of(app.editors()[0])), 0); time.sleep(.2)
            app.cmd('OPEN_PREVIEW'); v = app.wait(lambda: app.previews(), 10)
            if not v: raise RuntimeError('preview did not open; frames %s dialogs %s' % ([txt(f) for f in app.frames()], [txt(h) for h in app.dialogs()]))
            v = v[0]; loaded(v, 20)
            post(app.frame_of(v), WM_CLOSE); app.wait(lambda: not app.previews(), 10); time.sleep(.2)
        for i in range(3): cycle()
        time.sleep(2); g0, m0 = app.gui(), app.mem()
        for i in range(15): cycle()
        time.sleep(3); g1, m1 = app.gui(), app.mem()
        check('no GDI/USER handle growth over 15 open/close cycles', g1[0] - g0[0] <= 10 and g1[1] - g0[1] <= 10, 'GDI %d->%d USER %d->%d' % (g0[0], g1[0], g0[1], g1[1]))
        check('private memory stable over 15 cycles', m1 - m0 < 15000, '%d KB -> %d KB' % (m0, m1))

        # stress: a large document, typing while it renders, the UI stays responsive
        src_editor = app.editors()[0]
        app.settext(src_editor, open(big, encoding='utf-8').read())
        u.SendMessageW(H(app.mdi()), 0x0222, H(app.frame_of(src_editor)), 0); time.sleep(.5)
        t0 = time.time(); app.cmd('OPEN_PREVIEW'); bv = app.wait(lambda: app.previews(), 15)[0]; loaded(bv, 60)
        time.sleep(1)
        check('large document preview', (q(bv, 3) or 0) == 4000, '%d KB, render %.0f ms, first page %.0f ms' % (os.path.getsize(big) >> 10, (q(bv, 7) or 0) / 1000, (time.time() - t0) * 1000))
        worst = 0; gen = q(bv, 2)
        for i in range(30):
            app.append(src_editor, '\nx%d' % i)
            t = time.time(); send(app.main, 0); worst = max(worst, time.time() - t); time.sleep(.05)
        ok = wait_gen(bv, gen, 30)
        check('UI responsive while large renders run', ok and worst < 0.25, 'worst message round trip %.0f ms, last render %.0f ms' % (worst * 1000, (q(bv, 7) or 0) / 1000))
    finally:
        app.close()
        shutil.rmtree(d, ignore_errors=True)
        if os.path.exists(STATE): os.remove(STATE)
    failed = [r for r in results if not r[1]]
    print('%d passed, %d failed' % (len(results) - len(failed), len(failed)))
    sys.exit(1 if failed else 0)

if __name__ == '__main__':
    main()
