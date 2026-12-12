"""leak_test.py: memory and resource leaks of the Release VinaText (isolated, see vt.py).

One cycle opens a text file, a Markdown file with its preview, a PDF, an image and a comparison, makes and undoes an
edit, then closes all of them. After 3 warm-up cycles the GDI objects, USER objects, kernel handles and private memory
are measured, then again after 15 more cycles. Growth above LIMITS fails (a leak of one object per cycle shows up as
15). Also: 10 theme changes (dark/light) through the settings file and a restart do not grow the GDI count of a start.

usage: python tests/release/leak_test.py [--cycles N]
"""
import os, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt, fixtures

LIMITS = {'gdi': 40, 'user': 40, 'handles': 150, 'private_mb': 60}


def cycle(app, f, iso, n):
    app.open_files([f['cpp'], f['md'], f['pdf'], f['png']])
    vt.wait(lambda: len([t for t in app.titles() if t]) >= 5, 30)
    app.activate('main.cpp'); vt.wait(lambda: app.editor(), 5)
    app.append_text(b'leak %d\n' % n); app.sci(vt.SCI_UNDO)
    app.activate('readme.md'); app.cmd(vt.R['ID_MARKDOWN_OPEN_PREVIEW'])
    vt.wait(lambda: any('Preview' in t for t in app.titles()), 15)
    vt.post(app.main, vt.WM_COMMAND, vt.R['ID_COMPARE_FILES'])
    d = vt.wait(lambda: app.titled('Compare Files'), 10)
    if d:
        vt.settext(vt.u.GetDlgItem(vt.H(d[0]), vt.R['IDC_COMPARE_ORIGINAL']), f['cpp'])
        vt.settext(vt.u.GetDlgItem(vt.H(d[0]), vt.R['IDC_COMPARE_MODIFIED']), f['txt'])
        vt.post(d[0], vt.WM_COMMAND, vt.IDOK)
        vt.wait(lambda: any('↔' in t for t in app.titles()), 15)
    time.sleep(1)
    app.activate('notes.txt')
    app.cmd(vt.R['ID_MDI_TAB_CLOSE_ALL_DOC_BUT_THIS'])
    vt.wait(lambda: len([t for t in app.titles() if t]) == 1, 30)
    for h in app.dialogs(): vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDNO)
    time.sleep(1)


def main():
    s = vt.Suite('leak', 'Memory and resource leak testing')
    cycles = int(sys.argv[sys.argv.index('--cycles') + 1]) if '--cycles' in sys.argv else 15
    with vt.Isolation() as iso:
        f = fixtures.basic_set(iso)
        app = vt.App([f['txt']])
        try:
            vt.wait(lambda: app.editor(), 10)
            for i in range(3): cycle(app, f, iso, i)
            time.sleep(3)
            m0 = app.metrics()
            for i in range(cycles): cycle(app, f, iso, 100 + i)
            time.sleep(3)
            m1 = app.metrics()
            for k_, lim in LIMITS.items():
                s.metric(k_ + ' after warm-up', m0[k_]); s.metric(k_ + ' after %d cycles' % cycles, m1[k_])
                s.check('%s growth over %d cycles <= %s' % (k_, cycles, lim), m1[k_] - m0[k_] <= lim, '%s -> %s' % (m0[k_], m1[k_]))
            s.check('one tab left, responsive', len([t for t in app.titles() if t]) == 1 and app.responsive(), app.titles())
        finally:
            code = app.close()
        s.check('closes normally', code == 0, code)
        # theme changes: GDI objects of a fresh start stay the same
        gdi = []
        for i in range(6):
            iso.reset_session()
            iso.set_settings(ThemeMode=i % 2)
            a = vt.App([f['txt']]); vt.wait(lambda: a.editor(), 10); time.sleep(2)
            gdi.append(a.metrics()['gdi']); a.close()
        s.metric('GDI objects at start (light, dark, ...)', gdi)
        s.check('GDI objects at start stable across theme changes', max(gdi[2:]) - min(gdi[2:]) <= 30, gdi)
        s.check('no crash report', not iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
