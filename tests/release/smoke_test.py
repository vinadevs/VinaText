"""smoke_test.py: the build is complete and VinaText starts, opens each main kind of file and closes cleanly.

Fast (about a minute): run it first, after every build. Release build, isolated (see vt.py).
usage: python tests/release/smoke_test.py
"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt, fixtures

REQUIRED = ['VinaText.exe', 'VinaTextCrashReporter.exe', 'crashpad_handler.exe', 'VinaTextEditor.dll', 'VinaTextLexer.dll',
            'VinaTextArchive.dll', 'pdfium.dll', 'Packages', 'license', os.path.join('license', 'THIRD-PARTY-NOTICES.md'), os.path.join('Packages', 'prompt-templates')]


def main():
    s = vt.Suite('smoke', 'Smoke testing')
    for name in REQUIRED:
        s.check('build has ' + name, os.path.exists(os.path.join(vt.B, name)))
    want = vt.app_version()
    v = vt.version_of(vt.EXE) or {}
    s.check('VinaText.exe ProductVersion is %s' % want, v.get('ProductVersion') == want, v.get('ProductVersion'))
    with vt.Isolation() as iso:
        f = fixtures.basic_set(iso)
        app = vt.App([f['txt']])
        try:
            s.check('main window appears', app.main is not None, '%.1f s' % app.t_window)
            s.check('title names the file', app.main and 'notes.txt' in vt.txt(app.main), app.main and vt.txt(app.main))
            vt.wait(lambda: app.editor(), 10)
            s.check('editor shows the file', app.get_text() == b'plain text\nsecond line\n')
            app.open_files([f['cpp'], f['md'], f['json'], f['png'], f['pdf']])
            s.check('six tabs open', app.wait_tabs(6, 30), app.titles())
            time.sleep(2)
            for name in ('main.cpp', 'readme.md', 'config.json', 'picture.png', 'manual.pdf'):
                fr = app.activate(name)
                s.check('tab %s activates' % name, fr is not None and app.responsive())
            s.check('no tab is changed', not any(t.endswith('*') for t in app.titles()), app.titles())
            s.check('no message box', not app.dialogs(), [vt.txt(h) for h in app.dialogs()])
        finally:
            code = app.close()
        s.check('closes with exit code 0', code == 0, code)
        time.sleep(1)
        s.check('no crash report', not iso.crash_reports())
        s.check('no VinaText process left', vt.wait(lambda: not vt.vinatext_running(), 10))
    s.check('user AppData\\VinaText unchanged', not iso.user_ad_changed)
    s.finish()


if __name__ == '__main__':
    main()
