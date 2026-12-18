"""app_test.py: AI Prompt Studio in a running Release VinaText.

Library, every field type, undo, context (files, lines, documents, sensitive data, missing files), the three formats,
export, open in editor, save and open, damaged files, changes on the disk, the template designer, several tabs, themes,
session, large input, leaks, privacy of the logs, and that nothing connects to a network. Uses the release harness
(tests/release/vt.py): isolated application data, window messages to VinaText's own windows only, no simulated input, no
clipboard ("Copy" is in the manual checklist). Refuses to start while another VinaText runs.

usage: python tests/promptstudio/app_test.py [--all] [--shots DIR]
  --all     opens a prompt with every one of the 240 templates (otherwise two of each category)
  --shots   pictures of VinaText's windows, for a person to look at
"""
import ctypes as C
import glob
import importlib.util
import json
import os
import stat
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'release'))
import vt  # noqa: E402
from vt import u, k, g, H, W, R, send, post, kids, cls, txt, wait, settext, gettext  # noqa: E402

Q = u.RegisterWindowMessageW('VinaText.Test.Prompt')
QL = u.RegisterWindowMessageW('VinaText.Test.PromptLibrary')
QD = u.RegisterWindowMessageW('VinaText.Test.PromptDesigner')
WM_COMMAND, WM_CLOSE, EM_SETSEL, EM_REPLACESEL, BM_CLICK, TDM_CLICK_BUTTON = 0x111, 0x10, 0xB1, 0xC2, 0xF5, 0x400 + 102
CB_SETCURSEL, CB_GETCOUNT, CBN_SELCHANGE = 0x14E, 0x146, 1
IDOK, IDCANCEL, IDYES, IDNO = 1, 2, 6, 7
ID_FILE_CLOSE, ID_FILE_SAVE, ID_FILE_SAVE_AS, ID_EDIT_UNDO, ID_EDIT_REDO = 0xE102, 0xE103, 0xE104, 0xE12B, 0xE12C
PACKAGES = os.path.join(vt.B, 'Packages', 'prompt-templates')
SECRET = 'AKIA' + 'Q7Z2M4N8P1R5T9V3'                 # the form of a cloud key; it belongs to nobody
PRIVATE = 'zebra-quartz-7731'                        # written into a prompt: must not be in a log
SHOTS = sys.argv[sys.argv.index('--shots') + 1] if '--shots' in sys.argv else None
k.GlobalAddAtomW.restype = W.ATOM


def fnv64(data):
    h = 14695981039346656037
    for c in data: h = ((h ^ c) * 1099511628211) & 0xFFFFFFFFFFFFFFFF
    return h & 0x7FFFFFFFFFFFFFFF


def value_hash(v):
    """of a field's value as the program writes it (picojson escapes the slash)"""
    return fnv64(json.dumps(v, ensure_ascii=False, separators=(',', ':')).replace('/', '\\/').encode('utf-8'))


def atom_query(h, msg, w, s):
    a = k.GlobalAddAtomW(s)
    try: return send(h, msg, w, a)
    finally: k.GlobalDeleteAtom(a)


def type_text(h, s, replace=False):
    b = C.create_unicode_buffer(s)
    if replace: send(h, EM_SETSEL, 0, -1)
    send(h, EM_REPLACESEL, 1, C.cast(b, C.c_void_p).value)


def shot(h, name):
    if not SHOTS: return
    from PIL import Image
    for d, f in ((u, 'GetDC'), (g, 'CreateCompatibleDC'), (g, 'CreateCompatibleBitmap'), (g, 'SelectObject')): getattr(d, f).restype = H
    r = W.RECT(); u.GetWindowRect(H(h), C.byref(r)); w, n = r.right - r.left, r.bottom - r.top
    dc = u.GetDC(None); m = g.CreateCompatibleDC(H(dc)); b = g.CreateCompatibleBitmap(H(dc), w, n); g.SelectObject(H(m), H(b))
    u.PrintWindow(H(h), H(m), 2)
    info, data = C.create_string_buffer(struct.pack('<IiiHHIIiiII', 40, w, -n, 1, 32, 0, 0, 0, 0, 0, 0)), C.create_string_buffer(w * n * 4)
    g.GetDIBits(H(m), H(b), 0, n, data, info, 0)
    os.makedirs(SHOTS, exist_ok=True)
    Image.frombuffer('RGB', (w, n), data, 'raw', 'BGRX', 0, 1).save(os.path.join(SHOTS, name + '.png'))
    g.DeleteObject(H(b)); g.DeleteDC(H(m)); u.ReleaseDC(None, H(dc))


class Tab:
    """the prompt of the active tab"""
    def __init__(self, app, t=15):
        self.app = app
        self.view = wait(self.find, t)

    def find(self):
        self.frame = self.app.active_frame()
        for c in kids(self.frame) if self.frame else []:
            if send(c, Q, 0, 0, 5000) == 0xA2C430: return c

    def q(self, w, l=0):
        r = send(self.view, Q, w, l, 60000)
        assert r is not None, 'VinaText stopped responding (query %d)' % w
        return r

    def ready(self, t=60): time.sleep(.05); return bool(wait(lambda: not self.q(1) & 1, t, .05))
    def modified(self): return bool(self.q(1) & 2)
    def sections(self): return self.q(2)
    def context(self): return self.q(3)
    def errors(self): return self.q(7, 0)
    def warnings(self): return self.q(7, 1)
    def size(self): return self.q(5)
    def output(self): return self.q(6)
    def run(self, name): r = self.q(9, R['ID_PROMPT_' + name]); time.sleep(.25); return r
    def row(self, i): r = self.q(11, i); return r
    def control(self, field): return atom_query(self.view, Q, 12, field)
    def value(self, field): return atom_query(self.view, Q, 20, field)
    def add_file(self, path): return atom_query(self.view, Q, 13, path)
    def type(self, field, s, replace=True): type_text(self.control(field), s, replace); return self.ready()


def sample(**more):
    """a prompt with every type of field"""
    f = lambda id, type, **x: dict(id=id, label=id.title(), type=type, **x)
    two = [{'value': 'a', 'label': 'Alpha'}, {'value': 'b', 'label': 'Beta'}]
    doc = {'format': 'vinatext-prompt', 'formatVersion': 1, 'title': 'Every field', 'variables': [{'name': 'who', 'value': 'the reader'}], 'context': [],
           'options': {'format': 'markdown', 'selfContained': True, 'contextNotice': True, 'redactSensitiveData': False, 'maxTokens': 100000, 'maxKB': 1024},
           'sections': [
               {'id': 'fields', 'title': 'Fields', 'body': 'Write for {{who}} about {{topic}}.', 'fields': [
                   f('topic', 'text', required=True), f('notes', 'multiline'), f('count', 'number', min=1, max=10), f('pick', 'dropdown', options=two),
                   f('many', 'multiselect', options=two), f('flag', 'checkbox'), f('one', 'radio', options=two), f('level', 'slider', min=0, max=10, step=1),
                   f('day', 'date'), f('source', 'file'), f('place', 'folder'), f('code', 'code', language='python'), f('items', 'list'),
                   f('grid', 'table', columns=['Name', 'Value']),
                   f('more', 'group', collapsed=False, fields=[f('inner', 'text', visibleIf=[{'field': 'flag', 'op': 'equals', 'value': 'true'}])])]},
               {'id': 'task', 'title': 'Task', 'custom': True, 'body': 'Do it.'}]}
    doc.update(more)
    return json.dumps(doc, ensure_ascii=False, indent=2)


def main():
    s = vt.Suite('prompt_studio', 'prompt')
    with vt.Isolation(settings=dict(ThemeMode=0, PromptConfirmProblems=0)) as iso:
        j = lambda n: os.path.join(iso.fixtures, n)
        app = vt.App([iso.file('plain.txt', 'an ordinary file\n')])
        u.SetWindowPos(H(app.main), None, 20, 20, 1500, 950, 4)

        def dialog(title=None, t=15):
            d = wait(lambda: [x for x in app.dialogs() if title is None or title in txt(x)], t)
            return d[0] if d else None

        def gone(h, t=10): return bool(wait(lambda: not u.IsWindow(H(h)), t))

        def message(button, t=8, title=None):
            """a message of VinaText (a task dialog) is answered; its title is returned"""
            d = dialog(title, t=t)
            if not d: return None
            title = txt(d)
            time.sleep(.3)
            post(d, TDM_CLICK_BUTTON, button)
            gone(d)
            return title

        def open_tab(path):
            app.open_files([path])
            name = os.path.basename(path)
            wait(lambda: txt(app.active_frame()).startswith(name) or app.dialogs(), 20)
            tab = Tab(app)
            if tab.view: tab.ready()
            return tab

        def close_tab(button=IDNO):
            n = len(app.titles())
            post(app.main, WM_COMMAND, ID_FILE_CLOSE)
            for _ in range(100):
                if len(app.titles()) < n: return True
                for d in app.dialogs(): post(d, TDM_CLICK_BUTTON, button)
                time.sleep(.1)
            return False

        def library():
            app.post_cmd(R['ID_PROMPT_LIBRARY'])
            d = dialog('Template Library')
            wait(lambda: (send(d, QL, 1) or 0) > 4, 10)
            return d

        def file_dialog(title, path):
            """the system's dialog: the name is written into its box, then Save"""
            d = dialog(title)
            if not d: return False
            time.sleep(.8)
            box = [c for c in kids(d) if cls(c) == 'Edit' and vt.visible(c)]
            if not box: return False
            settext(box[0], path)
            time.sleep(.2)
            post(d, WM_COMMAND, IDOK)
            return gone(d)

        # ---------------------------------------------------------------- the library
        files = sorted(glob.glob(os.path.join(PACKAGES, '*', '*.vtemplate')))
        s.check('package: 24 categories, 240 templates', len(files) == 240 and len(os.listdir(PACKAGES)) == 24, (len(files), len(os.listdir(PACKAGES))))
        t0 = time.time()
        d = library()
        s.check('library opens', d is not None)
        s.metric('library opens in', round(time.time() - t0, 2), 's')
        s.check('library: 240 templates, 4 groups and 24 categories', (send(d, QL, 0), send(d, QL, 1)) == (240, 28), (send(d, QL, 0), send(d, QL, 1)))
        s.check('library: 10 templates in every category', all(send(d, QL, 3, i) == 10 for i in range(4, 28)))
        s.check('library: no favorites, recent or own templates at first', [send(d, QL, 3, i) for i in (1, 2, 3)] == [0, 0, 0])
        send(d, QL, 3, 0)
        search = u.GetDlgItem(H(d), R['IDC_PROMPT_LIB_SEARCH'])
        settext(search, 'code review')
        found = send(d, QL, 0)
        s.check('library: search', 0 < found < 60, found)
        settext(search, 'no such words here')
        s.check('library: nothing found, nothing to use', send(d, QL, 0) == 0 and not u.IsWindowEnabled(H(u.GetDlgItem(H(d), IDOK))))
        settext(search, '')
        tags = send(d, QL, 6, 1)
        s.check('library: tags filter', tags > 100 and 0 < send(d, QL, 0) < 100, (tags, send(d, QL, 0)))
        send(d, QL, 6, 0)
        send(d, QL, 4, 0); time.sleep(.2)
        s.check('library: preview', send(d, QL, 2) > 500, send(d, QL, 2))
        post(d, WM_COMMAND, R['IDC_PROMPT_LIB_FAVORITE']); time.sleep(.5)
        s.check('library: favorite', send(d, QL, 3, 1) == 1)
        send(d, QL, 3, 0)
        shot(d, 'library')
        post(d, WM_COMMAND, IDCANCEL)
        s.check('library closes', gone(d))

        # ---------------------------------------------------------------- templates -> tabs
        every = '--all' in sys.argv
        bad, n = [], 0
        for c in range(24):
            for i in range(10 if every else 2):
                d = library()
                send(d, QL, 3, c + 4); send(d, QL, 4, i)
                post(d, WM_COMMAND, IDOK); gone(d)
                tab = Tab(app)
                if not tab.view or not tab.ready() or tab.sections() < 3 or tab.q(4) < 1 or tab.size() < 300 or tab.modified():
                    bad.append((c, i, tab.view and (tab.sections(), tab.q(4), tab.size(), tab.q(1))))
                n += 1
                close_tab()
        s.check('%d templates: a tab with a form and a prompt, not changed' % n, not bad, bad[:5])
        d = library()
        s.check('library: recently used', send(d, QL, 3, 2) == 20, send(d, QL, 3, 2))
        post(d, WM_COMMAND, IDCANCEL); gone(d)

        # ---------------------------------------------------------------- every type of field
        p = iso.file('every.vprompt', sample())
        before = open(p, 'rb').read()
        tab = open_tab(p)
        s.check('a .vprompt file opens in a prompt tab', tab.view and tab.sections() == 2, app.titles())
        tab.row(1)
        s.check('a field of a hidden condition is not shown', tab.q(4) == 16, tab.q(4))
        s.check('opened: not changed, required field is missing', not tab.modified() and tab.errors() == 1, (tab.modified(), tab.errors()))
        text = 'Tiếng Việt, 日本語, Русский, العربية, \U0001F600 ' + PRIVATE
        tab.type('topic', text)
        s.check('text (Unicode)', tab.value('topic') == value_hash(text) and tab.errors() == 0, (tab.errors(),))
        tab.type('notes', 'one\r\ntwo\r\n  three')
        s.check('multiline text', tab.value('notes') == value_hash('one\ntwo\n  three'))
        tab.type('count', '12')
        s.check('number above its limit is an error', tab.errors() == 1)
        tab.type('count', '7')
        s.check('number', tab.value('count') == value_hash(7) and tab.errors() == 0)
        combo = tab.control('pick')
        send(combo, CB_SETCURSEL, 2)
        send(u.GetParent(H(combo)), WM_COMMAND, u.GetDlgCtrlID(H(combo)) | CBN_SELCHANGE << 16, combo)
        s.check('dropdown', tab.value('pick') == value_hash('b'))
        send(tab.control('many'), BM_CLICK); send(tab.control('one'), BM_CLICK)
        s.check('multiple selection, radio button', tab.value('many') == value_hash(['a']) and tab.value('one') == value_hash('a'))
        fields = tab.q(4)
        send(tab.control('flag'), BM_CLICK); tab.ready()
        s.check('checkbox shows the conditional field', tab.value('flag') == value_hash(True) and tab.q(4) == fields + 1, tab.q(4))
        tab.type('inner', 'inside')
        tab.type('code', 'print("{{who}}")')
        s.check('code', tab.value('code') == value_hash('print("{{who}}")'))
        tab.type('day', '2026-12-31') if cls(tab.control('day')) == 'Edit' else None
        for field in ('items', 'grid'):
            s.check('%s has a grid' % field, tab.control(field) and atom_query(tab.view, Q, 22, field) >= 0)
        s.check('changed', tab.modified())
        steps = tab.q(15)
        hist = [tab.q(16)]
        for _ in range(steps - 1):
            app.post_cmd(ID_EDIT_UNDO); time.sleep(.06)
        tab.ready()
        s.check('undo to the beginning (%d steps): the file as it was' % (steps - 1), not tab.modified() and not tab.q(1) & 4, tab.q(1))
        for _ in range(steps - 1):
            app.post_cmd(ID_EDIT_REDO); time.sleep(.06)
        tab.ready()
        s.check('redo to the end', tab.q(16) == hist[0] and tab.modified())
        shot(app.main, 'fields')

        # ---------------------------------------------------------------- sections
        a = tab.q(16)
        tab.row(2); tab.run('DUPLICATE'); s.check('section duplicated', tab.sections() == 3)
        tab.run('REMOVE'); s.check('section removed', tab.sections() == 2 and tab.q(14) >= 0)
        tab.row(0); tab.run('ADD_SECTION')
        s.check('section added', tab.sections() == 3)
        post(app.main, WM_COMMAND, ID_EDIT_UNDO); time.sleep(.4)
        s.check('undo takes the selected new section away: no freeze', app.responsive(5000) and tab.sections() == 2 and tab.q(14) == 0)
        post(app.main, WM_COMMAND, ID_EDIT_REDO); time.sleep(.4); tab.ready()
        tab.row(0); tab.row(3)
        tab.type('#body', 'My own section for {{who}}.')
        size = tab.size()
        tab.q(18, 3); tab.ready()
        s.check('a section turned off is not in the prompt', tab.size() < size, (size, tab.size()))
        tab.q(18, 3 | 1 << 16); tab.ready()
        h = tab.output()
        tab.q(17, 3 | 1 << 16); tab.ready()
        s.check('drag and drop: another order, the same size', tab.output() != h and tab.size() == size, (size, tab.size()))
        tab.type('#body', 'An {{unknown_name}} here.')
        s.check('an unknown variable is reported', tab.errors() + tab.warnings() > 0, (tab.errors(), tab.warnings()))
        tab.type('#body', 'Known again.')

        # ---------------------------------------------------------------- save, open again
        saved = tab.q(16)
        app.post_cmd(ID_FILE_SAVE)
        s.check('save', wait(lambda: not tab.modified(), 10) is not None and open(p, 'rb').read() != before)
        doc = json.load(open(p, encoding='utf-8'))
        s.check('the file is readable JSON', doc['sections'][1]['values']['topic'] == text if 'values' in doc['sections'][1] else doc['sections'][0].get('values', {}).get('topic') == text,
                [x['id'] for x in doc['sections']])
        close_tab()
        tab = open_tab(p)
        s.check('opened again: the same prompt', tab.q(16) == saved and not tab.modified())
        tab.row(2); tab.ready()
        rc, one = W.RECT(), W.RECT(); u.GetWindowRect(H(tab.control('notes')), C.byref(rc)); u.GetWindowRect(H(tab.control('topic')), C.byref(one))
        s.check('a box is as high as its text, not as high as it can be', rc.bottom - rc.top < 8 * (one.bottom - one.top), (rc.bottom - rc.top, one.bottom - one.top))

        # ---------------------------------------------------------------- formats, export, editor
        out = {}
        for fmt, ext in (('MARKDOWN', 'md'), ('JSON', 'json'), ('TEXT', 'txt')):
            tab.run('FORMAT_' + fmt); tab.ready()
            h, size = tab.output(), tab.size()
            path = j('out.' + ext)
            tab.run('EXPORT')
            ok = file_dialog('Export Prompt', path)
            wait(lambda: os.path.exists(path) and os.path.getsize(path), 10)
            data = open(path, 'rb').read() if os.path.exists(path) else b''
            out[ext] = data.replace(b'\r\n', b'\n')
            s.check('export .%s: the preview, UTF-8 without BOM' % ext, ok and fnv64(out[ext]) == h and len(out[ext]) == size and not data.startswith(b'\xef\xbb\xbf'), (ok, len(out[ext]), size))
        s.check('every format has the text', all(PRIVATE.encode() in x and 'Tiếng'.encode() in x for x in out.values()))
        s.check('variables are resolved, code is not', b'Write for the reader about' in out['md'] and b'print("{{who}}")' in out['md'])
        s.check('the JSON is JSON', isinstance(json.loads(out['json'].decode('utf-8')), dict))
        tab.run('FORMAT_MARKDOWN'); tab.ready()
        h, n = tab.output(), len(app.titles())
        prompt_frame = tab.frame
        tab.run('OPEN_IN_EDITOR')
        wait(lambda: len(app.titles()) > n, 10); time.sleep(.5)
        got = app.get_text()
        got = (got if isinstance(got, bytes) else (got or '').encode('utf-8')).replace(b'\r\n', b'\n')
        s.check('open in editor: the same text', fnv64(got) == h, len(got))
        close_tab()
        wait(lambda: Tab(app, 1).view, 5)

        # ---------------------------------------------------------------- context
        tab = Tab(app)
        app.post_cmd(ID_FILE_SAVE); time.sleep(.5)
        ofx_spec = importlib.util.spec_from_file_location('office_fixtures', os.path.join(HERE, '..', 'office', 'make_fixtures.py'))
        ofx = importlib.util.module_from_spec(ofx_spec); ofx_spec.loader.exec_module(ofx)
        O = os.path.join(iso.work, 'office'); os.makedirs(O)
        ofx.make_word(O); ofx.make_excel(O); ofx.make_powerpoint(O)
        size = tab.size()
        src = iso.file('part.py', ''.join('line_%03d = %d\n' % (i, i) for i in range(1, 101)))
        tab.add_file(src); tab.ready()
        whole = tab.size()
        s.check('a source file is copied into the prompt', tab.context() == 1 and whole - size > os.path.getsize(src), whole - size)
        tab.type('#lines', '10-12, 20')
        s.check('only some lines', tab.size() < whole - 1000)
        tab.type('#lines', 'x-')
        s.check('wrong line numbers are reported', tab.errors() + tab.warnings() > 0)
        tab.type('#lines', '')
        before_change = tab.output()
        time.sleep(1.1)
        open(src, 'a').write('changed_on_disk = True\n')
        s.check('a changed file is read again by itself', wait(lambda: tab.q(1) & 1 == 0 and tab.output() != before_change, 15) is not None and tab.output() != before_change)
        for name in ('basic.docx', 'basic.xlsx', 'basic.pptx'):
            size = tab.size(); e = tab.errors()
            tab.add_file(os.path.join(O, name)); tab.ready()
            s.check('text of %s' % name, tab.errors() == e and tab.size() > size + 100, (tab.size() - size, tab.errors()))
        e = tab.errors()
        tab.add_file(iso.file('binary.bin', bytes(range(256)) * 40)); tab.ready()
        s.check('a binary file is refused with a reason', tab.errors() == e + 1)
        tab.run('REMOVE'); tab.ready()
        tab.add_file(src); tab.ready()
        w = tab.warnings()
        s.check('the same file twice is reported', w > 0, w)
        tab.run('REMOVE'); tab.ready()
        os.rename(src, src + '.moved')
        s.check('a missing file is an error', wait(lambda: tab.q(1) & 1 == 0 and tab.errors() == e + 1, 15) is not None and tab.errors() == e + 1, tab.errors())
        os.rename(src + '.moved', src)
        wait(lambda: tab.q(1) & 1 == 0 and tab.errors() == e, 15)
        w = tab.warnings()
        tab.add_file(iso.file('keys.env', 'aws_access_key_id = %s\npassword = "correct-horse-battery"\n' % SECRET)); tab.ready()
        s.check('sensitive data is reported', tab.warnings() > w, (w, tab.warnings()))
        rows = 1 + tab.sections()
        tab.row(rows)
        send(tab.control('#redact'), BM_CLICK); tab.ready()
        path = j('redacted.md')
        tab.run('EXPORT'); file_dialog('Export Prompt', path); wait(lambda: os.path.exists(path), 10)
        data = open(path, encoding='utf-8').read() if os.path.exists(path) else SECRET
        s.check('replaced in the prompt when asked, the file is not touched', SECRET not in data and 'REDACTED' in data and SECRET in open(j('keys.env')).read())
        s.check('the context is marked as data, with its source', 'part.py' in data and 'line_050 = 50' in data and 'instruction' in data.lower())
        shot(app.main, 'context')
        tab.row(0)
        tab.run('NEXT_ISSUE')
        s.check('next problem', tab.q(7, -1) > 0)

        # ---------------------------------------------------------------- questions before a prompt with problems
        app.post_cmd(ID_FILE_SAVE); time.sleep(.5)
        close_tab()
        p = iso.file('question.vprompt', sample(title='Question'))
        app.close()
        iso.set_settings(PromptConfirmProblems=1); iso.reset_session()
        app = vt.App([p])
        tab = Tab(app); tab.ready()
        s.check('started with a .vprompt file', tab.view is not None)
        tab.run('EXPORT')
        s.check('errors: asked before the export', message(IDNO) == 'Prompt Studio' and not app.dialogs())
        s.check('a prompt from a file connects to no network by itself', tab.q(25) == 0)

        # ---------------------------------------------------------------- damaged, newer and foreign files
        for name, content in (('damaged.vprompt', '{ "format": "vinatext-prompt", "formatVer'), ('newer.vprompt', sample(formatVersion=99)), ('other.vprompt', '{"a": 1}'), ('empty.vprompt', '')):
            n = len(app.titles())
            app.open_files([iso.file(name, content)])
            s.check('%s: refused with a message' % name, message(IDNO) == 'Open Prompt' and len(app.titles()) == n, app.titles())
        app.open_files([j('damaged.vprompt')])
        message(IDYES)
        s.check('a damaged file can be opened as text', wait(lambda: 'damaged.vprompt' in ' '.join(app.titles()), 10) and app.editor())
        close_tab()

        # ---------------------------------------------------------------- changes on the disk, read-only, reload
        tab = open_tab(p)
        time.sleep(1.1)
        open(p, 'w', encoding='utf-8').write(sample(title='Changed outside', sections=[{'id': 'only', 'title': 'Only', 'custom': True, 'body': 'x'}]))
        post(tab.view, 0x7)                                  # WM_SETFOCUS: what coming back to the tab does
        s.check('changed on the disk: loaded again', wait(lambda: tab.sections() == 1, 10) is not None and tab.sections() == 1, tab.sections())
        tab.row(1); tab.type('#body', 'mine')
        time.sleep(1.1)
        open(p, 'w', encoding='utf-8').write(sample(title='Again'))
        post(tab.view, 0x7)
        title = message(IDNO)
        s.check('changed on the disk and in the tab: asked, mine is kept', title is not None and tab.sections() == 1 and tab.modified(), title)
        app.post_cmd(ID_FILE_SAVE); time.sleep(1)
        while app.dialogs(): message(IDYES)
        wait(lambda: not tab.modified(), 10)
        os.chmod(p, stat.S_IREAD)
        tab.type('#body', 'mine 2')
        app.post_cmd(ID_FILE_SAVE)
        s.check('read-only file: save as is offered', message(IDNO) == 'Save Prompt' and tab.modified())
        os.chmod(p, stat.S_IWRITE)
        app.post_cmd(ID_FILE_SAVE_AS)
        s.check('save as', file_dialog('Save', j('second name.vprompt')) and wait(lambda: not tab.modified(), 10) is not None and os.path.exists(j('second name.vprompt')), app.titles())
        tab.type('#body', 'unsaved')
        n = len(app.titles())
        post(app.main, WM_COMMAND, ID_FILE_CLOSE)
        s.check('closing asks about unsaved changes', message(IDCANCEL) is not None and len(app.titles()) == n and tab.modified())

        # ---------------------------------------------------------------- several prompts
        app.post_cmd(R['ID_PROMPT_NEW']); a = Tab(app); time.sleep(.5); a = Tab(app); a.ready()
        ta = txt(a.frame)
        app.post_cmd(R['ID_PROMPT_NEW']); time.sleep(.8); b = Tab(app); b.ready()
        tb = txt(b.frame)
        s.check('two blank prompts have their own tabs and names', a.view != b.view and ta != tb and a.sections() == b.sections() == 4, (ta, tb))
        b.row(1); b.type('#body', 'only in b')
        s.check('a change in one is not in the other', b.modified() and not a.modified() and a.output() != b.output())
        app.post_cmd(R['ID_FILE_SAVE_ALL'])
        time.sleep(1)
        for d in app.dialogs(): post(d, WM_COMMAND, IDCANCEL)
        time.sleep(.5)

        # ---------------------------------------------------------------- selected text of an editor
        while any('source.txt' not in x for x in app.titles() if x) and close_tab(): pass
        app.open_files([iso.file('source.txt', 'alpha\nbeta\ngamma\n')]); wait(lambda: 'source.txt' in txt(app.active_frame()), 10); time.sleep(.5)
        send(app.editor(), 2160, 6, 10)                       # SCI_SETSEL: "beta"
        app.post_cmd(R['ID_PROMPT_ADD_SELECTION']); time.sleep(1)
        t = Tab(app); t.ready()
        s.check('selected text of an editor goes into a new prompt', t.view is not None and t.context() == 1 and not t.errors(), t.view and (t.context(), t.errors()))

        # ---------------------------------------------------------------- the designer
        app.post_cmd(R['ID_PROMPT_DESIGN_TEMPLATE'])
        d = dialog('New Template')
        s.check('designer opens', d is not None and send(d, QD, 0) == 5)
        ctl = lambda name: atom_query(d, QD, 1, name)
        type_text(ctl('name'), 'Field Parade', True)
        send(d, QD, 4, 1)
        for i in range(15):
            send(d, QD, 2, i)
            if not send(d, QD, 5): s.check('designer: a new field of type %d can be saved' % i, False)
        s.check('designer: a field of every type', send(d, QD, 0) == 20 and send(d, QD, 5) == 1, send(d, QD, 0))
        s.check('designer: preview has the fields', send(d, QD, 3) >= 15, send(d, QD, 3))
        send(d, QD, 4, 2)
        type_text(ctl('id'), 'subject line', True)
        s.check('designer: a name that cannot be used is not taken', gettext(ctl('id')) == 'subject line')
        type_text(ctl('id'), 'subject', True); type_text(ctl('label'), 'Subject', True)
        send(d, QD, 4, 1)
        type_text(ctl('body'), 'Write about {{subject}}.', True)
        send(d, QD, 4, 2); type_text(ctl('id'), 'theme', True)
        send(d, QD, 4, 1)
        s.check('designer: a new name of a field goes into the texts', gettext(ctl('body')) == 'Write about {{theme}}.', gettext(ctl('body')))
        shot(d, 'designer')
        send(u.GetDlgItem(H(d), R['IDC_PROMPT_DSN_SHOW_PROMPT']), BM_CLICK)
        prompt = gettext(u.GetDlgItem(H(d), R['IDC_PROMPT_DSN_OUTPUT']))
        s.check('designer: preview of the prompt', 'Field Parade' in prompt, prompt[:60])
        shot(d, 'designer-prompt')
        n = send(d, QD, 0); undo = send(d, QD, 6)
        post(d, WM_COMMAND, R['IDC_PROMPT_DSN_DELETE']); time.sleep(.3)
        less = send(d, QD, 0)
        post(d, WM_COMMAND, R['IDC_PROMPT_DSN_UNDO']); time.sleep(.3)
        s.check('designer: remove, undo', less < n and send(d, QD, 0) == n, (n, less, undo))
        post(d, WM_COMMAND, R['IDC_PROMPT_DSN_SAVE'])
        s.check('designer: saved', gone(d), [txt(x) for x in app.dialogs()])
        mine = glob.glob(os.path.join(vt.AD, 'prompt-templates', '*.vtemplate'))
        s.check('the template is a file of the user', len(mine) == 1 and json.load(open(mine[0], encoding='utf-8'))['name'] == 'Field Parade', mine)
        app.post_cmd(R['ID_PROMPT_DESIGN_TEMPLATE']); d = dialog('New Template')
        type_text(atom_query(d, QD, 1, 'name'), 'x', True)
        post(d, WM_COMMAND, IDCANCEL)
        s.check('designer: changes are not lost without a question', message(IDNO, title='Template Designer') == 'Template Designer' and u.IsWindow(H(d)), [txt(x) for x in app.dialogs()])
        post(d, WM_COMMAND, IDCANCEL); message(IDYES, title='Template Designer'); gone(d)
        # a template that somebody wrote badly, put into the folder
        open(os.path.join(vt.AD, 'prompt-templates', 'broken.vtemplate'), 'w').write('{ "format": "vinatext-prompt-template", "formatVersion": 1, "id": "x" }')
        d = library()
        s.check('library: the own template, the broken one is named and left out', send(d, QL, 3, 3) == 1 and 'broken' in gettext(u.GetDlgItem(H(d), R['IDC_PROMPT_LIB_STATUS'])), gettext(u.GetDlgItem(H(d), R['IDC_PROMPT_LIB_STATUS'])))
        post(d, WM_COMMAND, IDOK); gone(d); time.sleep(.5)
        tab = Tab(app); tab.ready()
        s.check('a prompt from the own template', tab.view and tab.q(4) >= 14, tab.view and tab.q(4))
        close_tab()

        # ---------------------------------------------------------------- nothing connects, nothing is started
        net = subprocess.run(['powershell', '-NoProfile', '-Command', '(Get-NetTCPConnection -OwningProcess %d -ErrorAction SilentlyContinue | Measure-Object).Count' % app.p.pid],
                             capture_output=True, text=True).stdout.strip()
        s.check('no network connection', net == '0', net)

        # ---------------------------------------------------------------- large input
        big = iso.file('big.log', '2026-12-16 12:00:00 request finished in 12 ms\n' * 400000)
        app.post_cmd(R['ID_PROMPT_NEW']); time.sleep(.8); tab = Tab(app); tab.ready()
        t0 = time.time()
        tab.add_file(big)
        slow = 0
        while tab.q(1) & 1 and time.time() - t0 < 120:
            a = time.time(); ok = app.responsive(20000); slow = max(slow, time.time() - a if ok else 99); time.sleep(.05)
        s.metric('18 MB of context composed in', round(time.time() - t0, 1), 's')
        s.metric('longest wait of the window meanwhile', round(slow, 2), 's')
        s.check('large context: all of it is in the prompt', tab.size() > os.path.getsize(big), (tab.size(), os.path.getsize(big)))
        s.check('large context: too large is a warning', tab.warnings() >= 1)
        s.check('large context: the window stays usable', slow < 2, slow)
        tab.row(1); t0 = time.time(); type_text(tab.control('#body'), 'typing', True); dt = time.time() - t0
        s.check('large context: typing is not slow', dt < .5, round(dt, 2))
        tab.ready(120)
        close_tab()

        # ---------------------------------------------------------------- resources
        def cycle():
            app.open_files([j('second name.vprompt')])
            wait(lambda: 'second name' in txt(app.active_frame()), 10)
            x = Tab(app); x.ready(); x.row(0); x.row(1); close_tab()
        while len(app.titles()) > 2 and close_tab(): pass
        for _ in range(10): cycle()
        time.sleep(2); m0 = app.metrics()
        for _ in range(40): cycle()
        time.sleep(2); m1 = app.metrics()
        s.metric('40 tabs: GDI objects', m1['gdi'] - m0['gdi']); s.metric('40 tabs: USER objects', m1['user'] - m0['user']); s.metric('40 tabs: memory', round(m1['private_mb'] - m0['private_mb'], 1), 'MB')
        s.check('40 tabs opened and closed: no leak', m1['gdi'] - m0['gdi'] < 40 and m1['user'] - m0['user'] < 40 and m1['private_mb'] - m0['private_mb'] < 40, (m0, m1))
        d = library(); post(d, WM_COMMAND, IDCANCEL); gone(d); time.sleep(1); m0 = app.metrics()
        for _ in range(10): d = library(); post(d, WM_COMMAND, IDCANCEL); gone(d)
        time.sleep(1); m1 = app.metrics()
        s.check('library 10 times: no leak', m1['gdi'] - m0['gdi'] < 12 and m1['user'] - m0['user'] < 12, (m0['gdi'], m1['gdi'], m0['user'], m1['user']))

        # ---------------------------------------------------------------- dark theme, session
        tab = open_tab(j('every.vprompt')); s.check('the prompt with context opens again', tab.view is not None and tab.context() >= 5)
        tab.ready()
        s.check('its files are found', tab.size() > 5000, tab.size())
        s.check('VinaText closed normally', app.close() == 0, app.exit_code)
        iso.set_settings(KeepPreviousEditorState=1, ThemeMode=1)
        iso.reset_session()
        app = vt.App([j('every.vprompt')])
        u.SetWindowPos(H(app.main), None, 20, 20, 1500, 950, 4)
        tab = Tab(app); tab.ready(); tab.row(1); time.sleep(.5)
        shot(app.main, 'dark')
        d = library(); shot(d, 'dark-library'); post(d, WM_COMMAND, IDCANCEL); gone(d)
        app.post_cmd(R['ID_PROMPT_DESIGN_TEMPLATE']); d = dialog('New Template'); time.sleep(.5); shot(d, 'dark-designer'); post(d, WM_COMMAND, IDCANCEL); gone(d)
        s.check('dark theme: closed normally', app.close() == 0)
        app = vt.App([])                                     # isolated data: only the tabs of this test can come back
        s.check('session: the prompt comes back', wait(lambda: 'every.vprompt' in ' '.join(app.titles()), 15), app.titles())
        s.check('session: as a prompt, not as text', app.activate('every.vprompt') is not False and (time.sleep(.5) or Tab(app).view is not None))
        s.check('closed normally', app.close() == 0)

        # ---------------------------------------------------------------- privacy
        logs = ''
        for base, ds, fs in os.walk(os.path.join(iso.work, 'logs')):
            for f in fs: logs += open(os.path.join(base, f), encoding='utf-8', errors='replace').read()
        s.check('log: Prompt Studio records', 'Prompt Studio' in logs)
        s.check('log: nothing of what was written or read', not any(x in logs for x in (PRIVATE, SECRET, 'correct-horse', 'line_050')))
        s.check('no crash report', not iso.crash_reports(), iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
