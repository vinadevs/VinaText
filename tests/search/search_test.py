"""search_test.py: Search All of the Search Files and Folders window and of the Search Text pane (Release VinaText),
with the progress window and its Stop button.

Isolation: bin/x64/Release/AppData and HKCU\\Software\\VinaText-Vinadevs are backed up and restored; the log goes to
a temporary folder. Files are searched in a temporary fixture folder; the Stop tests list C:\\Windows (folder names
only: no file is read, nothing is written there). Window messages go only to the windows of the VinaText started by
the test. VinaText starts with a file of the fixture.

usage: python tests/search/search_test.py
"""
import os, sys, json, time, shutil, tempfile, subprocess, datetime
import ctypes as C
import ctypes.wintypes as W
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'markdown'))
import app_test as T

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
B = os.path.join(ROOT, 'bin', 'x64', 'Release')
AD = os.path.join(B, 'AppData')
EXE = os.path.join(B, 'VinaText.exe')
u, k, H = T.u, T.k, T.H
k.ReadProcessMemory.argtypes = [H, H, H, C.c_size_t, H]
u.SendMessageW.restype = C.c_ssize_t
u.SendMessageW.argtypes = [H, W.UINT, C.c_size_t, C.c_ssize_t]
u.GetDlgItem.restype = H
u.GetParent.restype = H
u.GetAncestor.restype = H

WM_COMMAND, WM_CLOSE, WM_SETTEXT, WM_GETTEXT, WM_GETTEXTLENGTH = 0x111, 0x10, 0x0C, 0x0D, 0x0E
BM_SETCHECK, BM_GETCHECK = 0xF1, 0xF0
LVM_GETITEMCOUNT, LVM_GETITEMTEXTW = 0x1004, 0x1073
DTM_SETSYSTEMTIME = 0x1002
CB_SELECTSTRING = 0x14D
TDM_CLICK_BUTTON = 0x400 + 102
IDOK, IDCANCEL = 1, 2
# resource.h
ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER, ID_TREEFILECTRL_SEARCH_FILES, ID_PANE_SEARCH_AND_REPLACE_WINDOW = 35976, 36192, 35947
IDC = dict(folder=1086, name=1049, filter=1051, listall=1052, case=1087, filesonly=1089, sub=1131, size=1090, minsize=1126,
           maxsize=1127, modified=1091, mod_start=1129, mod_end=1130, created=1093, toeditor=1092, topane=1094, replace=1124, append=1125)
PROGRESS = dict(heading=1358, bar=1359, path=1360, status=1361)
FIND = dict(what=329, scope=345, filt=353, path=358, exclude_sub=386, search_all=509)
SEARCH_FILES_TITLE = 'Search Files and Folders'
DEBUG = '--debug' in sys.argv

results = []
def check(name, ok, detail=''):
    results.append(bool(ok))
    print('%s  %s %s' % ('ok  ' if ok else 'FAIL', name, detail))

def wait(f, t, step=.1):
    end = time.time() + t
    while time.time() < end:
        v = f()
        if v: return v
        time.sleep(step)
    return f()

def text(h):
    n = u.SendMessageW(H(h), WM_GETTEXTLENGTH, 0, 0)
    b = C.create_unicode_buffer(n + 2)
    u.SendMessageW(H(h), WM_GETTEXT, n + 2, C.cast(b, C.c_void_p).value)
    return b.value

def settext(h, s):
    b = C.create_unicode_buffer(s)       # kept alive during the call (the system copies it into VinaText)
    return T.send(h, WM_SETTEXT, 0, C.cast(b, C.c_void_p).value)

def ancestors(h):
    r = []
    while h:
        h = u.GetParent(H(h))
        if h: r.append(h)
    return r


class App:
    def __init__(self, files):
        self.p = subprocess.Popen([EXE] + files, cwd=B)
        self.hp = k.OpenProcess(0x0008 | 0x0010 | 0x0020 | 0x0400, False, self.p.pid)
        m = wait(lambda: [h for h in self.tops() if u.GetMenu(H(h))], 60)
        self.main = m[0] if m else None

    def tops(self, visible=True):
        r = []
        def f(h, l):
            d = W.DWORD(); u.GetWindowThreadProcessId(H(h), C.byref(d))
            if d.value == self.p.pid and (not visible or u.IsWindowVisible(H(h))): r.append(h)
            return True
        u.EnumWindows(T.CB(f), None)
        return r

    def titled(self, title): return [h for h in self.tops() if T.txt(h) == title]
    def boxes(self, *exclude):
        return [h for h in self.tops() if T.cls(h) == '#32770' and h not in exclude and T.txt(h) not in (SEARCH_FILES_TITLE, 'Search All')]

    # memory in VinaText for messages that carry pointers
    def alloc(self, n):
        return k.VirtualAllocEx(H(self.hp), None, n, 0x3000, 0x04)
    def free(self, p): k.VirtualFreeEx(H(self.hp), H(p), 0, 0x8000)
    def write(self, p, data): k.WriteProcessMemory(H(self.hp), H(p), data, len(data), None)
    def read(self, p, n):
        b = C.create_string_buffer(n); k.ReadProcessMemory(H(self.hp), H(p), b, n, None); return b.raw

    def list_rows(self, lv, columns=(0, 1, 2)):
        """the rows of a list view of VinaText (also owner-data lists): LVM_GETITEMTEXT with memory in its process"""
        n = u.SendMessageW(H(lv), LVM_GETITEMCOUNT, 0, 0)
        mem = self.alloc(4096)
        rows = []
        try:
            for i in range(n):
                row = []
                for c in columns:
                    # LVITEMW (x64): mask, iItem, iSubItem, state, stateMask, pad, pszText @24, cchTextMax @32
                    item = bytearray(88)
                    item[0:4] = (1).to_bytes(4, 'little')
                    item[4:8] = i.to_bytes(4, 'little'); item[8:12] = c.to_bytes(4, 'little')
                    item[24:32] = (mem + 512).to_bytes(8, 'little'); item[32:36] = (1500).to_bytes(4, 'little')
                    self.write(mem, bytes(item))
                    m = u.SendMessageW(H(lv), LVM_GETITEMTEXTW, i, mem)
                    row.append(self.read(mem + 512, 2 * m).decode('utf-16-le'))
                rows.append(tuple(row))
        finally:
            self.free(mem)
        return rows

    def set_date(self, picker, d):
        st = bytearray(16)
        for i, v in enumerate((d.year, d.month, (d.weekday() + 1) % 7, d.day, 12, 0, 0, 0)):
            st[2 * i:2 * i + 2] = v.to_bytes(2, 'little')
        mem = self.alloc(16); self.write(mem, bytes(st))
        u.SendMessageW(H(picker), DTM_SETSYSTEMTIME, 0, mem)
        self.free(mem)

    def select_string(self, combo, s):
        b = C.create_unicode_buffer(s)       # combo box strings are copied across processes by the system
        return u.SendMessageW(H(combo), CB_SELECTSTRING, C.c_size_t(-1).value, C.cast(b, C.c_void_p).value)

    def close(self):
        if self.main and self.p.poll() is None:
            T.post(self.main, WM_CLOSE)
            for i in range(40):
                if self.p.poll() is not None: break
                for h in self.boxes():
                    T.post(h, TDM_CLICK_BUTTON, 7)    # IDNO: "Don't Save" of a save question
                time.sleep(.5)
        if self.p.poll() is None: self.p.kill(); self.p.wait()
        k.CloseHandle(H(self.hp))


def pane_list(app, title):
    """the list view of a docked pane (Path Result Window, Search Result Window)"""
    for c in T.kids(app.main):
        if T.cls(c) == 'SysListView32' and any(title in T.txt(a) for a in ancestors(c)):
            return c
    return None

def long_path(p):
    return '\\\\?\\' + p if len(p) >= 240 else p

def make_fixture(root):
    MB = 1024 * 1024
    os.makedirs(os.path.join(root, 'sub', 'deep'))
    os.makedirs(os.path.join(root, 'alphafolder'))
    def put(rel, size):
        p = long_path(os.path.join(root, rel))
        with open(p, 'wb') as f: f.write(b'x' * size)
        return p
    put('note.txt', 30)
    put('alpha.cpp', MB // 2)
    put('alpha.h', 2 * MB)
    put('Alpha_upper.TXT', 10)
    put('beta.cpp', 1000)
    put(os.path.join('sub', 'alpha_sub.cpp'), 3 * MB)
    put(os.path.join('sub', 'deep', 'alpha_deep.txt'), 1024)
    # a folder path longer than MAX_PATH
    deep = root
    for i in range(6): deep = os.path.join(deep, 'long_folder_name_%02d_' % i + 'x' * 40)
    os.makedirs(long_path(deep))
    put(os.path.relpath(os.path.join(deep, 'alpha_long.txt'), root), 5)
    # a junction back to the fixture: it would loop if followed
    subprocess.run(['cmd', '/c', 'mklink', '/J', os.path.join(root, 'sub', 'loop_junction'), root], capture_output=True)
    # modified on 15 January 2020, at noon local time
    t = time.mktime(datetime.datetime(2020, 1, 15, 12, 0, 0).timetuple())
    os.utime(os.path.join(root, 'alpha.cpp'), (t, t))
    # text search: words to find
    with open(os.path.join(root, 'sub', 'words.txt'), 'w', encoding='utf-8') as f: f.write('needle one\nhay\nneedle two\n')
    with open(os.path.join(root, 'words2.txt'), 'w', encoding='utf-8') as f: f.write('needle three\n')


def main():
    if subprocess.run(['powershell', '-NoProfile', '-Command', '(Get-Process VinaText -ErrorAction SilentlyContinue | Measure-Object).Count'],
                      capture_output=True, text=True).stdout.strip() != '0':
        raise SystemExit('another VinaText is running: not started')
    work = tempfile.mkdtemp(prefix='vt-search-')
    bak = os.path.join(work, 'AppData'); shutil.copytree(AD, bak)
    regbak = os.path.join(work, 'registry.reg')
    subprocess.run(['reg', 'export', r'HKCU\Software\VinaText-Vinadevs', regbak, '/y'], capture_output=True)
    logs = os.path.join(work, 'logs')
    fx = os.path.join(work, 'fixture')
    make_fixture(fx)
    F = os.path.join(AD, 'vinatext-app-settings.json')
    doc = json.load(open(F, encoding='utf-8')); v = doc['VinaText Setting']
    v.update({'ThemeMode': '1', 'DarkTheme': 'vinatext-dark', 'LightTheme': 'vinatext-light', 'LogDirectory': logs, 'KeepPreviousEditorState': '0'})
    json.dump(doc, open(F, 'w', encoding='utf-8'), indent=4)
    app = None
    try:
        app = App([os.path.join(fx, 'note.txt')])
        check('VinaText starts', app.main is not None)
        time.sleep(2)

        print('-- Search Files and Folders')
        T.send(app.main, WM_COMMAND, ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER)
        time.sleep(1)
        tree = [c for c in T.kids(app.main) if T.cls(c) == 'SysTreeView32' and u.IsWindowVisible(H(c))]
        for t in tree: T.post(t, WM_COMMAND, ID_TREEFILECTRL_SEARCH_FILES)
        dlg = wait(lambda: app.titled(SEARCH_FILES_TITLE), 10)
        dlg = dlg[0] if dlg else None
        check('the Search Files and Folders window opens from the File Explorer', dlg is not None)
        if not dlg: return
        ctl = lambda n: u.GetDlgItem(H(dlg), IDC[n])
        check('the size boxes are in megabytes', T.txt(ctl('size')) == 'Si&ze (MB) between:' and text(ctl('minsize')) == '0' and text(ctl('maxsize')) == '',
              repr((T.txt(ctl('size')), text(ctl('minsize')), text(ctl('maxsize')))))
        ES_NUMBER = 0x2000
        check('the size boxes accept decimals (no digits-only style)', not (u.GetWindowLongW(H(ctl('minsize')), -16) & ES_NUMBER))

        def setbox(n, s): settext(ctl(n), s)
        def setcheck(n, on):
            T.send(ctl(n), BM_SETCHECK, 1 if on else 0)
            T.send(dlg, WM_COMMAND, IDC[n], ctl(n))           # BN_CLICKED: the window enables its boxes
        def log_text():
            s = ''
            for root, _, files in os.walk(logs):
                for f in files:
                    try: s += open(os.path.join(root, f), encoding='utf-8', errors='replace').read()
                    except OSError: pass
            return s

        def search(folder=fx, name='alpha', filt='*.*', listall=False, case=False, filesonly=False, sub=True,
                   size=None, modified=None, expect_box=None, t=20):
            """sets the window, presses Search All (posted), returns the rows of the Path Result Window"""
            setbox('folder', folder); setbox('name', name); setbox('filter', filt)
            setcheck('listall', listall); setcheck('case', case); setcheck('filesonly', filesonly); setcheck('sub', sub)
            setcheck('size', size is not None)
            if size is not None: setbox('minsize', size[0]); setbox('maxsize', size[1])
            setcheck('modified', modified is not None)
            if modified is not None:
                app.set_date(ctl('mod_start'), modified[0]); app.set_date(ctl('mod_end'), modified[1])
            setcheck('created', False)
            T.send(ctl('topane'), BM_SETCHECK, 1); T.send(ctl('toeditor'), BM_SETCHECK, 0)
            T.send(ctl('replace'), BM_SETCHECK, 1); T.send(ctl('append'), BM_SETCHECK, 0)
            before = log_text()
            T.post(dlg, WM_COMMAND, IDOK)
            if expect_box:
                box = wait(lambda: app.boxes(), 10)
                logged = wait(lambda: expect_box in log_text()[len(before):], 5)
                for h in box or []: T.post(h, TDM_CLICK_BUTTON, IDOK)
                wait(lambda: not app.boxes(), 5)
                return bool(box), bool(logged)
            time.sleep(.5)
            wait(lambda: not app.titled('Search All') and u.IsWindowEnabled(H(app.main)), t)
            time.sleep(.8)
            lv = pane_list(app, 'Path Result')
            return sorted(r[0] for r in app.list_rows(lv)) if lv else None

        all_alpha = sorted(['alpha.cpp', 'alpha.h', 'Alpha_upper.TXT', 'alphafolder', 'alpha_sub.cpp', 'alpha_deep.txt', 'alpha_long.txt'])
        r = search()
        check('name "alpha": files and folders of every level, the long path too, the junction not followed', r == all_alpha, str(r))
        lv = pane_list(app, 'Path Result')
        rows = app.list_rows(lv, (0, 1, 2, 3)) if lv else []
        loc = dict((x[0], x) for x in rows)
        check('result columns: location, type, size', 'alpha.h' in loc and loc['alpha.h'][1] == fx and loc['alpha.h'][2] == 'File'
              and loc['alpha.h'][3].startswith('2') and loc.get('alphafolder', ('', '', ''))[2] == 'Folder', str(loc.get('alpha.h')))
        check('match case', search(case=True) == sorted(set(all_alpha) - {'Alpha_upper.TXT'}))
        check('filter *.cpp (case-insensitive patterns, several levels)', search(filt='*.CPP') == ['alpha.cpp', 'alpha_sub.cpp'])
        check('filter with two patterns and an exclusion', search(filt='*.cpp; *.h; !*_sub*') == ['alpha.cpp', 'alpha.h'])
        check('files only', search(filesonly=True) == sorted(set(all_alpha) - {'alphafolder'}))
        check('no subfolders', search(sub=False) == sorted(['alpha.cpp', 'alpha.h', 'Alpha_upper.TXT', 'alphafolder']))
        check('size 1 to 2.5 MB', search(size=('1', '2.5')) == ['alpha.h'], '')
        check('size from 0.4 MB, no maximum (decimal, empty box)', search(size=('0.4', '')) == ['alpha.cpp', 'alpha.h', 'alpha_sub.cpp'])
        check('size up to 0,001 MB (comma decimal): small files only, no folders', search(size=('', '0,001')) == sorted(['Alpha_upper.TXT', 'alpha_long.txt', 'alpha_deep.txt']))
        d = datetime.date(2020, 1, 15)
        check('modified on one day (the whole day)', search(modified=(d, d)) == ['alpha.cpp'])
        check('list every path (no name), one level', search(name='', listall=True, sub=False) ==
              sorted(['note.txt', 'alpha.cpp', 'alpha.h', 'Alpha_upper.TXT', 'beta.cpp', 'alphafolder', 'sub', 'words2.txt'] + [x for x in os.listdir(fx) if x.startswith('long_folder')]))
        shown, logged = search(size=('abc', '2'), expect_box='Search.Navigate.SizeInvalid')
        check('a size that is not a number: message, no search', shown and logged)
        shown, logged = search(size=('5', '1'), expect_box='Search.Navigate.SizeRange')
        check('smallest size above largest: message', shown and logged)
        shown, logged = search(modified=(datetime.date(2021, 1, 2), datetime.date(2021, 1, 1)), expect_box='Search.Navigate.DateRange')
        check('first date after second: message', shown and logged)
        shown, logged = search(folder=os.path.join(fx, 'missing'), name='', listall=True, expect_box='Search.Path.NotFound')
        check('list every path in a missing folder: message (was searched before)', shown and logged)

        print('-- progress window and Stop (Search Files, C:\\Windows)')
        setbox('folder', os.environ.get('SystemRoot', r'C:\Windows')); setbox('name', ''); setbox('filter', '*.*')
        setcheck('listall', True); setcheck('sub', True); setcheck('size', False); setcheck('modified', False); setcheck('filesonly', False)
        t0 = time.time()
        T.post(dlg, WM_COMMAND, IDOK)
        pw = wait(lambda: app.titled('Search All'), 10)
        pw = pw[0] if pw else None
        check('the progress window appears', pw is not None, '(after %.2f s)' % (time.time() - t0))
        if pw:
            time.sleep(1.5)
            heading = text(u.GetDlgItem(H(pw), PROGRESS['heading']))
            status = text(u.GetDlgItem(H(pw), PROGRESS['status']))
            path = text(u.GetDlgItem(H(pw), PROGRESS['path']))
            check('heading, current folder and counts', heading.startswith('Listing every path in ') and 'checked' in status and 'found' in status and path != '',
                  repr((heading, status[:60])))
            check('the main window and the Search Files window are disabled meanwhile', not u.IsWindowEnabled(H(app.main)) and not u.IsWindowEnabled(H(dlg)))
            T.post(pw, WM_COMMAND, IDCANCEL)       # Stop
            t1 = time.time()
            gone = wait(lambda: not u.IsWindow(H(pw)), 10)
            check('Stop ends the search quickly', gone, '(%.2f s)' % (time.time() - t1))
            wait(lambda: u.IsWindowEnabled(H(app.main)), 5)
            check('the windows are enabled again', u.IsWindowEnabled(H(app.main)) and u.IsWindowEnabled(H(dlg)))
            time.sleep(1)
            lv = pane_list(app, 'Path Result')
            n = u.SendMessageW(H(lv), LVM_GETITEMCOUNT, 0, 0) if lv else 0
            check('the paths found until Stop are shown', n > 0, '(%d paths)' % n)
            check('the stop is logged', 'Stopped by the user' in log_text())
        check('a search still works after Stop', search() == all_alpha)
        # Esc closes the progress window like Stop: WM_CLOSE (the title bar X) too
        setbox('folder', os.environ.get('SystemRoot', r'C:\Windows')); setbox('name', ''); setcheck('listall', True)
        T.post(dlg, WM_COMMAND, IDOK)
        pw = wait(lambda: app.titled('Search All'), 10)
        if pw:
            T.post(pw[0], WM_CLOSE)
            check('closing the progress window stops the search', wait(lambda: not app.titled('Search All') and u.IsWindowEnabled(H(app.main)), 10))
        else:
            check('closing the progress window stops the search', False, 'no progress window')
        T.post(dlg, WM_COMMAND, IDCANCEL)
        wait(lambda: not app.titled(SEARCH_FILES_TITLE), 5)

        print('-- Search Text pane, Search All')
        find_btn = lambda: [c for c in T.kids(app.main) if u.GetDlgCtrlID(H(c)) == FIND['search_all'] and T.txt(c) == 'Search All' and u.IsWindowVisible(H(c))]
        btn = find_btn()
        if not btn:            # the command shows or hides the pane
            T.send(app.main, WM_COMMAND, ID_PANE_SEARCH_AND_REPLACE_WINDOW)
            btn = wait(find_btn, 5)
        check('the Search Text pane opens', bool(btn))
        if btn:
            fd = u.GetParent(H(btn[0]))
            fctl = lambda n: u.GetDlgItem(H(fd), FIND[n])
            def find_all(folder, what, wait_end=True):
                settext(fctl('what'), what)
                app.select_string(fctl('scope'), 'Specific Path')
                T.send(fd, WM_COMMAND, (1 << 16) | FIND['scope'], fctl('scope'))    # CBN_SELCHANGE
                settext(fctl('path'), folder)
                settext(fctl('filt'), '*.*')
                if DEBUG: print('   debug: scope', text(fctl('scope')), '| path', text(fctl('path')), '| what', text(fctl('what')), '| dlg', hex(fd), T.cls(fd))
                T.post(fd, WM_COMMAND, FIND['search_all'], btn[0])
                if not wait_end: return None
                time.sleep(.5)
                wait(lambda: not app.titled('Search All') and u.IsWindowEnabled(H(app.main)), 30)
                time.sleep(.8)
                lv = pane_list(app, 'Search Result')
                return app.list_rows(lv, (1,)) if lv else None
            r = find_all(fx, 'needle')
            texts = sorted(x[0].strip() for x in (r or []))
            check('Search All in a folder finds every line', texts == ['needle one', 'needle three', 'needle two'], str(texts))
            big = os.path.join(work, 'big')
            os.makedirs(big)
            line = ('lorem ipsum dolor sit amet ' * 4 + '\n').encode()
            block = line * (1024 * 1024 // len(line))
            for i in range(400):
                open(os.path.join(big, 'file%03d.txt' % i), 'wb').write(block + (b'needle\n' if i % 50 == 0 else b''))
            t0 = time.time()
            find_all(big, 'needle', wait_end=False)
            pw = wait(lambda: app.titled('Search All'), 10)
            check('Search Text: the progress window appears', bool(pw), '(after %.2f s)' % (time.time() - t0))
            if pw:
                time.sleep(.7)
                heading = text(u.GetDlgItem(H(pw[0]), PROGRESS['heading']))
                check('Search Text: heading names the text and the folder', heading == 'Searching for "needle" in ' + big, repr(heading))
                T.post(pw[0], WM_COMMAND, IDCANCEL)
                check('Search Text: Stop ends it', wait(lambda: not app.titled('Search All') and u.IsWindowEnabled(H(app.main)), 15))
                time.sleep(1)
            r = find_all(fx, 'needle')
            check('Search Text works after Stop', sorted(x[0].strip() for x in (r or [])) == ['needle one', 'needle three', 'needle two'])
        check('VinaText still runs', app.p.poll() is None)
    finally:
        if app: app.close()
        shutil.rmtree(AD, ignore_errors=True); shutil.copytree(bak, AD)
        subprocess.run(['reg', 'delete', r'HKCU\Software\VinaText-Vinadevs', '/f'], capture_output=True)
        subprocess.run(['reg', 'import', regbak], capture_output=True)
        subprocess.run(['cmd', '/c', 'rmdir', os.path.join(fx, 'sub', 'loop_junction')], capture_output=True)
        shutil.rmtree('\\\\?\\' + work, ignore_errors=True)
    print('\n%d passed, %d failed' % (results.count(True), results.count(False)))
    sys.exit(1 if False in results else 0)

if __name__ == '__main__':
    main()
