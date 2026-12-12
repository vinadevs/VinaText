"""integration_test.py: VinaText's parts working together (Release build, isolated, see vt.py).

  1. file watcher + document + editor: a file changed by another program is reloaded when it has no unsaved edits;
     with unsaved edits VinaText asks first and "Keep Changes" keeps them; a deleted file is reported and "Close" closes
     its tab; nothing is written to the files by VinaText
  2. session: with "keep the previous state" on, a document with unsaved edits comes back at the next start (with the
     edit, the file unchanged); documents without unsaved edits do not (README: unsaved documents are kept)
  3. single instance: a second VinaText hands its file to the first over the pipe and exits
The search engine, Text Compare and crash reporting are integration-tested by their own suites (run_all.py runs them).

usage: python tests/release/integration_test.py
"""
import os, sys, time, subprocess
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt


def question(app, t=10):
    found = vt.wait(lambda: app.dialogs(), t)
    return found[0] if found else None


def main():
    s = vt.Suite('integration', 'Integration testing')
    with vt.Isolation() as iso:
        iso.set_settings(DisplayMessageBoxForFileChange=0)
        clean = iso.file('clean.txt', 'one\n')
        edited = iso.file('edited.txt', 'two\n')
        gone = iso.file('gone.txt', 'three\n')
        app = vt.App([clean, edited, gone])
        try:
            s.check('three files open', app.wait_tabs(3), app.titles())
            # 1a clean document reloads
            app.activate('clean.txt'); vt.wait(lambda: app.editor(), 5)
            time.sleep(1.2)
            open(clean, 'w', newline='\n').write('one\nchanged outside\n')
            app.activate('edited.txt'); time.sleep(.5); app.activate('clean.txt')     # checked when the tab is activated
            ok = vt.wait(lambda: app.get_text() == b'one\nchanged outside\n', 15)
            s.check('file changed outside (no unsaved edits) is reloaded', ok, app.get_text()[:40])
            s.check('reloaded document is not marked changed', not app.active_frame() or '*' not in vt.txt(app.active_frame()))
            # 1b unsaved edits are not replaced without asking
            app.activate('edited.txt'); vt.wait(lambda: app.editor(), 5)
            app.append_text(b'my edit\n')
            time.sleep(1.2)
            open(edited, 'w', newline='\n').write('two\nchanged outside\n')
            app.activate('clean.txt'); time.sleep(.5); app.activate('edited.txt')
            q = question(app)
            s.check('file changed outside with unsaved edits: VinaText asks', q is not None)
            if q: vt.post(q, vt.TDM_CLICK_BUTTON, vt.IDNO)        # Keep Changes
            time.sleep(1)
            app.activate('edited.txt')
            s.check('"Keep Changes" keeps the unsaved edit', vt.wait(lambda: app.get_text() == b'two\nmy edit\n', 5), app.get_text()[:40])
            s.check('the file on disk is the other program\'s', open(edited, 'rb').read() == b'two\nchanged outside\n')
            # 1c deleted file
            os.remove(gone)
            app.activate('clean.txt'); time.sleep(.5); app.activate('gone.txt')
            q = question(app)
            s.check('deleted file: VinaText asks', q is not None)
            if q: vt.post(q, vt.TDM_CLICK_BUTTON, vt.IDNO)        # Close
            s.check('"Close" closes the tab of the deleted file', vt.wait(lambda: 'gone.txt' not in [t.rstrip('*') for t in app.titles()], 10), app.titles())
            s.check('the deleted file is not created again', not os.path.exists(gone))
            # 3 single instance
            other = iso.file('other.md', '# other\n')
            p2 = subprocess.Popen([vt.EXE, other], cwd=vt.B)
            try: code2 = p2.wait(30)
            except subprocess.TimeoutExpired: p2.kill(); code2 = None
            s.check('second VinaText exits after handing over its file', code2 == 0, code2)
            s.check('the file opens in the first VinaText', vt.wait(lambda: app.activate('other.md'), 15), app.titles())
            s.check('responsive', app.responsive())
        finally:
            code = app.close()
        s.check('closes normally', code == 0, code)

        # 2 session restore
        iso.reset_session(); iso.set_settings(KeepPreviousEditorState=1)
        a = iso.file('a.txt', 'alpha\n'); b = iso.file('b.txt', 'beta\n'); c = iso.file('c.txt', 'gamma\n')
        app = vt.App([a, b])
        try:
            app.wait_tabs(2)
            app.activate('b.txt'); vt.wait(lambda: app.editor(), 5)
            app.append_text(b'unsaved\n'); time.sleep(.5)
            vt.post(app.main, vt.WM_CLOSE)
            closed = vt.wait(lambda: not app.alive(), 20)
            asked = bool(app.dialogs()) if app.alive() else False
            s.check('with the previous state kept, closing does not ask', closed and not asked, (closed, asked))
        finally:
            code = app.close()
        s.check('closes normally (session kept)', code == 0, code)
        app = vt.App([c])
        try:
            ok = vt.wait(lambda: {'b.txt', 'c.txt'} <= {t.rstrip('*').strip() for t in app.titles()}, 30)
            s.check('next start brings back the unsaved document and opens the new file', ok, app.titles())
            s.check('the document without unsaved edits is not reopened', 'a.txt' not in [t.rstrip('*') for t in app.titles()], app.titles())
            if ok:
                app.activate('b.txt'); vt.wait(lambda: app.editor(), 5)
                s.check('the unsaved edit comes back', vt.wait(lambda: app.get_text() == b'beta\nunsaved\n', 10), app.get_text()[:40])
                s.check('b.txt on disk was not changed', open(b, 'rb').read() == b'beta\n')
        finally:
            code = app.close()
            iso.set_settings(KeepPreviousEditorState=0); iso.reset_session()
        s.check('closes normally (restored session)', code == 0, code)
        s.check('no crash report', not iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
