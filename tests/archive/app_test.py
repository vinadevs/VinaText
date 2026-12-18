"""app_test.py: the archive viewer (.zip .rar .7z) in a running Release VinaText.

Opening, navigation, search, sorting, preview, every viewer, passwords, nested archives, hostile archives, read-only
regression (the archives are compared before and after), privacy of the logs, temporary files, stress and leaks. Uses the
release harness (tests/release/vt.py): isolated application data, window messages to VinaText's own windows only, no
simulated input, no clipboard. Refuses to start while another VinaText runs. The archives are synthetic (make_fixtures.py).

usage: python tests/archive/app_test.py            (VT_RESULTS=file.json writes the results for run_all.py)
"""
import ctypes as C
import hashlib
import importlib.util
import os
import subprocess
import sys
import tempfile
import time
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'release'))
import vt  # noqa: E402
from vt import u, H, send, post, kids, cls, txt, wait, settext, gettext  # noqa: E402

Q = u.RegisterWindowMessageW('VinaText.Test.Archive')
R = vt.R
WM_COMMAND, WM_CLOSE, WM_CHAR, WM_KEYDOWN = 0x111, 0x10, 0x102, 0x100
ID_FILE_CLOSE, ID_FILE_SAVE, ID_FILE_SAVE_AS = 0xE102, 0xE103, 0xE104
ID_EDIT_CLEAR, ID_EDIT_CUT, ID_EDIT_PASTE, ID_EDIT_REPLACE, ID_EDIT_UNDO, ID_EDIT_REDO = 0xE120, 0xE123, 0xE125, 0xE129, 0xE12B, 0xE12C
TDM_CLICK_BUTTON = 0x400 + 102
SCI_GETREADONLY, SCI_SETREADONLY, SCI_GETLENGTH = 2140, 2171, 2006
LOADING, READY, FAILED, PASSWORD = 0, 1, 2, 3
PASS, WRONG = 'test-pass', 'wrong-pass-7731'
TEMP_ROOT = os.path.join(tempfile.gettempdir(), 'VinaText-Archive')
# what the read-only rule is about: every command that writes, changes, renames, deletes or runs
BLOCKED = {'Save': ID_FILE_SAVE, 'Save As': ID_FILE_SAVE_AS, 'Save a Copy': R['ID_FILE_SAVE_A_COPY_AS'], 'Cut': ID_EDIT_CUT, 'Paste': ID_EDIT_PASTE,
           'Delete': ID_EDIT_CLEAR, 'Undo': ID_EDIT_UNDO, 'Redo': ID_EDIT_REDO, 'Replace': ID_EDIT_REPLACE, 'Rename file': R['ID_MDI_TAB_RENAME'],
           'Delete file': R['ID_MDI_TAB_DELETE_FILE'], 'Clone file': R['ID_MDI_TAB_CLONE_FILE'], 'Copy file object': R['ID_MDI_TAB_FILE_COPY'],
           'Toggle read-only': R['ID_DOCUMENT_SET_READ_ONLY'], 'Run file': R['ID_RUN_ACTIVE_FILE'], 'Open in browser': R['ID_MDI_TAB_FILE_CHROME']}


def fnv(text):
    h = 2166136261
    data = text.encode('utf-16-le')
    for i in range(0, len(data), 2):
        h ^= data[i] | (data[i + 1] << 8)
        h = (h * 16777619) & 0xFFFFFFFF
    return h


def fingerprint(path):
    st = os.stat(path)
    return hashlib.sha256(open(path, 'rb').read()).hexdigest(), st.st_size, st.st_mtime_ns


def temp_files():
    r = []
    for d, ds, fs in os.walk(TEMP_ROOT):
        r += [os.path.join(d, f) for f in fs if f != 'lock']   # the lock tells other VinaTexts that the folder is in use
    return r


class Hung(Exception):
    pass


class Tab:
    """the archive view of the active tab"""
    def __init__(self, app, frame=None):
        self.app = app
        self.frame = frame or app.active_frame()
        self.view = None
        for c in kids(self.frame) if self.frame else []:
            if send(c, Q, 0, 0, 5000) == 0xA2C41E:
                self.view = c
                break

    def q(self, w, l=0, t=20000):
        r = send(self.view, Q, w, l, t)
        if r is None:
            if u.IsWindow(H(self.view)):
                raise Hung('VinaText stopped responding (query %d)' % w)
            return -999
        return r

    def h(self, w, l=0): return self.q(w, l) & 0xFFFFFFFF
    def state(self): return self.q(1) & 0xF
    def busy(self): return self.q(1) & 0x700
    def wait_ready(self, t=60): wait(lambda: self.state() != LOADING, t); return self.state()
    def run(self, name): return self.q(9, R['ID_ARCHIVE_' + name])
    def enabled(self, cmd): return self.q(10, cmd) == 1
    def names(self, limit=300): return [self.h(7, i) for i in range(min(limit, self.q(2)))]

    def row(self, name):
        h = fnv(name)
        for i in range(self.q(2)):
            if self.h(7, i) == h: return i
        return -1

    def select(self, name):
        i = self.row(name)
        return i >= 0 and self.q(8, i) == 1

    def folder(self): return self.h(6)
    def in_folder(self, path): return wait(lambda: self.folder() == fnv(path) and not self.q(1) & 0x400, 10) is not None and self.folder() == fnv(path)

    def open(self, name):
        """what double-click does"""
        return self.select(name) and self.run('OPEN') == 1

    def search(self, text):
        for c in kids(self.view):
            if cls(c) == 'Edit' and u.GetDlgCtrlID(H(c)) == 105:
                settext(c, text)
                return c

    def idle(self, t=30): return wait(lambda: not self.busy(), t)


def main():
    s = vt.Suite('archive_viewer', 'archive')
    def load(name, path):
        spec = importlib.util.spec_from_file_location(name, path)
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        return m
    fx = load('archive_fixtures', os.path.join(HERE, 'make_fixtures.py'))
    ofx = load('office_fixtures', os.path.join(HERE, '..', 'office', 'make_fixtures.py'))
    leftovers = temp_files()

    with vt.Isolation(settings=dict(ThemeMode=0)) as iso:
        F = os.path.join(iso.fixtures, 'archives')
        fx.make(F, False)
        O = os.path.join(iso.work, 'office')
        os.makedirs(O)
        ofx.make_word(O); ofx.make_excel(O); ofx.make_powerpoint(O)
        j = lambda n: os.path.join(F, n)
        fx.write_zip(j('office.zip'), [(n, open(os.path.join(O, n), 'rb').read()) for n in ('basic.docx', 'basic.xlsx', 'basic.pptx', 'macros.xlsx')])
        with zipfile.ZipFile(j('many.zip'), 'w', zipfile.ZIP_STORED) as z:
            for i in range(120000):
                z.writestr(zipfile.ZipInfo('folder%03d/file%06d.txt' % (i % 40, i), fx.DATE), b'')
            for i in range(30000):
                z.writestr(zipfile.ZipInfo('flat/item%05d.log' % (29999 - i), fx.DATE), b'')
        fx.write_zip(j('changing.zip'), [('before.txt', b'before')])
        watched = [n for n in os.listdir(F) if n != 'changing.zip']
        before = {n: fingerprint(j(n)) for n in watched}
        listing_before = sorted(os.listdir(F))

        app = vt.App([iso.file('plain.txt', 'an ordinary file\n')])
        dialogs_seen = []

        def titles(): return ' '.join(app.titles())

        def open_archive(name, t=30):
            app.open_files([j(name)])
            # the title is there a moment before the tab is the active one
            wait(lambda: txt(app.active_frame()).startswith(name), 20)
            tab = Tab(app)
            if tab.view: tab.wait_ready(t)
            return tab

        def close_tab():
            n = len(app.titles())
            post(app.main, WM_COMMAND, ID_FILE_CLOSE)
            return wait(lambda: len(app.titles()) < n or app.dialogs(), 10) and not app.dialogs()

        def answer(title, button=vt.IDOK, text=None, t=10):
            """a dialog with this title: text typed into its edit box, then the button"""
            d = wait(lambda: [x for x in app.dialogs() if title in txt(x)], t)
            if not d: return None
            content = [gettext(c) for c in kids(d[0]) if cls(c) in ('Edit', 'Static')]
            if text is not None:
                for c in kids(d[0]):
                    if cls(c) == 'Edit': settext(c, text)
            post(d[0], TDM_CLICK_BUTTON, button)
            post(d[0], WM_COMMAND, button)
            wait(lambda: d[0] not in app.dialogs(), 5)
            return content or ['']

        def open_entry(tab, name, title=None, t=30):
            if not tab.open(name): return None
            title = title or name
            return wait(lambda: (title + ' [Archive]') in app.titles() and txt(app.active_frame()) == title + ' [Archive]', t)

        try:
            s.check('VinaText started', app.main is not None)

            # ---------------------------------------------------------------- startup: nothing of the viewer is loaded
            mods = subprocess.run(['tasklist', '/m', 'VinaTextArchive.dll', '/fi', 'PID eq %d' % app.p.pid], capture_output=True, text=True).stdout
            s.check('the archive DLL is not loaded at startup', 'VinaText.exe' not in mods)

            # ---------------------------------------------------------------- ZIP: content, navigation
            t0 = time.perf_counter()
            z = open_archive('sample.zip')
            s.check('ZIP: an archive tab', z.view is not None)
            s.check('ZIP: opened', z.state() == READY, 'state %d, error %d' % (z.state(), z.q(5)))
            s.metric('first_zip_open_ms', round((time.perf_counter() - t0) * 1000), 'ms (tab created, DLL loaded, listed)')
            s.metric('first_zip_read_ms', z.q(16) / 1000, 'ms (DLL load and listing)')
            s.check('ZIP: files and folders counted', z.q(3) == 10 and z.q(4) == 16, (z.q(3), z.q(4)))
            s.check('ZIP: root: folders first, natural order', z.names() == [fnv(n) for n in ('data', 'deep', 'docs', 'empty folder', 'images', 'src', 'tài liệu', '日本語', 'empty.txt', 'readme.txt')])
            s.check('ZIP: nothing decompressed by opening', z.q(13) == 0 and z.q(15) == 0, (z.q(13), z.q(15)))
            s.check('ZIP: an icon for each row', all(z.q(27, i) >= 0 for i in range(z.q(2))))
            s.check('ZIP: at the root Back, Parent and Root are off', not z.run('BACK') and not z.run('PARENT') and not z.run('ROOT'))
            z.open('src')
            s.check('navigate: into src', z.in_folder('src') and z.names() == [fnv('util'), fnv('main.cpp')])
            z.open('util')
            s.check('navigate: into src/util', z.in_folder('src/util'))
            z.run('BACK')
            s.check('navigate: back', z.in_folder('src'))
            z.run('FORWARD')
            s.check('navigate: forward', z.in_folder('src/util'))
            z.run('PARENT')
            s.check('navigate: parent', z.in_folder('src'))
            z.run('ROOT')
            s.check('navigate: root', z.in_folder(''))
            z.open('tài liệu')
            s.check('navigate: Unicode folder', z.in_folder('tài liệu') and z.names() == [fnv('Ghi chú.txt')])
            z.run('ROOT'); z.in_folder('')
            z.open('empty folder')
            s.check('navigate: empty folder', z.in_folder('empty folder') and z.q(2) == 0)
            z.run('ROOT'); z.in_folder('')

            # ---------------------------------------------------------------- search and sorting
            edit = z.search('guide')
            s.check('search: box', edit is not None)
            s.check('search: whole archive by name', wait(lambda: z.q(1) & 0x10 and z.q(2) == 1 and z.row('guide.md') == 0, 10), z.q(2))
            z.q(8, 0)
            z.run('GO_TO_ENTRY')
            s.check('search: shown in its folder', z.in_folder('docs') and not z.q(1) & 0x10)
            z.search('*.txt')
            s.check('search: wildcard', wait(lambda: z.q(2) == 5, 10), z.q(2))
            z.run('SEARCH_HERE')
            s.check('search: current folder only', wait(lambda: z.q(2) == 0, 10), z.q(2))
            z.run('SEARCH_HERE')
            z.search('LOGO')
            s.check('search: letter case ignored', wait(lambda: z.q(2) == 1, 10), z.q(2))
            z.run('SEARCH_CASE')
            s.check('search: match case', wait(lambda: z.q(2) == 0, 10), z.q(2))
            z.run('SEARCH_CASE')
            z.search('src/util')
            s.check('search: by path', wait(lambda: z.row('helper.h') >= 0, 10), z.q(2))
            z.q(23, 3)
            z.search('')
            s.check('search: images only', wait(lambda: z.q(2) == 1 and z.row('logo.png') == 0, 10), z.q(2))
            z.run('SEARCH_CLOSE')
            s.check('search: closed', wait(lambda: not z.q(1) & 0x10, 5) and z.in_folder('docs'))
            z.run('ROOT'); z.in_folder('')
            z.q(18, 2 | 0x100)
            s.check('sort: by size, largest first', z.names()[-2:] == [fnv('readme.txt'), fnv('empty.txt')])
            z.q(18, 0)

            # ---------------------------------------------------------------- preview pane
            z.select('readme.txt')
            s.check('preview: text of the selected entry', wait(lambda: z.q(11) & 1 and z.h(12) == fnv('Synthetic archive of the VinaText tests.\r\nSecond line.\r\n'), 10), z.q(11))
            z.open('images'); z.in_folder('images')
            z.select('logo.png')
            s.check('preview: picture', wait(lambda: z.q(11) & 2, 10), z.q(11))
            z.run('ROOT'); z.in_folder('')
            s.check('preview: no temporary file was needed', z.q(15) == 0 and len(temp_files()) == len(leftovers), temp_files())
            z.run('TOGGLE_PREVIEW'); z.run('TOGGLE_TREE')
            s.check('panes: hidden', wait(lambda: not z.q(1) & 0xC0, 5), hex(z.q(1)))
            z.run('TOGGLE_PREVIEW'); z.run('TOGGLE_TREE')
            s.check('panes: shown again', wait(lambda: z.q(1) & 0xC0 == 0xC0, 5), hex(z.q(1)))

            # ---------------------------------------------------------------- read-only: the archive tab
            for name, cmd in BLOCKED.items():
                s.check('archive tab: %s is off' % name, not z.enabled(cmd))
            for name in ('Save', 'Paste', 'Rename file', 'Delete file', 'Clone file', 'Undo', 'Run file'):
                send(app.main, WM_COMMAND, BLOCKED[name])     # sent anyway
            time.sleep(.5)
            s.check('archive tab: the commands sent anyway do nothing', not app.dialogs() and not [f for f in os.listdir(F) if f not in listing_before], [txt(d) for d in app.dialogs()])

            # ---------------------------------------------------------------- properties
            z.run('PROPERTIES_ARCHIVE')
            c = answer('Archive Properties')
            s.check('archive properties', c and any('ZIP archive' in x and 'Comment of the archive' in x and 'Read-only' in x for x in c), c)
            z.select('readme.txt')
            z.run('PROPERTIES')
            c = answer('Properties')
            s.check('entry properties: declared and checked values are told apart', c and any('Path in archive: readme.txt' in x and '(checked: the content matches)' in x for x in c), c)

            # ---------------------------------------------------------------- an entry in a text tab
            frame = app.active_frame()
            z.open('src'); z.in_folder('src')
            t1 = time.perf_counter()
            s.check('text: opened in a tab', open_entry(z, 'main.cpp'), app.titles())
            s.metric('text_entry_open_ms', round((time.perf_counter() - t1) * 1000), 'ms')
            ed = app.editor()
            expect = fx.sample()['src/main.cpp']
            s.check('text: the content', ed and app.get_text(ed) == expect, app.get_text(ed)[:80] if ed else '')
            s.check('text: read-only', app.sci(SCI_GETREADONLY) == 1)
            app.set_text(b'changed', ed)
            send(ed, WM_CHAR, ord('x'), 0)
            s.check('text: cannot be changed', app.get_text(ed) == expect)
            for name, cmd in BLOCKED.items():
                s.check('text entry: %s is off' % name, not z.enabled(cmd))
            for name in BLOCKED:
                if name not in ('Open in browser',): send(app.main, WM_COMMAND, BLOCKED[name])
            time.sleep(.5)
            s.check('text entry: the commands sent anyway: no dialog, no change', not app.dialogs() and app.get_text(ed) == expect and app.sci(SCI_GETREADONLY) == 1, [txt(d) for d in app.dialogs()])
            s.check('text entry: never modified', '*' not in txt(app.active_frame()))
            s.check('window title: the path in the archive', txt(app.main).endswith('sample.zip!/src/main.cpp'), txt(app.main))
            # opening it again shows the same tab
            n = len(app.titles())
            send(app.mdi(), 0x222, frame); time.sleep(.5)
            z.open('main.cpp')
            s.check('text: opened again: the same tab', wait(lambda: txt(app.active_frame()) == 'main.cpp [Archive]', 10) and len(app.titles()) == n)
            s.check('entry tab closes without a question', close_tab())
            send(app.mdi(), 0x222, frame); time.sleep(.3)

            # ---------------------------------------------------------------- every viewer
            m = open_archive('media.zip')
            frame = m.frame
            s.check('image: opened in a tab', open_entry(m, 'picture.png'), app.titles())
            s.check('image: shown by the image viewer, without the list of a folder', any(txt(c) == 'Filmstrip' for c in kids(app.active_frame())) and not any(txt(c) == 'Filmstrip' and vt.visible(c) for c in kids(app.active_frame())))
            s.check('image: editing is off', not any(m.enabled(R[i]) for i in ('ID_IMAGE_EDIT', 'ID_IMAGE_CROP', 'ID_IMAGE_RESIZE', 'ID_IMAGE_RENAME', 'ID_IMAGE_DELETE')))
            s.check('image: save is off', not m.enabled(ID_FILE_SAVE) and not m.enabled(ID_FILE_SAVE_AS))
            close_tab(); send(app.mdi(), 0x222, frame); time.sleep(.3)
            s.check('PDF: opened in a tab', open_entry(m, 'page.pdf'), app.titles())
            time.sleep(1)
            # a tab alone is not enough: a PDF once opened as its raw text
            s.check('PDF: shown as pages, not as text', any(txt(c) == 'PdfPages' for c in kids(app.active_frame())) and not any(cls(c) == 'Scintilla' for c in kids(app.active_frame())), sorted({cls(c)[:20] for c in kids(app.active_frame())}))
            s.check('PDF: no message', not app.dialogs(), [txt(d) for d in app.dialogs()])
            s.check('PDF: save is off', not m.enabled(ID_FILE_SAVE) and not m.enabled(ID_FILE_SAVE_AS))
            close_tab(); send(app.mdi(), 0x222, frame); time.sleep(.3)
            s.check('Markdown: opened in a tab', open_entry(m, 'notes.md'), app.titles())
            s.check('Markdown: the source is read-only', app.sci(SCI_GETREADONLY) == 1)
            close_tab(); send(app.mdi(), 0x222, frame); time.sleep(.3)
            s.check('nothing so far needed a temporary file', len(temp_files()) == len(leftovers), temp_files())
            s.check('audio: opened in a tab', open_entry(m, 'sound.wav'), app.titles())
            tf = [f for f in temp_files() if f not in leftovers]
            s.check('audio: one private temporary file', len(tf) == 1 and tf[0].lower().startswith(TEMP_ROOT.lower()) and 'sound' not in tf[0], tf)
            if tf:
                acl = subprocess.run(['icacls', os.path.dirname(tf[0])], capture_output=True, text=True, errors='replace').stdout
                s.check('temporary folder: no access for Everyone or Users', 'Everyone' not in acl and 'BUILTIN\\Users' not in acl, acl[:300])
            close_tab(); send(app.mdi(), 0x222, frame); time.sleep(.3)
            m.q(9, R['ID_ARCHIVE_REFRESH'])
            wait(lambda: m.state() == READY and m.q(17) == 2, 10)
            s.check('audio: the temporary file is deleted (closed, cache cleared by Refresh)', wait(lambda: len(temp_files()) == len(leftovers), 15), temp_files())

            o = open_archive('office.zip')
            frame = o.frame
            OQ = u.RegisterWindowMessageW('VinaText.Test.Office')
            for name in ('basic.docx', 'basic.xlsx', 'basic.pptx', 'macros.xlsx'):
                ok = open_entry(o, name)
                s.check('%s: opened in a tab' % name, ok, app.titles())
                views = [c for c in kids(app.active_frame()) if send(c, OQ, 0, 0, 5000) == 0x0FF1CE]
                s.check('%s: converted from memory' % name, views and wait(lambda: send(views[0], OQ, 1, 0) & 0xF == 1, 30))
                s.check('%s: save is off' % name, not o.enabled(ID_FILE_SAVE))
                close_tab(); send(app.mdi(), 0x222, frame); time.sleep(.3)

            # ---------------------------------------------------------------- nothing is run
            x = open_archive('scripts.zip')
            frame = x.frame
            children_before = children(app.p.pid)
            for name in ('run.bat', 'run.ps1', 'run.js', 'run.py', 'run.vbs', 'run.cmd'):
                ok = open_entry(x, name)
                s.check('%s: shown as read-only text' % name, ok and wait(lambda: app.sci(SCI_GETREADONLY) == 1 and b'never run' in (app.get_text() or b''), 5), app.titles())
                close_tab(); send(app.mdi(), 0x222, frame); time.sleep(.2)
            for name in ('setup.exe', 'lib.dll', 'link.lnk', 'setup.msi'):
                n = len(app.titles())
                x.open(name)
                s.check('%s: refused with an explanation, no tab' % name, answer('Open from Archive') is not None and len(app.titles()) == n)
            s.check('no program was started', children(app.p.pid) <= children_before, children(app.p.pid) - children_before)

            # ---------------------------------------------------------------- 7z and RAR, ordinary and solid
            for name in ('plain.7z', 'solid.7z', 'rar4.rar', 'rar4-solid.rar', 'rar5.rar', 'rar5-solid.rar', 'ppmd.zip', 'aes256.zip', 'xz.zip', 'deflate64.zip'):
                a = open_archive(name)
                ok = a.view and a.state() == READY
                s.check('%s: opened' % name, ok, a.q(5) if a.view else 'no tab')
                if ok and name.startswith(('plain', 'solid', 'rar')):
                    frame = a.frame
                    a.open('src'); a.in_folder('src')
                    s.check('%s: an entry opened' % name, open_entry(a, 'main.cpp') and app.get_text() == expect, app.titles())
                    close_tab(); send(app.mdi(), 0x222, frame); time.sleep(.2)
                if name in ('solid.7z', 'rar5-solid.rar'):
                    a.run('ROOT'); a.in_folder('')
                    dash = [a.h(22, i) for i in range(a.q(2)) if a.q(24, i) == 0]
                    if name == 'solid.7z': s.check('solid.7z: no invented compressed size for an entry', dash and any(h == fnv('—') for h in dash))
                close_tab()

            # ---------------------------------------------------------------- passwords
            for name in ('zipcrypto.zip', 'aes256.zip', 'encrypted.7z', 'rar4-encrypted.rar', 'rar5-encrypted.rar'):
                kept = Tab(app, [f for f in app.frames() if txt(f) == 'sample.zip'][0]).q(13)
                p = open_archive(name)
                s.check('%s: the names are listed without the password' % name, p.view and p.state() == READY and not app.dialogs(), p.q(5) if p.view else '')
                frame = p.frame
                p.open('src'); p.in_folder('src')
                p.select('main.cpp')
                time.sleep(.5)
                s.check('%s: selecting an entry does not ask for the password' % name, not app.dialogs())
                p.open('main.cpp')
                c = answer('Password', vt.IDOK, WRONG)
                s.check('%s: asks for the password' % name, c is not None)
                c = answer('Password', vt.IDOK, PASS)
                s.check('%s: a wrong password is told and asked again' % name, c is not None and any('wrong' in q for q in c), c)
                s.check('%s: opened with the password' % name, wait(lambda: txt(app.active_frame()) == 'main.cpp [Archive]', 15) and app.get_text() == expect, app.titles())
                close_tab(); send(app.mdi(), 0x222, frame); time.sleep(.2)
                p.run('ROOT'); p.in_folder('')
                p.open('readme.txt')
                s.check('%s: the password is asked once for the tab' % name, wait(lambda: txt(app.active_frame()) == 'readme.txt [Archive]', 15) and not app.dialogs(), app.titles())
                close_tab(); send(app.mdi(), 0x222, frame); time.sleep(.2)
                s.check('%s: encrypted content is not kept in the cache' % name, p.q(13) == kept, (kept, p.q(13)))
                close_tab()
            for name in ('encrypted-headers.7z', 'rar4-encrypted-headers.rar', 'rar5-encrypted-headers.rar'):
                app_open = __import__('threading').Thread(target=app.open_files, args=([j(name)],))
                app_open.start()
                c = answer('Password', vt.IDCANCEL)
                app_open.join(10)
                p = Tab(app)
                s.check('%s: asks before listing; Cancel keeps the tab' % name, c is not None and p.view and p.state() == PASSWORD, c)
                btn = [b for b in kids(p.view) if cls(b) == 'Button' and u.GetDlgCtrlID(H(b)) == 110]
                post(p.view, WM_COMMAND, 110, btn[0] if btn else 0)
                answer('Password', vt.IDOK, WRONG)
                c = answer('Password', vt.IDOK, PASS)
                s.check('%s: wrong, then right password' % name, c is not None and wait(lambda: p.state() == READY, 15), p.state())
                s.check('%s: listed' % name, p.q(3) == 10, p.q(3))
                close_tab()

            # ---------------------------------------------------------------- archives inside archives
            n = open_archive('nested.zip')
            first = n.frame
            depth, name = 0, 'inner6.zip'
            while depth < 3:
                if not open_entry(n, name): break
                n = Tab(app)
                if not n.view or n.wait_ready(15) != READY: break
                depth += 1
                name = 'inner%d.zip' % (6 - depth)
            s.check('nested: three levels (the default limit)', depth == 3, depth)
            k_ = len(app.titles())
            n.open(name)
            s.check('nested: the fourth level is refused with an explanation', answer('Open from Archive') is not None and len(app.titles()) == k_)
            s.check('nested: an entry of the innermost archive', open_entry(n, 'level3.txt') and app.get_text() == b'level 3', app.titles())
            s.check('nested: the title bar shows the whole path', 'nested.zip!/inner6.zip!/inner5.zip!/inner4.zip!/level3.txt' in txt(app.main), txt(app.main))
            send(app.mdi(), 0x222, first); time.sleep(.3)
            close_tab()
            app.activate('level3.txt [Archive]')
            s.check('nested: closing the outer archive keeps the opened entry', app.get_text() == b'level 3')
            for t_ in [t for t in app.titles() if t.endswith('[Archive]')]:
                app.activate(t_); close_tab()

            # ---------------------------------------------------------------- hostile and damaged archives
            h = open_archive('hostile-names.zip')
            s.check('hostile names: listed', h.state() == READY and h.q(3) == 20, h.q(3))
            h.search('evil')
            s.check('hostile names: "../../evil.txt" opens as text only', wait(lambda: h.q(2) == 1, 10) and open_entry(h, 'evil.txt'), app.titles())
            close_tab()
            app.activate('hostile-names.zip'); close_tab()
            s.check('hostile names: nothing was written anywhere near', not os.path.exists(os.path.join(iso.fixtures, 'evil.txt')) and not os.path.exists(os.path.join(iso.work, 'evil.txt'))
                    and sorted(os.listdir(F)) == listing_before)
            b = open_archive('bomb.zip')
            k_ = len(app.titles())
            m0 = app.metrics()['peak_working_set_mb']
            b.open('zeros.txt')
            s.check('ZIP bomb (300 MB): refused by its size', answer('Open from Archive') is not None and len(app.titles()) == k_)
            s.check('ZIP bomb: the small entry next to it opens', open_entry(b, 'small.txt') and app.get_text() == b'small')
            s.check('ZIP bomb: memory did not grow by it', app.metrics()['peak_working_set_mb'] - m0 < 100, (m0, app.metrics()['peak_working_set_mb']))
            close_tab(); app.activate('bomb.zip'); close_tab()
            l = open_archive('lying.zip')
            l.open('liar.txt')
            c = answer('Open from Archive')
            s.check('a size that lies: an error, no tab', c is not None and 'liar.txt [Archive]' not in app.titles(), c)
            close_tab()
            b = open_archive('badcrc.zip')
            b.open('src'); b.in_folder('src'); b.open('main.cpp')
            s.check('damaged entry: an error, no tab', answer('Open from Archive') is not None and 'main.cpp [Archive]' not in app.titles())
            close_tab()
            b = open_archive('links.zip')
            b.open('link-to-passwd')
            s.check('a link is never followed', answer('Open from Archive') is not None and len(temp_files()) == len(leftovers))
            close_tab()
            for name, errors in (('zero.zip', (6,)), ('text.zip', (7,)), ('random.rar', None), ('random4.rar', None), ('random.7z', None), ('header-bomb.7z', None), ('truncated.7z', None)):
                b = open_archive(name)
                s.check('%s: explained in the tab' % name, b.view and b.state() == FAILED and b.q(5) > 0 and not app.dialogs(), (b.state(), b.q(5)) if b.view else 'no tab')
                close_tab()
            b = open_archive('empty.zip')
            s.check('empty.zip: an empty list, no error', b.state() == READY and b.q(2) == 0)
            close_tab()
            b = open_archive('duplicate.zip')
            names = b.names()
            s.check('duplicate names stay separate entries', names.count(fnv('same.txt')) == 2 and fnv('Case.txt') in names and fnv('case.txt') in names)
            close_tab()

            # ---------------------------------------------------------------- the archive changes on disk
            c1 = open_archive('changing.zip')
            fx.write_zip(j('changing.zip'), [('after.txt', b'after'), ('more.txt', b'more')])
            os.utime(j('changing.zip'), (time.time() + 9, time.time() + 9))
            s.check('changed by another program: noticed', wait(lambda: c1.q(1) & 0x20 and c1.q(1) & 0x800, 15), hex(c1.q(1)))
            c1.open('before.txt')
            s.check('changed: no old entry is read from the new file', answer('Open from Archive') is not None and 'before.txt [Archive]' not in app.titles())
            c1.run('REFRESH')
            s.check('changed: reloaded', wait(lambda: c1.state() == READY and c1.q(2) == 2 and not c1.q(1) & 0x20, 10), c1.q(2))
            try:
                os.rename(j('changing.zip'), j('changing.zip') + '.moved'); os.rename(j('changing.zip') + '.moved', j('changing.zip')); free = True
            except OSError as e:
                free = str(e)
            s.check('the archive is not locked by the viewer', free is True, free)
            close_tab()

            # ---------------------------------------------------------------- 150,000 entries
            t2 = time.perf_counter()
            app.open_files([j('many.zip')])
            wait(lambda: 'many.zip' in titles(), 20)
            slow = 0
            g = Tab(app)
            while g.state() == LOADING and time.perf_counter() - t2 < 60:
                t3 = time.perf_counter(); send(app.main, 0, 0, 0); slow = max(slow, time.perf_counter() - t3); time.sleep(.02)
            s.check('150,000 entries: opened', g.state() == READY and g.q(3) == 150000, g.q(3))
            s.metric('zip_150000_entries_open_ms', round((time.perf_counter() - t2) * 1000), 'ms')
            s.metric('zip_150000_entries_longest_wait_ms', round(slow * 1000), 'ms (window message while loading)')
            s.check('150,000 entries: VinaText stayed responsive', slow < 1.5, slow)
            s.check('150,000 entries: notice shown', g.q(1) & 0x800)
            t2 = time.perf_counter()
            g.open('flat')
            wait(lambda: g.q(2) == 30000, 20)
            s.metric('folder_30000_entries_ms', round((time.perf_counter() - t2) * 1000), 'ms (folder opened and sorted)')
            s.check('30,000 rows: in natural order', g.h(7, 0) == fnv('item00000.log') and g.h(7, 29999) == fnv('item29999.log'))
            t2 = time.perf_counter()
            g.search('file0999')
            s.check('150,000 entries: search', wait(lambda: g.q(2) == 100 and not g.q(1) & 0x400, 20), g.q(2))
            s.metric('search_150000_entries_ms', round((time.perf_counter() - t2) * 1000) - 250, 'ms (after the 250 ms typing pause)')
            for q_ in ('f', 'fi', 'fil', 'file', 'file1', 'file11'):     # typing: each search replaces the one before
                g.search(q_)
                time.sleep(.26)
            s.check('150,000 entries: the last search wins', wait(lambda: not g.q(1) & 0x400 and g.q(2) == 10000, 20), g.q(2))
            s.metric('private_mb_with_150000_entries', app.metrics()['private_mb'], 'MB')
            close_tab()
            # closed while it loads, several times
            for i in range(6):
                app.open_files([j('many.zip')])
                time.sleep(.05 * i)
                close_tab()
            s.check('closed while loading: responsive, no message', app.responsive(5000) and not app.dialogs())
            g = open_archive('many.zip')
            g.run('REFRESH'); time.sleep(.05); g.run('CANCEL')
            s.check('loading cancelled or finished, the tab still works', wait(lambda: g.state() in (READY, FAILED), 15))
            post(g.view, WM_COMMAND, 109, 0)
            s.check('loaded again after that', wait(lambda: g.state() == READY and g.q(3) == 150000, 30), g.state())
            close_tab()

            # ---------------------------------------------------------------- stress: selections, tabs, leaks
            z = Tab(app, [f for f in app.frames() if txt(f) == 'sample.zip'][0])
            send(app.mdi(), 0x222, z.frame); time.sleep(.3)
            z.run('ROOT'); z.in_folder('')
            for i in range(300):
                z.q(8, i % 10)
                if i % 60 == 0: time.sleep(.15)
            z.select('readme.txt')
            s.check('300 quick selections: the last one is shown', wait(lambda: z.q(11) & 1 and z.h(12) == fnv('Synthetic archive of the VinaText tests.\r\nSecond line.\r\n'), 10))
            base = None
            for i in range(14):
                a = open_archive('rar5.rar' if i % 2 else 'solid.7z')
                a.open('images'); a.in_folder('images'); a.select('logo.png')
                wait(lambda: a.q(11) & 2, 5)
                close_tab()
                if i == 5: time.sleep(1); base = app.metrics()
            time.sleep(1)
            end = app.metrics()
            for what in ('gdi', 'user', 'handles'):
                s.metric('%s_after_8_more_open_close' % what, end[what] - base[what], 'objects')
            s.check('no GDI leak', end['gdi'] - base['gdi'] <= 8, (base['gdi'], end['gdi']))
            s.check('no USER leak', end['user'] - base['user'] <= 8, (base['user'], end['user']))
            s.check('no handle leak', end['handles'] - base['handles'] <= 24, (base['handles'], end['handles']))
            s.check('no memory leak', end['private_mb'] - base['private_mb'] <= 24, (base['private_mb'], end['private_mb']))
            s.check('no task still runs', wait(lambda: z.q(20) == 0, 10), z.q(20))
            s.check('memory cache within its limit', z.q(13) <= 128 << 20, z.q(13))

            # ---------------------------------------------------------------- ended while a temporary file is open
            m = open_archive('media.zip') if 'media.zip' not in app.titles() else Tab(app, app.activate('media.zip'))
            open_entry(m, 'sound.wav')
            s.check('a temporary file exists before VinaText is ended', len(temp_files()) > len(leftovers))
        except Hung as e:
            s.check('VinaText kept responding', False, str(e))
        app.p.kill(); app.p.wait()
        stale = [f for f in temp_files() if f not in leftovers]
        s.check('killed: the temporary file is left behind', stale, stale)

        # ---------------------------------------------------------------- the next start cleans up; normal end
        iso.reset_session()
        app = vt.App([j('sample.zip')])
        s.check('next start: the files left behind are deleted', wait(lambda: not [f for f in temp_files() if f not in leftovers], 20), temp_files())
        m = open_archive('media.zip')
        opened = open_entry(m, 'sound.wav')
        open_entry_tab = (opened, app.titles(), [txt(d) for d in app.dialogs()])
        s.check('temporary file in use at the end', len(temp_files()) > len(leftovers), open_entry_tab)
        code = app.close()
        s.check('VinaText closed normally', code == 0, code)
        s.check('normal end: no temporary file remains', len(temp_files()) == len(leftovers), temp_files())

        # ---------------------------------------------------------------- session: entries are not reopened
        iso.set_settings(KeepPreviousEditorState=1)
        app = vt.App([j('sample.zip')])
        z = Tab(app); z.wait_ready()
        open_entry(z, 'readme.txt')
        app.close()
        app = vt.App([iso.file('plain.txt', 'an ordinary file\n')])
        time.sleep(2)
        s.check('session: the archive may come back, its entries do not, no message', 'readme.txt [Archive]' not in app.titles() and not app.dialogs(), (app.titles(), [txt(d) for d in app.dialogs()]))
        # the viewer switched off in the settings
        app.close()
        iso.set_settings(KeepPreviousEditorState=0, ArchiveOpenInViewer=0)
        iso.reset_session()
        app = vt.App([j('sample.zip')])
        time.sleep(1)
        s.check('setting: switched off, no archive tab', Tab(app).view is None)
        s.check('closed normally', app.close() == 0)

        # ---------------------------------------------------------------- read-only regression and privacy
        for n in watched:
            s.check('unchanged: %s (SHA-256, size, modified time)' % n, fingerprint(j(n)) == before[n])
        s.check('no file created next to the archives', sorted(os.listdir(F)) == listing_before, set(os.listdir(F)) ^ set(listing_before))
        logs = ''
        for d, ds, fs in os.walk(os.path.join(iso.work, 'logs')):
            for f in fs: logs += open(os.path.join(d, f), encoding='utf-8', errors='replace').read()
        mine = [x for x in logs.splitlines() if 'Archive Viewer' in x]
        s.check('log: Archive Viewer records', mine, len(mine))
        s.check('log: no password anywhere', PASS not in logs and WRONG not in logs)
        bad = [x for x in logs.splitlines() if any(w in x for w in ('main.cpp', 'evil.txt', 'sound.wav', 'helper.h', 'logo.png', 'small.txt'))]
        s.check('log: no name of an archive entry', not bad, bad[:3])
        saved = ''
        for d, ds, fs in os.walk(vt.AD):
            for f in fs: saved += open(os.path.join(d, f), encoding='utf-8', errors='replace').read()
        reg = subprocess.run(['reg', 'query', vt.REG, '/s'], capture_output=True, text=True, errors='replace').stdout
        s.check('settings, session and registry: no password', not any(w in t for w in (PASS, WRONG) for t in (saved, reg)))
        s.check('settings, session and registry: no entry of an archive', not any(w in t for w in ('main.cpp', 'evil.txt', 'sound.wav') for t in (saved, reg)),
                [w for w in ('main.cpp', 'evil.txt', 'sound.wav') if w in saved or w in reg])
        s.check('no crash report', not iso.crash_reports(), iso.crash_reports())
    s.finish()


def children(pid):
    """names of the programs started by a process"""
    out = subprocess.run(['powershell', '-NoProfile', '-Command', 'Get-CimInstance Win32_Process -Filter "ParentProcessId=%d" | ForEach-Object { $_.Name }' % pid],
                         capture_output=True, text=True).stdout
    return set(out.split())


if __name__ == '__main__':
    main()
