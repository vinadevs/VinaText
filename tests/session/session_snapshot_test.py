"""session_snapshot_test.py: unsaved changes are kept when a Release VinaText closes and come back at the next start.

Window messages go to the test instance only. bin/x64/Release/AppData is backed up before and restored after the run.
Every start opens a file (VinaText is never started without files here).

  1. close with unsaved changes (a file and an untitled document): no question, the file on disk is unchanged
  2. next start: both come back unsaved, with their text; saving writes the file and drops its snapshot;
     closing the untitled tab without saving drops its snapshot
  3. periodic snapshot: an edit is kept after a few seconds; after the process is killed it comes back
  4. setting off: closing asks, and after "Don't Save" nothing comes back
"""
import os, sys, json, time, shutil, tempfile, subprocess, hashlib
import ctypes as C
os.environ.setdefault('VINATEXT_RELEASE_CHECK_URL', 'off')   # no request to GitHub from the tests (tests/releasecheck: a mock server)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'markdown'))
import app_test as T

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
B = os.path.join(ROOT, 'bin', 'x64', 'Release')
AD = os.path.join(B, 'AppData')
BACKUP = os.path.join(AD, 'backup')
MANIFEST = os.path.join(BACKUP, 'session-snapshot.json')
WM_COMMAND, WM_CLOSE, WM_MDIACTIVATE, WM_MDIGETACTIVE = 0x111, 0x10, 0x222, 0x229
ID_FILE_NEW, ID_FILE_SAVE = 0xE100, 0xE103
IDNO = 7
SCI_GETLENGTH, SCI_GETTEXT, SCI_APPENDTEXT, SCI_SETTEXT = 2006, 2182, 2282, 2181

results = []
def check(name, ok, detail=''):
    results.append(bool(ok))
    print('%s  %s %s' % ('ok  ' if ok else 'FAIL', name, detail))


class Session(T.App):
    """one VinaText process of the Release folder (AppData handled by main)"""
    def __init__(self, files):
        self.B, self.AD, self.p, self.main, self.hp = B, AD, None, None, None
        self.p = subprocess.Popen([os.path.join(B, 'VinaText.exe')] + files, cwd=B)
        m = self.wait(lambda: [h for h in self.tops() if T.u.GetMenu(T.H(h))], 60)
        self.main = m[0] if m else None
        time.sleep(2.5)

    def read(self, editor):
        n = T.send(editor, SCI_GETLENGTH)
        p, _ = self.remote(b'\0' * (n + 1))
        T.send(editor, SCI_GETTEXT, n + 1, p)
        buf = C.create_string_buffer(n + 1)
        T.k.ReadProcessMemory(T.H(self.hp), T.H(p), buf, n + 1, None)
        return buf.raw[:n].decode('utf-8', 'replace')

    def tabs(self, ready=lambda t: True, wait=5):
        """{frame title: text of its editor}, activating each tab; read again until ready(result) or wait seconds"""
        end = time.time() + wait
        while True:
            out = self.read_tabs()
            if ready(out) or time.time() > end: return out
            time.sleep(.5)

    def read_tabs(self):
        out = {}
        for f in self.frames():
            T.send(self.mdi(), WM_MDIACTIVATE, f); time.sleep(.3)
            ed = [e for e in self.editors() if self.frame_of(e) == f]
            out[T.txt(f)] = self.read(ed[0]) if ed else None
        return out

    def activate(self, title_part):
        for f in self.frames():
            if title_part in T.txt(f):
                T.send(self.mdi(), WM_MDIACTIVATE, f); time.sleep(.3)
                return f
        return None

    def active_editor(self):
        f = T.send(self.mdi(), WM_MDIGETACTIVE)
        ed = [e for e in self.editors() if self.frame_of(e) == f]
        return ed[0] if ed else None

    def close_quietly(self, t=15):
        """WM_CLOSE; returns (exited, a question was shown)"""
        asked = False
        T.post(self.main, WM_CLOSE)
        end = time.time() + t
        while time.time() < end and self.p.poll() is None:
            if self.dialogs(): asked = True; break
            time.sleep(.1)
        return self.p.poll() is not None, asked

    def click(self, result):
        """presses the button with this result id (IDNO: Don't Save) of the test instance's message (TDM_CLICK_BUTTON)"""
        boxes = self.dialogs()
        for h in boxes: T.post(h, 0x400 + 102, result)
        return bool(boxes)

    def finish(self):
        """closes the test instance, answering Don't Save"""
        if self.p.poll() is None:
            T.post(self.main, WM_CLOSE)
            for i in range(30):
                if self.p.poll() is not None: break
                self.click(IDNO)
                time.sleep(.5)
        if self.p.poll() is None: self.p.kill(); self.p.wait()


def manifest():
    if not os.path.exists(MANIFEST): return []
    return json.load(open(MANIFEST, encoding='utf-8'))['documents']

def snapshots():
    return sorted(f for f in os.listdir(BACKUP) if f.endswith('.snapshot')) if os.path.isdir(BACKUP) else []

def settings(**values):
    F = os.path.join(AD, 'vinatext-app-settings.json')
    doc = json.load(open(F, encoding='utf-8')); v = doc['VinaText Setting']
    v['DisplayLanguage'] = 'en-US'          # the checks look for English texts; the user's own choice comes back afterwards
    v.update({k: str(x) for k, x in values.items()})
    json.dump(doc, open(F, 'w', encoding='utf-8'), indent=4)

def sha(p): return hashlib.sha256(open(p, 'rb').read()).hexdigest()


def main():
    out = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq VinaText.exe', '/FO', 'CSV', '/NH'], capture_output=True, text=True).stdout
    if any(l.startswith('"VinaText.exe"') for l in out.splitlines()): raise SystemExit('another VinaText is running: not started')
    bak = os.path.join(tempfile.gettempdir(), 'VinaText.Test.Session.AppData')
    if os.path.exists(bak): shutil.rmtree(bak)
    shutil.copytree(AD, bak)
    d = tempfile.mkdtemp(prefix='vt-session-')
    a, b, c = (os.path.join(d, n) for n in ('alpha.txt', 'beta.txt', 'gamma.txt'))
    for p, s in ((a, 'alpha line 1\r\nalpha line 2\r\n'), (b, 'beta line 1\r\n'), (c, 'gamma line 1\r\n')):
        open(p, 'wb').write(s.encode('utf-8'))
    ha = sha(a)
    s = None
    try:
        for f in snapshots(): os.remove(os.path.join(BACKUP, f))
        before = set(os.listdir(BACKUP)) if os.path.isdir(BACKUP) else set()
        if os.path.exists(MANIFEST): os.remove(MANIFEST)
        settings(ThemeMode=1, AutoSaveFileWhenCloseApp=1, SnapshotIntervalSeconds=2)

        print('-- 1. close with unsaved changes')
        s = Session([a, b])
        s.activate('alpha.txt'); p, n = s.remote('EDIT-A'); T.send(s.active_editor(), SCI_APPENDTEXT, n, p)
        T.send(s.main, WM_COMMAND, ID_FILE_NEW); time.sleep(.8)
        p, n = s.remote('UNTITLED-TEXT é中'); T.send(s.active_editor(), SCI_SETTEXT, 0, p)
        time.sleep(.5)
        exited, asked = s.close_quietly()
        check('closes without a question', exited and not asked, '(exited=%s asked=%s)' % (exited, asked))
        s.finish()
        check('the file on disk is unchanged', sha(a) == ha)
        m = manifest()
        check('two documents kept', len(m) == 2 and len(snapshots()) == 2, str([(e['title'], e['path']) for e in m]))
        check('no "(autosaved)" file written', not any('(autosaved)' in f for f in set(os.listdir(BACKUP)) - before))

        print('-- 2. next start (alpha.txt is already open when the changes are restored, as after a start that')
        print('      reopens the previous session; gamma.txt is another file)')
        s = Session([c, a])
        # titles read without activating a tab: activating one refreshed the titles and hid the missing "*"
        titles = [T.txt(f) for f in s.frames()]
        check('the "*" shows at once on both restored tabs', 'alpha.txt*' in titles and any('untitled 1*' in t for t in titles), str(titles))
        tabs = s.tabs()
        ta = [k for k in tabs if 'alpha.txt' in k]
        tu = [k for k in tabs if 'untitled' in k]
        check('alpha.txt comes back with its changes', ta and tabs[ta[0]].endswith('EDIT-A'), str(ta))
        check('alpha.txt is shown as unsaved', ta and ta[0].endswith('*'))
        check('the untitled document comes back', tu and tabs[tu[0]] == 'UNTITLED-TEXT é中', str(tu))
        check('it keeps its number and is unsaved', tu and 'untitled 1' in tu[0] and tu[0].endswith('*'))
        check('the file on disk is still unchanged', sha(a) == ha)
        check('beta.txt (no changes) is not reopened', not any('beta.txt' in k for k in tabs))
        s.activate('alpha.txt'); T.send(s.main, WM_COMMAND, ID_FILE_SAVE); time.sleep(1)
        saved = open(a, 'rb').read().decode('utf-8')
        check('saving writes the file', saved.endswith('EDIT-A'))
        m = manifest()
        check('saving drops its snapshot', not any('alpha.txt' in e['path'] for e in m) and len(snapshots()) == 1, str([e['title'] for e in m]))
        fu = s.activate('untitled')
        T.post(fu, WM_CLOSE)
        q = s.wait(s.dialogs, 5)
        check('closing the untitled tab asks', bool(q))
        s.click(IDNO); time.sleep(1)
        check('the untitled tab is closed', not s.activate('untitled'))
        check('"Don\'t Save" drops its snapshot', manifest() == [] and snapshots() == [], str(snapshots()))

        print('-- 3. periodic snapshot and a crash')
        s.activate('gamma.txt'); p, n = s.remote('EDIT-C'); T.send(s.active_editor(), SCI_APPENDTEXT, n, p)
        kept = s.wait(lambda: [e for e in manifest() if e['path'].endswith('gamma.txt')], 10)
        check('an edit is kept after a few seconds', bool(kept))
        s.p.kill(); s.p.wait()
        s = Session([a])
        tabs = s.tabs()
        tg = [k for k in tabs if 'gamma.txt' in k]
        check('after a crash the edit comes back', tg and tabs[tg[0]].endswith('EDIT-C') and tg[0].endswith('*'), str(tg))
        check('gamma.txt on disk is unchanged', open(c, 'rb').read() == b'gamma line 1\r\n')
        exited, asked = s.close_quietly()
        check('closes without a question again', exited and not asked)
        s.finish()

        print('-- 4. setting off')
        settings(AutoSaveFileWhenCloseApp=0)
        s = Session([b])
        tabs = s.tabs()
        check('kept changes still come back with the setting off', any('gamma.txt' in k and k.endswith('*') for k in tabs), str(list(tabs)))
        exited, asked = s.close_quietly(8)
        check('closing asks whether to save', asked and not exited)
        s.finish()   # Don't Save
        check('nothing is kept after "Don\'t Save"', manifest() == [] and snapshots() == [], str(snapshots()))
        check('gamma.txt on disk is unchanged', open(c, 'rb').read() == b'gamma line 1\r\n')
        s = Session([b])
        tabs = s.tabs()
        check('nothing comes back', not any('gamma.txt' in k for k in tabs), str(list(tabs)))
        s.finish()
    finally:
        if s and s.p.poll() is None: s.p.kill(); s.p.wait()
        time.sleep(.5)
        shutil.rmtree(AD); shutil.copytree(bak, AD); shutil.rmtree(bak)
        shutil.rmtree(d, ignore_errors=True)
    print('\n%d passed, %d failed' % (results.count(True), results.count(False)))
    sys.exit(0 if all(results) else 1)


if __name__ == '__main__':
    main()
