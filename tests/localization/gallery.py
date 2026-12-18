"""Pictures of the application in each language, for a person to look at (text that is cut off, wrong characters, English
left over).

  python tests/localization/gallery.py <folder> [language ...] [--live] [--only views|settings|dialogs|extra] [--left]
    --live   starts in English and changes the language while everything is open
    --left   lists the texts of windows that are the same as in English (a list to look through, not a verdict)
The pictures show the folder of the test files, which is below your user folder: look at them before you share them.
"""
import os
import re
import subprocess
import sys
import time

from ui import *  # noqa: F401,F403
import fixtures  # tests/release
import ui

ROOT = ui.ROOT
DIALOGS = '''ID_DOCUMENT_FILE_SUMMARY ID_OPTIONS_GOTOLINE ID_EXTENSION_CONFIGURATION ID_LANGUAGE_MODE_SELECT ID_SYNTAX_CONFIGURATION
ID_PATH_VINATEXT_BOOKMARK ID_PATH_VINATEXT_BOOKMARK_TABLE ID_FILE_OPEN_AS_ENCODING ID_EDIT_DELETE_LINE_CONTAIN ID_EDIT_REMOVE_FROM_X_Y_LINE
ID_EDIT_INSERT_X_AFTER_WORD_LINE ID_EDIT_INSERT_X_AT_POSITION_LINE ID_VIEW_INSERT_BETWEEN_LINE ID_EDIT_REMOVE_FROM_CHAR_X_Y_LINE
ID_PROMPT_LIBRARY ID_PROMPT_DESIGN_TEMPLATE ID_COMPARE_FILES ID_CURRENT_WINDOWS'''.split() + [57664]


def make_files(iso):
    d = iso.fixtures
    for sub, script in (('office', 'office'), ('archive', 'archive')):
        subprocess.run([sys.executable, os.path.join(ROOT, 'tests', script, 'make_fixtures.py'), os.path.join(d, sub)], check=True, capture_output=True)
    fixtures.png(os.path.join(d, 'picture.png')); fixtures.pdf(os.path.join(d, 'paper.pdf'))
    iso.file('notes.txt', 'Hello world\nsecond line\nthird line\n'); iso.file('other.txt', 'Hello world\nsecond row\nthird line\nfourth\n')
    iso.file('readme.md', '# Title\n\nSome *text* with a list:\n\n- one\n- two\n')
    iso.file('sound.wav', open(os.path.join(d, 'picture.png'), 'rb').read())
    find = lambda folder, names: next(os.path.join(d, folder, n) for n in names if os.path.exists(os.path.join(d, folder, n)))
    import glob
    first = lambda pattern: sorted(glob.glob(os.path.join(d, pattern), recursive=True), key=lambda p: ('basic' not in p and 'sample' not in p, p))[0]
    return dict(text=os.path.join(d, 'notes.txt'), image=os.path.join(d, 'picture.png'), pdf=os.path.join(d, 'paper.pdf'), markdown=os.path.join(d, 'readme.md'),
                word=first('office/**/*.docx'), excel=first('office/**/*.xlsx'), slides=first('office/**/*.pptx'), archive=first('archive/**/*.zip'))


class Gallery:
    def __init__(self, app, out, tag, english):
        self.app, self.out, self.tag, self.english, self.left = app, out, tag, english, set()
        os.makedirs(out, exist_ok=True)

    def look(self, h, where):
        for c in [h] + kids(h):
            k = cls(c)
            if not visible(c) or k in ('Edit', 'Scintilla', 'ListBox'): continue
            t = gettext(c) if k != '#32770' else txt(c)
            if t and re.search('[A-Za-z]{3}', t) and t in self.english: self.left.add('%s | %s | %s' % (where, k, t[:140].replace('\n', '\\n')))

    def snap(self, h, name):
        self.look(h, name); picture(h).save(os.path.join(self.out, name + '.png'))

    def dialog(self, command, name):
        app = self.app; before = app.dialogs(); app.post_cmd(command)
        h = wait(lambda: next((d for d in app.dialogs() if d not in before), None), 5)
        if not h: print(self.tag, 'no dialog:', name); return
        time.sleep(.5); self.snap(h, 'dialog_' + name); post(h, WM_COMMAND, 2)
        if not wait(lambda: not u.IsWindow(H(h)), 5): post(h, 0x10); wait(lambda: not u.IsWindow(H(h)), 5)

    def settings(self):
        s = Settings(self.app)
        for i in range(s.count()): s.category(i); time.sleep(.1); self.snap(s.h, 'settings_%02d' % i)
        s.close(False)

    def panes(self):
        for c in ('ID_PANE_FILE_EXPLORER', 'ID_PANE_SEARCH_AND_REPLACE_WINDOW', 'ID_PANE_TEXT_RESULT_WINDOW', 'ID_PANE_FILE_RESULT_WINDOW', 'ID_PANE_BOOKMARK_WINDOW', 'ID_PANE_OUTPUT_WINDOW'):
            self.app.post_cmd(R[c]); time.sleep(.6); self.snap(self.app.main, 'pane_' + c[8:].lower())


    def menu(self, window, name, t=5):
        post(window, 0x7B, window, -1)                                    # WM_CONTEXTMENU, as from the keyboard
        m = wait(lambda: [h for h in self.app.tops() if cls(h) == '#32768'], t)
        if not m: return False
        time.sleep(1); picture(m[0]).save(os.path.join(self.out, name + '.png')); post(m[0], 0x100, 0x1B, 1)
        wait(lambda: not [h for h in self.app.tops() if cls(h) == '#32768'], 5); return True

    def extra(self, iso, files):
        app = self.app
        self.menu(app.editor(), 'menu_editor')
        app.post_cmd(R['ID_PANE_FILE_EXPLORER']); tree = wait(lambda: next((c for c in kids(app.main) if cls(c) == 'SysTreeView32' and visible(c)), None), 5)
        if tree: self.menu(tree, 'menu_explorer')
        for key, name in (('image', 'picture.png'), ('archive', os.path.basename(files['archive'])), ('excel', os.path.basename(files['excel']))):
            app.open_files([files[key]]); app.activate(name); time.sleep(1.5)
            f = app.active_frame(); views = [c for c in kids(f) if visible(c)]
            for v in sorted(views, key=lambda c: ('SysListView32' not in cls(c), 'Scroll' in cls(c))):
                if self.menu(v, 'menu_' + key, .7): break
        # a comparison
        before = app.dialogs(); app.post_cmd(R['ID_COMPARE_FILES']); h = wait(lambda: next((d for d in app.dialogs() if d not in before), None), 8)
        for i, p in ((R['IDC_COMPARE_ORIGINAL'], files['text']), (R['IDC_COMPARE_MODIFIED'], os.path.join(iso.fixtures, 'other.txt'))): vt.settext(u.GetDlgItem(H(h), i), p)
        post(h, WM_COMMAND, 1); time.sleep(2); self.snap(app.main, 'compare')
        self.menu([c for c in kids(app.active_frame()) if cls(c) == 'Scintilla' and visible(c)][0], 'menu_compare')
        app.post_cmd(R['ID_OPEN_NEW_CMD_TAB']); time.sleep(3); self.snap(app.main, 'terminal')
        app.activate('notes.txt'); app.post_cmd(R['ID_QUICK_SEARCH']); time.sleep(.6); self.snap(app.main, 'quick_search')
        for d in app.dialogs(): self.snap(d, 'quick_search_window'); post(d, WM_COMMAND, 2)
        # questions: an unsaved document, a file that is gone
        app.append_text(b'changed'); before = app.dialogs(); app.post_cmd(57602)
        h = wait(lambda: next((d for d in app.dialogs() if d not in before), None), 5)
        if h: time.sleep(.4); self.snap(h, 'question_save'); post(h, vt.TDM_CLICK_BUTTON, 2); wait(lambda: not u.IsWindow(H(h)), 5)

    def reporter(self, iso):
        """the windows of the crash reporter: the list, and the report of a crash that this test causes"""
        exe = os.path.join(os.path.dirname(vt.EXE), 'VinaTextCrashReporter.exe'); env = dict(os.environ, VINATEXT_CRASH_TEST='access-violation')
        iso.set_settings(CrashShowWarning=1, DisplayLanguage=self.tag); pids = set()
        p = subprocess.Popen([vt.EXE, os.path.join(iso.fixtures, 'notes.txt')], env=env); p.wait(60)
        def windows():
            out = []
            def f(h, l):
                pid = C.c_ulong(); u.GetWindowThreadProcessId(H(h), C.byref(pid))
                if cls(h) == '#32770' and visible(h) and pid.value in pids: out.append(h)
                return True
            u.EnumWindows(C.WINFUNCTYPE(C.c_bool, H, C.c_void_p)(f), None); return out
        import ctypes as C
        def reporters():
            r = subprocess.run(['powershell', '-NoProfile', '-Command', "(Get-CimInstance Win32_Process -Filter \"Name='VinaTextCrashReporter.exe'\").ProcessId"], capture_output=True, text=True).stdout
            pids.update(int(x) for x in r.split()); return windows()
        h = wait(reporters, 20, .5)
        if h: time.sleep(1.5); self.look(h[0], 'crash'); picture(h[0]).save(os.path.join(self.out, 'crash.png')); post(h[0], WM_COMMAND, 2); wait(lambda: not windows(), 10)
        else: print(self.tag, 'no crash window')
        pids.clear(); m = subprocess.Popen([exe, '--manage', '--db', iso.reports]); pids.add(m.pid); h = wait(windows, 10)
        if h: time.sleep(.5); self.look(h[0], 'crash_list'); picture(h[0]).save(os.path.join(self.out, 'crash_list.png')); post(h[0], WM_COMMAND, 2); m.wait(10)
        import shutil; shutil.rmtree(iso.reports, ignore_errors=True)    # a crash on purpose: nothing to keep


def run(out, tag, live, only):
    from_start = {} if live or tag == 'en-US' else {'DisplayLanguage': tag}
    english = set(pack('en-US').values()) if tag != 'en-US' else set()
    with vt.Isolation(settings=from_start) as iso:
        files = make_files(iso)
        app = vt.App([files['text']]); wait(lambda: app.editor(), 15)
        G = Gallery(app, os.path.join(out, tag), tag, english)
        names = [k for k in files if k != 'text']
        if only in (None, 'views'):
            for i, k in enumerate(names):
                app.open_files([files[k]]); app.wait_tabs(i + 2); time.sleep(1.5)
                if not live: G.snap(app.main, 'view_' + k)
            app.post_cmd(R['ID_PROMPT_NEW']); time.sleep(2)
            if not live: G.snap(app.main, 'view_prompt')
            if live:
                assert switch(app, tag)
                for k in names: app.activate(os.path.basename(files[k])); time.sleep(.6); G.snap(app.main, 'live_' + k)
                frame = next((f for f in app.frames() if txt(f).lower().startswith(('untitled', 'new prompt', 'prompt'))), None)
                if frame: send(app.mdi(), 0x222, frame); time.sleep(.8); G.snap(app.main, 'live_prompt')
            app.activate('notes.txt'); G.panes()
        elif live: assert switch(app, tag)
        app.activate('notes.txt'); time.sleep(.3)
        if only in (None, 'settings'): G.settings()
        if only in (None, 'dialogs'):
            for c in DIALOGS: G.dialog(R[c] if isinstance(c, str) else c, c[3:].lower() if isinstance(c, str) else 'about')
        if only == 'extra': G.extra(iso, files)
        app.post_cmd(57665); t = time.time()
        while app.alive() and time.time() - t < 25:
            for h in app.dialogs(): post(h, vt.TDM_CLICK_BUTTON, vt.IDNO)
            time.sleep(.3)
        if only == 'extra': G.reporter(iso)
        print(tag, 'exit', app.p.poll(), 'same as English:', len(G.left))
        return G.left


def main():
    a = [x for x in sys.argv[1:] if not x.startswith('--')]; only = None
    if '--only' in sys.argv: only = sys.argv[sys.argv.index('--only') + 1]; a.remove(only)
    for tag in a[1:] or ui.TAGS:
        left = run(a[0], tag, '--live' in sys.argv, only)
        if '--left' in sys.argv: print('\n'.join(sorted(left)))


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8'); main()
