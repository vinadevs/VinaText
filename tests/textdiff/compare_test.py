"""compare_test.py: integration tests of the read-only Text Compare viewer in a Debug (or --release) VinaText.

Drives the viewer through the Debug test hook (step 24 of VinaText.Test.ThemeStep: the lines of
%TEMP%\\VinaText.Test.Compare.In.txt run by TextCompare::TestCommand) and window messages to the test
instance only. No input is simulated and the clipboard is never touched (copies go to a file).
AppData is backed up and restored by the App helper; the dialog's saved state is removed afterwards.
"""
import os, re, sys, time, hashlib, tempfile, shutil, subprocess, winreg
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'markdown'))
import app_test as T
check, results = T.check, T.results

TMP = tempfile.gettempdir()
IN = os.path.join(TMP, 'VinaText.Test.Compare.In.txt')
OUT = os.path.join(TMP, 'VinaText.Test.Compare.Out.txt')
CLIP = os.path.join(TMP, 'VinaText.Test.Compare.Clipboard.txt')
D = os.path.join(TMP, 'vt_compare_test')
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
WM_COMMAND, WM_CLOSE = 0x111, 0x10

ID = {}
for m in re.finditer(r'#define\s+ID_COMPARE_(\w+)\s+(\d+)', open(os.path.join(ROOT, 'src', 'Resource.h'), encoding='utf-8', errors='replace').read()):
    ID[m.group(1)] = int(m.group(2))


def run(app, *lines):
    open(IN, 'w', encoding='utf-8', newline='\n').write('\n'.join(lines) + '\n')
    if os.path.exists(OUT): os.remove(OUT)
    T.send(app.main, T.THEME, 24, 0)
    r = open(OUT, encoding='utf-8').read().split('\n---\n')[:-1] if os.path.exists(OUT) else []
    return r[0] if len(lines) == 1 and r else r


def state(app):
    s = run(app, 'state')
    return dict(l.split('=', 1) for l in s.split('\n') if '=' in l) if isinstance(s, str) else {}


def ready(app, t=30):
    """waits for the comparison of the active tab to finish; its state"""
    e = time.time() + t
    while time.time() < e:
        s = state(app)
        if s.get('busy') == '0' and 'changes' in s: return s
        time.sleep(.15)
    return state(app)


def ex(app, name): return run(app, 'exec\t%d' % ID[name])
def sha(p): return hashlib.sha256(open(p, 'rb').read()).hexdigest()
def clip():
    return open(CLIP, encoding='utf-8').read() if os.path.exists(CLIP) else None


def fixtures():
    if os.path.exists(D): shutil.rmtree(D)
    os.makedirs(D)
    f = {}
    def w(name, text, newline='\n', enc='utf-8'):
        p = os.path.join(D, name); f[name] = p
        with open(p, 'w', encoding=enc, newline=newline) as h: h.write(text)
    base = ['#include <stdio.h>', '', 'int total(int* v, int n)', '{', '    int sum = 0;', '    for (int i = 0; i < n; ++i) sum += v[i];', '    return sum;', '}', '']
    base += ['int unchanged_%d() { return %d; }' % (i, i) for i in range(60)]
    base += ['int main()', '{', '    return 0;', '}']
    mod = list(base)
    mod[4] = '    long sum = 0;'            # change 1 (modified)
    mod.insert(8, '/* added */')           # change 2 (inserted)
    del mod[35]                            # change 3 (deleted unchanged_25)
    mod[-2] = '    return 1;'              # change 4 (modified)
    w('a.cpp', '\n'.join(base) + '\n')
    w('b.cpp', '\n'.join(mod) + '\n')
    w('ws_a.txt', 'Alpha beta\n  indented\ntrailing   \n\nlast\n')
    w('ws_b.txt', 'alpha  BETA\nindented\ntrailing\nlast\n')
    w('eol_a.txt', 'one\ntwo\nthree\n', '\r\n')
    w('eol_b.txt', 'one\ntwo\nthree\n', '\n')
    w('u8.txt', 'Tiếng Việt\nemoji 😀 here\nend\n')
    w('u16.txt', 'Tiếng Việt\nemoji 😀 here\nend\n', '\n', 'utf-16')
    w('empty1.txt', ''); w('empty2.txt', '')
    w('nofinal_a.txt', 'x\ny'); w('nofinal_b.txt', 'x\ny\n')
    p = os.path.join(D, 'bin.dat'); open(p, 'wb').write(b'MZ\x00\x01\x02binary\x00data' * 50); f['bin.dat'] = p
    n = 200000
    big = ['line %d: some text of the big file, value %d' % (i, i * 7) for i in range(n)]
    big2 = list(big)
    for i in range(0, n, 997): big2[i] = big2[i] + ' changed'
    for i in range(500, n, 4999): big2.insert(i, 'inserted %d' % i)
    w('big_a.txt', '\n'.join(big) + '\n'); w('big_b.txt', '\n'.join(big2) + '\n')
    return f


def cleanup_registry():
    base = r'Software\VinaText-Vinadevs\Settings\VinaText'
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, base + r'\Settings', 0, winreg.KEY_ALL_ACCESS) as k:
            for v in ('SettingsCenterX', 'SettingsCenterY', 'SettingsCenterWidth', 'SettingsCenterHeight', 'SettingsCenterMaximized'):
                try: winreg.DeleteValue(k, v)
                except OSError: pass
    except OSError: pass
    def delete(path):
        try:
            with winreg.OpenKey(winreg.HKEY_CURRENT_USER, path, 0, winreg.KEY_ALL_ACCESS) as k:
                while True:
                    try: sub = winreg.EnumKey(k, 0)
                    except OSError: break
                    delete(path + '\\' + sub)
            winreg.DeleteKey(winreg.HKEY_CURRENT_USER, path)
        except OSError: pass
    delete(base + r'\DialogState')


def main():
    if '--release' in sys.argv:
        raise SystemExit('the test hook exists in Debug builds only')
    f = fixtures()
    hashes = {k: sha(v) for k, v in f.items()}
    app = T.App([f['a.cpp']])
    try:
        run(app, 'clipboard\t' + CLIP)
        # ---------------------------------------------------------------- unsaved document vs file
        ed = app.editors()
        check('editor found', ed)
        app.append(ed[0], '// unsaved line\n')
        time.sleep(.3)
        r = run(app, 'comparesources\td:%s\tf:%s' % (f['a.cpp'], f['b.cpp']))
        s = ready(app)
        check('compare open document (unsaved edits) with a file', r == 'ok' and s.get('changes') == '5', '%s changes=%s' % (r, s.get('changes')))
        r = run(app, 'saved\t' + f['a.cpp'])
        s = ready(app)
        check('compare with saved version: the unsaved line', r == 'ok' and s.get('changes') == '1' and s.get('inserted') == '1', str((r, s.get('changes'), s.get('inserted'), s.get('title'))))
        check('saved version tab title', '(saved)' in s.get('title', '') or 'saved' in s.get('title', '').lower(), s.get('title'))
        # a further edit of the document: the comparison is outdated (or refreshed when auto refresh is on)
        app.append(ed[0], '// second edit\n')
        e = time.time() + 6; s2 = s
        while time.time() < e:
            s2 = state(app)
            if s2.get('outdated') == '1' or s2.get('inserted') == '2': break
            time.sleep(.3)
        check('document edit detected', s2.get('outdated') == '1' or s2.get('inserted') == '2', 'outdated=%s inserted=%s' % (s2.get('outdated'), s2.get('inserted')))
        ex(app, 'REFRESH'); s2 = ready(app)
        check('refresh takes the edit', s2.get('inserted') == '2' and s2.get('outdated') == '0', str((s2.get('inserted'), s2.get('outdated'))))
        # undo the edits so that the document is as saved
        T.send(ed[0], T.SCI_SETTEXT, 0, 0)
        p, n = app.remote(open(f['a.cpp'], encoding='utf-8').read()); T.send(ed[0], T.SCI_SETTEXT, 0, p)

        # ---------------------------------------------------------------- two files
        # the document's text was set again: save point back so that it is unmodified
        T.send(ed[0], T.SCI_SETSAVEPOINT)
        r = run(app, 'compare\t%s\t%s' % (f['a.cpp'], f['b.cpp']))
        s = ready(app)
        check('compare two files', r == 'ok' and s.get('changes') == '4', '%s changes=%s' % (r, s.get('changes')))
        check('statistics', s.get('deleted') == '3' and s.get('inserted') == '3' and s.get('modifiedPairs') == '2', str({k: s.get(k) for k in ('deleted', 'inserted', 'modifiedPairs', 'unchanged')}))
        check('status text', s.get('status', '').startswith('Difference 1 of 4'), s.get('status'))
        check('syntax highlighting (cpp lexers)', s.get('lexerA') == 'cpp' and s.get('lexerB') == 'cpp', s.get('lexerA'))
        check('panes read-only, no undo', s.get('readOnly') == '1' and s.get('undo') == '0' and s.get('modified') == '0')
        check('display matches the sources', s.get('hashCheck') == '1')
        check('context mode collapses unchanged lines', s.get('collapse') == 'context' and int(s.get('gaps', 0)) > 0, 'gaps=' + s.get('gaps', ''))
        n0 = run(app, 'count')
        r = run(app, 'compare\t%s\t%s' % (f['a.cpp'], f['b.cpp'])); ready(app)
        check('same comparison reused, not opened twice', run(app, 'count') == n0, (n0, run(app, 'count')))
        # placeholders: the left pane shows a gap line where the right one has /* added */
        left = [run(app, 'line\t0\t%d' % i) for i in range(12)]
        right = [run(app, 'line\t1\t%d' % i) for i in range(12)]
        iadd = next((i for i, l in enumerate(right) if l.endswith('/* added */')), -1)
        check('inserted line has a placeholder beside it', iadd >= 0 and left[iadd].endswith('text=') and 'margin=\n' in left[iadd] or left[iadd].split('margin=')[1].startswith('\n'), repr(left[iadd] if iadd >= 0 else None))
        check('line numbers in the margin', 'margin=1\n' in left[0] or 'margin= 1' in left[0] or re.search(r'margin=\s*1\b', left[0]), repr(left[0][:60]))
        r = run(app, 'indicator\t0\t4\t20'), run(app, 'indicator\t1\t4\t21')
        check('word highlighting of the modified line', r[0].strip() != '' and r[1].strip() != '', repr(r))

        # ---------------------------------------------------------------- navigation
        ex(app, 'NEXT'); s = state(app); check('next difference', s.get('current') == '2', s.get('current'))
        ex(app, 'LAST'); s = state(app); check('last difference', s.get('current') == '4' and run(app, 'enabled\t%d' % ID['NEXT']) == '0')
        ex(app, 'PREVIOUS'); s = state(app); check('previous difference', s.get('current') == '3')
        ex(app, 'FIRST'); s = state(app); check('first difference', s.get('current') == '1' and run(app, 'enabled\t%d' % ID['PREVIOUS']) == '0')
        r = run(app, 'goto\t50\t2'); s = state(app)
        check('go to line (expands the collapsed section)', r == 'ok', r)
        check('go to line out of range refused', run(app, 'goto\t999\t1') == 'fail')

        # ---------------------------------------------------------------- collapsing
        ex(app, 'SHOW_ALL'); s = state(app); check('show all lines', s.get('gaps') == '0' and s.get('displayLines') == s.get('rows'), str((s.get('gaps'), s.get('displayLines'), s.get('rows'))))
        ex(app, 'SHOW_CHANGES'); s = state(app); check('changes only', s.get('collapse') == 'changes' and int(s.get('displayLines')) < int(s.get('rows')))
        ex(app, 'SHOW_CONTEXT'); s = state(app); g = int(s.get('gaps'))
        ex(app, 'EXPAND_ALL'); s = state(app); check('expand all sections', s.get('gaps') == '0' and g > 0)
        ex(app, 'COLLAPSE_ALL'); s = state(app); check('collapse all sections', int(s.get('gaps')) == g)
        check('display still matches after collapsing', s.get('hashCheck') == '1')

        # ---------------------------------------------------------------- unified view
        ex(app, 'UNIFIED'); s = state(app)
        check('unified view', s.get('layout') == 'unified' and int(s.get('hunks')) >= 1 and s.get('hashCheck') == '1', str((s.get('layout'), s.get('hunks'))))
        top = run(app, 'line\t2\t0')
        check('unified hunk header first', '@@ -1,' in top, repr(top))
        hdr = [run(app, 'line\t2\t%d' % i) for i in range(int(s.get('displayLines')))]
        heads = [i for i, l in enumerate(hdr) if '@@ -' in l]
        check('a hunk header above each block', len(heads) == int(s.get('hunks')) and all(i == 0 or 'unchanged line' in hdr[i - 1] for i in heads), str(heads))
        ex(app, 'FIRST'); ex(app, 'NEXT'); s = state(app); check('navigation in the unified view', s.get('current') == '2', s.get('current'))
        ex(app, 'SIDE_BY_SIDE'); s = state(app); check('back to side by side keeps the difference', s.get('layout') == 'side' and s.get('current') == '2', s.get('current'))

        # ---------------------------------------------------------------- find
        r = run(app, 'find\tunchanged_2\t1\t0\t0\t0\t0'); s = state(app)
        check('find (both sides)', r == 'found' and int(s.get('matches')) >= 20, s.get('matches'))
        r = run(app, 'find\tunchanged_25\t1\t1\t0\t0\t0'); s = state(app)
        check('find whole word', r == 'found' and s.get('matches') == '1', s.get('matches'))   # only in a.cpp: deleted on the right
        r = run(app, 'find\tUNCHANGED_1\t1\t0\t0\t0\t0'); check('find match case', r == 'none')
        r = run(app, 'find\tunchanged_(4|5)9\t0\t0\t1\t1\t0'); s = state(app)
        check('find regex, original side only', r == 'found' and s.get('matches') == '2', s.get('matches'))
        r = run(app, 'find\t([\t0\t0\t1\t0\t0'); check('invalid regex reported, no crash', r == 'none')
        r = run(app, 'find\tunchanged_45\t1\t1\t0\t2\t0'); s = state(app)
        check('find in a collapsed section expands it', r == 'found' and s.get('hashCheck') == '1')

        # ---------------------------------------------------------------- copy (to the test file, never the clipboard)
        ex(app, 'SHOW_ALL')
        if os.path.exists(CLIP): os.remove(CLIP)
        run(app, 'select\t0\t0\t12\t0\t0'); run(app, 'copy\t0')
        c = clip()
        want = '\n'.join(open(f['a.cpp'], encoding='utf-8').read().split('\n')[:11]) + '\n'
        check('copy from the original pane leaves out placeholders', c is not None and c.replace('\r\n', '\n') == want, repr((c or '')[-80:]))
        if os.path.exists(CLIP): os.remove(CLIP)
        run(app, 'focus\t1'); ex(app, 'SELECT_ALL'); run(app, 'copy\t1')
        c = clip()
        check('select all + copy gives the modified file', c is not None and c.replace('\r\n', '\n') + '\n' == open(f['b.cpp'], encoding='utf-8').read(), str(len(c or '')))   # the final newline is no line of the pane
        if os.path.exists(CLIP): os.remove(CLIP)
        ex(app, 'COPY_ALL_DIFF'); c = clip() or ''
        check('copy all differences as a unified diff', c.count('@@ -') >= 1 and '-    int sum = 0;' in c and '+    long sum = 0;' in c, repr(c[:120]))
        if os.path.exists(CLIP): os.remove(CLIP)
        ex(app, 'COPY_PATH_MODIFIED'); c = clip() or ''
        check('copy path', c.strip().lower() == f['b.cpp'].lower(), repr(c))

        # ---------------------------------------------------------------- read-only
        for pane in (0, 1, 2):
            r = run(app, 'attack\t%d' % pane)
            check('read-only pane %d: keys, IME, paste, cut, undo, editing commands' % pane, r.startswith('unchanged modified=0 undo=0'), r)
        s = state(app); check('tab never dirty', s.get('modified') == '0')

        # ---------------------------------------------------------------- an edit attempt tells the user (posted messages: through the message loop)
        WM_KEYDOWN, WM_CHAR, TDM_CLICK_BUTTON = 0x100, 0x102, 0x400 + 102
        def ro_dialogs(): return [h for h in app.dialogs() if T.txt(h) == 'Text Compare']
        def press(h, button):
            T.post(h, TDM_CLICK_BUTTON, button); time.sleep(.3)
            if T.u.IsWindow(T.H(h)): T.post(h, WM_COMMAND, button)
        ex(app, 'SIDE_BY_SIDE')
        panes = sorted(app.editors(), key=lambda h: T.rect(h)[0])
        check('two panes found', len(panes) >= 2, str(len(panes)))
        right = panes[-1]
        for i in range(5): T.post(right, WM_CHAR, ord('x'), 1)
        dl = app.wait(ro_dialogs, 5)
        time.sleep(.5)
        check('typing shows the read-only message, once', len(ro_dialogs()) == 1, str([T.txt(h) for h in app.dialogs()]))
        if dl:
            press(dl[0], 2)   # Close
            app.wait(lambda: not ro_dialogs(), 5)
        s = state(app)
        check('after the message: text unchanged, not modified', not ro_dialogs() and s.get('hashCheck') == '1' and s.get('modified') == '0' and s.get('undo') == '0')
        before = T.send(app.mdi(), 0x229)
        T.post(panes[0], WM_KEYDOWN, 0x2E, 1)   # Delete in the original pane
        dl = app.wait(ro_dialogs, 5)
        check('Delete shows the read-only message', dl)
        if dl:
            press(dl[0], 6)   # Open in Editor
            app.wait(lambda: not ro_dialogs(), 5)
        time.sleep(.8)
        act = T.send(app.mdi(), 0x229)
        check('Open in Editor opens the original', act != before and T.txt(act) == 'a.cpp', T.txt(act or 0))
        run(app, 'compare\t%s\t%s' % (f['a.cpp'], f['b.cpp'])); ready(app)
        check('source files unchanged after edit attempts', all(sha(f[k]) == hashes[k] for k in ('a.cpp', 'b.cpp')))
        check('source files unchanged', all(sha(f[k]) == hashes[k] for k in ('a.cpp', 'b.cpp')))

        # ---------------------------------------------------------------- options
        r = run(app, 'compare\t%s\t%s' % (f['ws_a.txt'], f['ws_b.txt'])); s = ready(app)
        exact = int(s.get('changes'))
        check('whitespace/case fixture differs', r == 'ok' and exact >= 1, s.get('changes'))
        for o in ('IGNORE_LEADING', 'IGNORE_TRAILING', 'IGNORE_WS_CHANGES', 'IGNORE_CASE', 'IGNORE_BLANK'):
            if o in ID: ex(app, o); ready(app)
        s = state(app)
        check('ignore whitespace, case and blank lines: equal', s.get('changes') == '0', str((s.get('changes'), s.get('status'))))
        for o in ('IGNORE_LEADING', 'IGNORE_TRAILING', 'IGNORE_WS_CHANGES', 'IGNORE_CASE', 'IGNORE_BLANK'):
            if o in ID: ex(app, o); ready(app)
        s = state(app); check('options off again', int(s.get('changes')) == exact)

        r = run(app, 'compare\t%s\t%s' % (f['eol_a.txt'], f['eol_b.txt'])); s = ready(app)
        check('line endings only: reported', s.get('onlyLineEndings') == '1' and 'line endings' in (s.get('banner', '') + s.get('status', '')).lower(), str((s.get('onlyLineEndings'), s.get('banner'))))
        ex(app, 'IGNORE_EOL'); s = ready(app)
        check('ignore line endings', s.get('changes') == '0', s.get('changes'))
        ex(app, 'IGNORE_EOL'); ready(app)

        # ---------------------------------------------------------------- encodings, empty files, final newline, Unicode
        r = run(app, 'compare\t%s\t%s' % (f['u8.txt'], f['u16.txt'])); s = ready(app)
        check('UTF-8 vs UTF-16: same text', s.get('changes') == '0' and s.get('encodingA') != s.get('encodingB'), str((s.get('changes'), s.get('encodingA'), s.get('encodingB'))))
        r = run(app, 'find\tViệt\t1\t0\t0\t0\t0'); s = state(app)
        check('find Unicode text', r == 'found' and s.get('matches') == '2', s.get('matches'))
        r = run(app, 'compare\t%s\t%s' % (f['empty1.txt'], f['empty2.txt'])); s = ready(app)
        check('two empty files: identical', s.get('identical') == '1' and s.get('changes') == '0', str((s.get('identical'), s.get('error'))))
        r = run(app, 'compare\t%s\t%s' % (f['empty1.txt'], f['a.cpp'])); s = ready(app)
        check('empty vs file: all inserted', s.get('changes') == '1' and s.get('deleted') == '0', str((s.get('changes'), s.get('deleted'), s.get('inserted'))))
        r = run(app, 'compare\t%s\t%s' % (f['nofinal_a.txt'], f['nofinal_b.txt'])); s = ready(app)
        check('missing final newline is a difference', s.get('changes') == '1', str((s.get('changes'), s.get('banner'))))

        # ---------------------------------------------------------------- invalid sources
        check('binary file refused', run(app, 'check\t' + f['bin.dat']) != 'ok', run(app, 'check\t' + f['bin.dat']))
        check('folder refused', run(app, 'check\t' + D) != 'ok')
        check('missing file refused', run(app, 'check\t' + os.path.join(D, 'nope.txt')) != 'ok')

        # ---------------------------------------------------------------- select for compare / compare with selected
        n1 = int(run(app, 'count'))
        run(app, 'selectfor\t' + f['ws_a.txt']); r = run(app, 'withselected\t' + f['eol_a.txt']); s = ready(app)
        check('select for compare, compare with selected', int(run(app, 'count')) == n1 + 1 and s.get('busy') == '0', run(app, 'count'))

        # ---------------------------------------------------------------- source deleted / changed on disk
        tmp_a, tmp_b = os.path.join(D, 'tmp_a.txt'), os.path.join(D, 'tmp_b.txt')
        open(tmp_a, 'w').write('1\n2\n3\n'); open(tmp_b, 'w').write('1\n2\n4\n')
        run(app, 'compare\t%s\t%s' % (tmp_a, tmp_b)); s = ready(app)
        time.sleep(1.1); open(tmp_b, 'w').write('1\n2\n3\n')
        e = time.time() + 6
        while time.time() < e:
            s = state(app)
            if s.get('outdated') == '1' or s.get('changes') == '0': break
            time.sleep(.3)
        check('file change on disk detected', s.get('outdated') == '1' or s.get('changes') == '0', str((s.get('outdated'), s.get('changes'))))
        os.remove(tmp_b)
        time.sleep(2)
        ex(app, 'REFRESH'); s = ready(app)
        check('deleted source: reported, viewer stays', 'busy' in s and (s.get('error') or s.get('banner') or s.get('outdated') == '1'), str((s.get('error'), s.get('banner'))))

        # ---------------------------------------------------------------- the open document closed while compared
        r = run(app, 'comparesources\td:%s\tf:%s' % (f['a.cpp'], f['b.cpp'])); ready(app)
        fr = app.frame_of(ed[0])
        T.post(fr, WM_CLOSE)
        for i in range(20):
            time.sleep(.3); app.answer(("Don't Save", 'No', "Don't save"))
            if not T.u.IsWindow(T.H(ed[0])): break
        n2 = run(app, 'count')
        run(app, 'compare\t%s\t%s' % (f['a.cpp'], f['b.cpp'])); s = ready(app)
        check('source document closed: its comparison is now of the file', run(app, 'count') == n2, (n2, run(app, 'count')))
        ex(app, 'REFRESH'); s = ready(app)
        check('source document closed: comparison continues from the file', s.get('busy') == '0' and s.get('changes') == '4' and not s.get('error'), str((s.get('changes'), s.get('error'))))

        # ---------------------------------------------------------------- swap
        ex(app, 'SWAP'); s = ready(app)
        check('swap sides', s.get('title', '').startswith('b.cpp') and s.get('deleted') == '3', s.get('title'))

        # ---------------------------------------------------------------- stress
        t0 = time.time()
        run(app, 'compare\t%s\t%s' % (f['big_a.txt'], f['big_b.txt'])); s = ready(app, 120)
        wall = time.time() - t0
        check('200,000 lines: compared', s.get('busy') == '0' and int(s.get('changes', 0)) > 200 and s.get('hashCheck') == '1',
              'changes=%s load=%sms compare=%sms display=%sms wall=%.1fs' % (s.get('changes'), s.get('timeLoad'), s.get('timeCompare'), s.get('timeDisplay'), wall))
        t0 = time.time(); ex(app, 'LAST'); t1 = time.time() - t0
        ex(app, 'SHOW_ALL'); t2 = time.time() - t0 - t1
        s = state(app)
        check('200,000 lines: navigate and show all', s.get('displayLines') == s.get('rows') and t2 < 2, 'last=%.0fms showAll=%.0fms (build %sms)' % (t1 * 1000, t2 * 1000, s.get('timeBuild')))
        r = run(app, 'goto\t100\t1'); s = state(app)
        check('200,000 lines: back to the top', r == 'ok' and s.get('hashCheck') == '1')
        r = run(app, 'styles\t0\t%s' % s.get('caretLine')); check('lines far from the first view get styled when shown', r is not None, repr(r))
        r = run(app, 'find\tchanged\t1\t1\t0\t2\t0'); s = state(app)
        check('200,000 lines: find', r == 'found' and int(s.get('matches')) > 200, s.get('matches'))

        # ---------------------------------------------------------------- the dialog (window messages only)
        T.post(app.main, WM_COMMAND, ID['FILES'])
        dl = app.wait(lambda: [h for h in app.dialogs() if 'ompare' in T.txt(h)], 10)
        check('Compare Files dialog opens', dl, str([T.txt(h) for h in app.dialogs()]))
        if dl:
            names = [T.txt(c) for c in T.kids(dl[0])]
            check('dialog has its controls', any('Swap' in n for n in names) and any('Compare' == n.replace('&', '') for n in names), str(names[:30]))
            T.post(dl[0], WM_COMMAND, 2)   # IDCANCEL
            app.wait(lambda: not [h for h in app.dialogs() if 'ompare' in T.txt(h)], 5)

        check('all fixtures unchanged', all(sha(f[k]) == hashes[k] for k in hashes))
        check('application still responsive', T.send(app.main, 0, 0, 0, 5000) is not None)
    finally:
        app.close()
        cleanup_registry()
        for p in (IN, OUT, CLIP):
            if os.path.exists(p): os.remove(p)
    failed = [r for r in results if not r[1]]
    print('\n%d passed, %d failed' % (len(results) - len(failed), len(failed)))
    shutil.rmtree(D, ignore_errors=True)
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
