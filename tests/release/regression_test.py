"""regression_test.py: the bugs fixed for this release stay fixed (Release build, isolated, see vt.py).

Each check names the bug. The other regression suites (search, session snapshot, Text Compare, crash reporting)
are run by run_all.py; this file holds the cases they do not cover.

  R1  a file made writable by another program: no "Allow Editing" question, the editor becomes editable (2.0)
  R2  a close request while a dialog is open is refused safely, VinaText closes afterwards (2.0: crash on exit)
  R3  files handed over by a second VinaText while a question is open: no crash (2.0)
  R4  the default log folder is the application data folder (portable copies left logs in %APPDATA%) (2.0)
  R5  Search Files and Folders, dark theme: the date fields are dark (2.0: they stayed white)
  R6  version resources: VinaText.exe and VinaTextCrashReporter.exe are 2.0, FileDescription "VinaText" (2.0)
  R7  saving keeps encoding, BOM and line endings (1.x: UTF-16 files could lose their BOM) - see functional_test

usage: python tests/release/regression_test.py
"""
import os, sys, time, stat
import ctypes as C
import ctypes.wintypes as W
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt, fixtures

u = vt.u


def grab_rect(top, rect):
    from PIL import ImageGrab
    u.SetWindowPos(vt.H(top), vt.H(-1), 0, 0, 0, 0, 0x13)
    time.sleep(.8)
    img = ImageGrab.grab(bbox=rect, all_screens=True)
    u.SetWindowPos(vt.H(top), vt.H(-2), 0, 0, 0, 0, 0x13)
    return img


def main():
    s = vt.Suite('regression', 'Regression testing')
    want = vt.app_version()
    for exe in ('VinaText.exe', 'VinaTextCrashReporter.exe'):
        v = vt.version_of(os.path.join(vt.B, exe)) or {}
        s.check('R6 %s ProductVersion %s' % (exe, want), v.get('ProductVersion') == want, v)
    s.check('R6 VinaText.exe FileDescription is "VinaText" (shown in "Open with")',
            (vt.version_of(vt.EXE) or {}).get('FileDescription') == 'VinaText')

    with vt.Isolation(settings={'LogDirectory': '', 'ThemeMode': 1}) as iso:
        f = fixtures.basic_set(iso)
        user_logs_before = vt.tree_listing(os.path.join(vt.USER_AD, 'logs'))
        app = vt.App([f['txt']])
        try:
            vt.wait(lambda: app.editor(), 10)
            # R4
            s.check('R4 log file in the application data folder', vt.wait(lambda: os.path.exists(os.path.join(vt.AD, 'logs', 'vinatext.log')), 10))
            # R1
            ro = iso.file('ro.txt', 'locked\n'); os.chmod(ro, stat.S_IREAD)
            app.open_files([ro]); vt.wait(lambda: app.activate('ro.txt'), 20); vt.wait(lambda: app.editor(), 5)
            app.append_text(b'x')
            s.check('R1 a read-only file opens read-only', app.get_text() == b'locked\n')
            os.chmod(ro, stat.S_IREAD | stat.S_IWRITE)
            app.activate('notes.txt'); time.sleep(.5); app.activate('ro.txt')
            time.sleep(3)
            asked = [vt.txt(h) for h in app.dialogs()]
            s.check('R1 no "Allow Editing" question when the file becomes writable', 'Read-only File' not in asked, asked)
            for h in app.dialogs(): vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDNO)
            app.append_text(b'edited\n')
            s.check('R1 the editor follows: it can be edited', vt.wait(lambda: app.get_text() == b'locked\nedited\n', 5), app.get_text())
            app.sci(vt.SCI_UNDO)
            # R2
            before = set(app.tops())
            vt.post(app.main, vt.WM_COMMAND, vt.ID_APP_ABOUT)
            about = vt.wait(lambda: [h for h in app.tops() if h not in before and h != app.main], 6)
            vt.post(app.main, vt.WM_CLOSE)
            time.sleep(2)
            s.check('R2 close while a dialog is open is refused', app.alive() and about and u.IsWindow(vt.H(about[0])))
            # R3 (the dialog is still open)
            app.open_files([f['pdf'], f['md'], f['png']])
            time.sleep(4)
            s.check('R3 files handed over while a dialog is open', app.alive() and app.responsive())
            for h in about or []: vt.post(h, vt.WM_COMMAND, vt.IDCANCEL)
            vt.wait(lambda: not app.dialogs(), 5)
            # R5 date fields in the dark theme (ThemeMode 1)
            app.activate('notes.txt')
            app.cmd(vt.R['ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER'], 1.5)
            tree = [c for c in vt.kids(app.main) if vt.cls(c) == 'SysTreeView32' and vt.visible(c)]
            dlg = None
            if tree:
                vt.post(tree[0], vt.WM_COMMAND, vt.R['ID_TREEFILECTRL_SEARCH_FILES'])
                dlg = vt.wait(lambda: app.titled('Search Files and Folders'), 10)
            if s.check('R5 Search Files and Folders opens', bool(dlg)):
                d = dlg[0]
                chk = u.GetDlgItem(vt.H(d), 1093)       # Created between
                vt.send(chk, 0xF1, 1); vt.send(d, vt.WM_COMMAND, 1093, chk); time.sleep(.8)
                pickers = [c for c in vt.kids(d) if vt.cls(c) == 'SysDateTimePick32' and u.IsWindowEnabled(vt.H(c))]
                lum = []
                for p in pickers:
                    r = W.RECT(); u.GetWindowRect(vt.H(p), C.byref(r))
                    img = grab_rect(d, (r.left + 3, r.top + 3, r.right - 3, r.bottom - 3)).convert('L')
                    lum.append(sum(img.getdata()) / (img.width * img.height))
                s.check('R5 enabled date fields are dark', len(lum) >= 2 and max(lum) < 110, ['%.0f' % x for x in lum])
                vt.post(d, vt.WM_COMMAND, vt.IDCANCEL)
            s.check('responsive at the end', app.responsive())
        finally:
            code = app.close()
        s.check('R2 closes normally afterwards', code == 0, code)
        s.check('no crash report', not iso.crash_reports())
        s.check('R4 no log written to %APPDATA%\\VinaText\\logs', vt.tree_listing(os.path.join(vt.USER_AD, 'logs')) == user_logs_before)
    s.check('user AppData\\VinaText unchanged', not iso.user_ad_changed)
    s.finish()


if __name__ == '__main__':
    main()
