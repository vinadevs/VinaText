"""capture.py: screenshots of the Release VinaText for the website and the README.

Isolation: bin/x64/Release/AppData is moved aside and VinaText starts with empty application data (restored at the
end, also on errors); HKCU\\Software\\VinaText-Vinadevs is exported, removed for the run and imported back. VinaText
opens only files of the generated demo folder (make_demo.py). Window messages go only to the windows of the VinaText
started here; no input is simulated and the clipboard is not used. Only the VinaText window is captured.

usage: python tools/screenshots/capture.py <demo folder> <output folder> [shot ...]
shots: workspace, markdown, pdf, image, compare, search, settings, light (default: all)
"""
import os, sys, json, time, shutil, tempfile, subprocess
import ctypes as C
import ctypes.wintypes as W
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tests', 'markdown'))
import app_test as T

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
B = os.path.join(ROOT, 'bin', 'x64', 'Release')
AD = os.path.join(B, 'AppData')
EXE = os.path.join(B, 'VinaText.exe')
u, H = T.u, T.H
u.GetParent.restype = H
u.GetDlgItem.restype = H
WM_COMMAND, WM_CLOSE, WM_SETTEXT, WM_MDIACTIVATE, WM_MDIGETACTIVE = 0x111, 0x10, 0x0C, 0x222, 0x229
TDM_CLICK_BUTTON = 0x400 + 102
ID = dict(LOCATE=35976, MARKDOWN_PREVIEW=37468, COMPARE_FILES=37492, SETTINGS=35996,
          SEARCH_PANE=35947, PDF_SIDEBAR=37305)
WIDTH, HEIGHT = 1500, 900          # logical pixels (scaled by the display)


def resource_ids():
    import re
    ids = {}
    for m in re.finditer(r'#define\s+(\w+)\s+(\d+)', open(os.path.join(ROOT, 'src', 'resource.h'), encoding='utf-8', errors='replace').read()):
        ids[m.group(1)] = int(m.group(2))
    return ids
R = resource_ids()


def wait(f, t=15, step=.15):
    end = time.time() + t
    while time.time() < end:
        v = f()
        if v: return v
        time.sleep(step)
    return f()


def settext(h, s):
    b = C.create_unicode_buffer(s)
    T.send(h, WM_SETTEXT, 0, C.cast(b, C.c_void_p).value)


class App:
    def __init__(self, files):
        self.p = subprocess.Popen([EXE] + files, cwd=B)
        m = wait(lambda: [h for h in self.tops() if u.GetMenu(H(h))], 60)
        self.main = m[0] if m else None

    def tops(self):
        r = []
        def f(h, l):
            d = W.DWORD(); u.GetWindowThreadProcessId(H(h), C.byref(d))
            if d.value == self.p.pid and u.IsWindowVisible(H(h)): r.append(h)
            return True
        u.EnumWindows(T.CB(f), None)
        return r

    def titled(self, title): return [h for h in self.tops() if T.txt(h) == title]
    def cmd(self, id_, wait_s=0.0):
        T.send(self.main, WM_COMMAND, id_)
        if wait_s: time.sleep(wait_s)

    def place(self):
        u.ShowWindow(H(self.main), 9)       # SW_RESTORE
        dpi = u.GetDpiForWindow(H(self.main)) or 96
        w, h = WIDTH * dpi // 96, HEIGHT * dpi // 96
        u.SetWindowPos(H(self.main), None, 20 * dpi // 96, 20 * dpi // 96, w, h, 0x0014)   # no z-order, no activate
        time.sleep(1)

    def mdi(self): return [c for c in T.kids(self.main) if T.cls(c) == 'MDIClient'][0]
    def frames(self):
        m = self.mdi(); return [c for c in T.kids(m) if u.GetParent(H(c)) == m]
    def activate(self, title_part):
        frames = self.frames()
        exact = [f for f in frames if T.txt(f).rstrip('*').lower() == title_part.lower()]
        for f in exact or frames:
            if title_part.lower() in T.txt(f).lower():
                T.send(self.mdi(), WM_MDIACTIVATE, f); time.sleep(1.2); return f
        print('   no tab', title_part, [T.txt(f) for f in self.frames()])
        return None

    def explorer_tree(self):
        t = [c for c in T.kids(self.main) if T.cls(c) == 'SysTreeView32' and u.IsWindowVisible(H(c))]
        return t[0] if t else None

    def close(self):
        if self.main and self.p.poll() is None:
            T.post(self.main, WM_CLOSE)
            for i in range(40):
                if self.p.poll() is not None: break
                for h in self.tops():
                    if T.cls(h) == '#32770': T.post(h, TDM_CLICK_BUTTON, 7)
                time.sleep(.5)
        if self.p.poll() is None: self.p.kill(); self.p.wait()


CURRENT_APP = None

def shot(h, path, scale_to=None):
    """the window as it is on screen (its visible frame), on top while it is captured"""
    from PIL import ImageGrab, Image
    # a key pressed elsewhere while VinaText had the focus would change a demo document: no such screenshot
    if CURRENT_APP and any(T.txt(f).endswith('*') for f in CURRENT_APP.frames()):
        print('   NOT saved (a demo document was changed: do not type while the capture runs)', os.path.basename(path))
        return None
    u.SetWindowPos(H(h), H(-1), 0, 0, 0, 0, 0x13)
    time.sleep(1.5)
    r = W.RECT()
    C.windll.dwmapi.DwmGetWindowAttribute(H(h), 9, C.byref(r), C.sizeof(r))
    img = ImageGrab.grab(bbox=(r.left, r.top, r.right, r.bottom), all_screens=True)
    u.SetWindowPos(H(h), H(-2), 0, 0, 0, 0, 0x13)
    img.save(path)
    print('   saved', os.path.basename(path), img.size)
    return img


def settings_file(**values):
    F = os.path.join(AD, 'vinatext-app-settings.json')
    doc = json.load(open(F, encoding='utf-8')); v = doc['VinaText Setting']
    v.update({k: str(x) for k, x in values.items()})
    json.dump(doc, open(F, 'w', encoding='utf-8'), indent=4)


def run_session(demo, out, shots, theme_mode):
    files = [os.path.join(demo, p) for p in ('README.md', 'docs\\manual.pdf', 'images\\sunset.png', 'src\\sensor.h', 'src\\main.cpp')]
    global CURRENT_APP
    subprocess.run(['reg', 'delete', r'HKCU\Software\VinaText-Vinadevs', '/f'], capture_output=True)   # default window layout
    shutil.rmtree(os.path.join(AD, 'backup'), ignore_errors=True)
    app = App(files)
    CURRENT_APP = app
    try:
        if not app.main: raise SystemExit('VinaText did not start')
        time.sleep(3)
        app.place()
        # the File Explorer shows the demo folder only (workspace folder)
        app.activate('README.md')
        app.cmd(ID['LOCATE'], 1.5)
        tree = app.explorer_tree()
        if tree:
            T.send(tree, WM_COMMAND, R['ID_TREEFILECTRL_SETROOTFOLDER']); time.sleep(1.5)
        app.activate('main.cpp')
        prefix = 'light' if theme_mode == 0 else 'dark'
        if ('workspace' in shots and theme_mode == 1) or theme_mode == 0:
            shot(app.main, os.path.join(out, '%s-workspace.png' % prefix))
        if theme_mode == 0: return
        if 'markdown' in shots:
            app.activate('README.md')
            app.cmd(ID['MARKDOWN_PREVIEW'], 4)
            shot(app.main, os.path.join(out, 'markdown-preview.png'))
        if 'pdf' in shots:
            app.activate('manual.pdf'); time.sleep(1.5)
            shot(app.main, os.path.join(out, 'pdf-viewer.png'))
        if 'image' in shots:
            app.activate('sunset.png'); time.sleep(1.5)
            shot(app.main, os.path.join(out, 'image-viewer.png'))
        if 'compare' in shots:
            T.post(app.main, WM_COMMAND, ID['COMPARE_FILES'])
            dlg = wait(lambda: app.titled('Compare Files'), 10)
            if dlg:
                d = dlg[0]
                settext(u.GetDlgItem(H(d), R['IDC_COMPARE_ORIGINAL']), os.path.join(demo, 'src', 'main_v1.cpp'))
                settext(u.GetDlgItem(H(d), R['IDC_COMPARE_MODIFIED']), os.path.join(demo, 'src', 'main.cpp'))
                T.post(d, WM_COMMAND, 1)
                time.sleep(4)
                shot(app.main, os.path.join(out, 'text-compare.png'))
            else:
                print('   no Compare Files window')
        if 'search' in shots:
            app.activate('main.cpp')
            find_btn = lambda: [c for c in T.kids(app.main) if u.GetDlgCtrlID(H(c)) == R['ID_EDITOR_SEARCH_ALL'] and T.txt(c) == 'Search All' and u.IsWindowVisible(H(c))]
            btn = find_btn()
            if not btn:
                app.cmd(ID['SEARCH_PANE']); btn = wait(find_btn, 5)
            if btn:
                fd = u.GetParent(H(btn[0]))
                ctl = lambda n: u.GetDlgItem(H(fd), R[n])
                settext(ctl('ID_EDITOR_SEARCH_COMBO'), 'temperature')
                b = C.create_unicode_buffer('Specific Path')
                u.SendMessageW.argtypes = [H, W.UINT, C.c_size_t, C.c_ssize_t]
                u.SendMessageW(H(ctl('ID_EDITOR_SEARCH_SCOPE_COMBO')), 0x14D, C.c_size_t(-1).value, C.cast(b, C.c_void_p).value)
                T.send(fd, WM_COMMAND, (1 << 16) | R['ID_EDITOR_SEARCH_SCOPE_COMBO'], ctl('ID_EDITOR_SEARCH_SCOPE_COMBO'))
                settext(ctl('ID_EDITOR_SEARCH_PATH_SPECIFIC_EDIT'), demo)
                settext(ctl('ID_EDITOR_SEARCH_FILE_FILTER_EDIT'), '*.*')
                T.post(fd, WM_COMMAND, R['ID_EDITOR_SEARCH_ALL'], btn[0])
                time.sleep(3)
                shot(app.main, os.path.join(out, 'search.png'))
        if 'settings' in shots:
            T.post(app.main, WM_COMMAND, ID['SETTINGS'])
            dlg = wait(lambda: app.titled('Settings Center'), 10)
            if dlg:
                time.sleep(2)
                shot(dlg[0], os.path.join(out, 'settings-center.png'))
                T.post(dlg[0], WM_COMMAND, 2)
                wait(lambda: not app.titled('Settings Center'), 10)
    finally:
        app.close()


def main():
    demo, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    shots = set(sys.argv[3:]) or {'workspace', 'markdown', 'pdf', 'image', 'compare', 'search', 'settings', 'light'}
    if subprocess.run(['powershell', '-NoProfile', '-Command', '(Get-Process VinaText -ErrorAction SilentlyContinue | Measure-Object).Count'],
                      capture_output=True, text=True).stdout.strip() != '0':
        raise SystemExit('another VinaText is running: not started')
    os.makedirs(out, exist_ok=True)
    work = tempfile.mkdtemp(prefix='vt-shots-')
    bak = os.path.join(work, 'AppData')
    regbak = os.path.join(work, 'registry.reg')
    shutil.move(AD, bak)
    subprocess.run(['reg', 'export', r'HKCU\Software\VinaText-Vinadevs', regbak, '/y'], capture_output=True)
    subprocess.run(['reg', 'delete', r'HKCU\Software\VinaText-Vinadevs', '/f'], capture_output=True)
    try:
        os.makedirs(AD)
        # first start: default settings are written
        a = App([os.path.join(demo, 'notes.txt')]); time.sleep(4); a.close()
        shutil.rmtree(os.path.join(AD, 'backup'), ignore_errors=True)     # no tab of the first start comes back
        settings_file(ThemeMode=1, DarkTheme='vinatext-dark', LightTheme='vinatext-light', KeepPreviousEditorState=0, CrashShowWarning=0)
        if shots - {'light'}:
            run_session(demo, out, shots, 1)
        if 'light' in shots:
            settings_file(ThemeMode=0)
            run_session(demo, out, shots, 0)
    finally:
        shutil.rmtree(AD, ignore_errors=True)
        shutil.move(bak, AD)
        subprocess.run(['reg', 'delete', r'HKCU\Software\VinaText-Vinadevs', '/f'], capture_output=True)
        subprocess.run(['reg', 'import', regbak], capture_output=True)
        shutil.rmtree(work, ignore_errors=True)
    print('done')

if __name__ == '__main__':
    main()
