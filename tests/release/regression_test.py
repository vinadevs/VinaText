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
  R8  Markdown preview: the toolbar draws Print and Export as PDF enabled once the page is loaded, not only after the
      mouse passes over it (2.2)
  R10 Settings Center: the Light theme list has light themes only, the Dark theme list dark ones; a dark theme saved
      as the light theme (older versions) is not used
  R9  Settings Center: a sample text box under each font list shows the selected font; typing in it changes no
      setting (2.2)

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
    # the screen shows the window on top only after a while: wait until it is the window at the middle of the rectangle
    mid = W.POINT((rect[0] + rect[2]) // 2, (rect[1] + rect[3]) // 2)
    vt.wait(lambda: u.GetAncestor(u.WindowFromPoint(mid), 2) == top, 3, .1)   # GA_ROOT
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
            # R8 the toolbar as drawn after the page loads, with no repaint asked for, is the toolbar a repaint draws
            md = iso.file('toolbar.md', '# Title\n\nSome *text* and a [link](https://example.com).\n')
            app.open_files([md]); vt.wait(lambda: app.activate('toolbar.md'), 20); time.sleep(.5)
            old = set(app.frames())
            # on top before the preview opens and while its page loads: bringing the window up later would repaint the
            # toolbar, and that repaint is what this check must not depend on
            u.SetWindowPos(vt.H(app.main), vt.H(-1), 0, 0, 0, 0, 0x13); time.sleep(1)
            app.post_cmd(vt.R['ID_MARKDOWN_OPEN_PREVIEW'])
            new = vt.wait(lambda: [h for h in app.frames() if h not in old], 15) or []
            bars = []
            if new:
                bars = vt.wait(lambda: [c for c in vt.kids(new[0]) if vt.txt(c) == 'MarkdownToolbar' and vt.visible(c)], 10) or []
            if s.check('R8 the Markdown preview opens with its toolbar', bool(bars)):
                time.sleep(6)   # the page is loaded
                r = W.RECT(); u.GetWindowRect(vt.H(bars[0]), C.byref(r)); box = (r.left, r.top, r.right, r.bottom)
                drawn = grab_rect(app.main, box).convert('RGB')
                u.RedrawWindow(vt.H(bars[0]), None, None, 0x0001 | 0x0100)   # INVALIDATE UPDATENOW: what a hover does
                time.sleep(.5)
                repainted = grab_rect(app.main, box).convert('RGB')
                a, b = drawn.load(), repainted.load()
                diff = sum(1 for x in range(drawn.size[0]) for y in range(drawn.size[1]) if max(abs(a[x, y][i] - b[x, y][i]) for i in range(3)) > 24)
                s.check('R8 Print and Export as PDF are drawn enabled without a hover', diff < 20, '%d pixels change on repaint' % diff)
            u.SetWindowPos(vt.H(app.main), vt.H(-2), 0, 0, 0, 0, 0x13)   # no longer on top
            # R9 the sample text box under the font lists
            app.post_cmd(vt.R['ID_VIEW_APP_SETTINGS'])
            sc = vt.wait(lambda: [h for h in app.tops() if vt.txt(h) == 'Settings Center'], 10) or []
            if s.check('R9 Settings Center opens', bool(sc)):
                dlg = sc[0]; time.sleep(1)
                search = [c for c in vt.kids(dlg) if u.GetDlgCtrlID(vt.H(c)) == 0x7d2]
                apply_btn = [c for c in vt.kids(dlg) if u.GetDlgCtrlID(vt.H(c)) == 0x7d5]
                vt.settext(search[0], 'font'); time.sleep(1.5)
                rect = lambda c: (lambda r: (u.GetWindowRect(vt.H(c), C.byref(r)), (r.left, r.top, r.right, r.bottom))[1])(W.RECT())
                sample_text = 'The quick brown fox jumps over the lazy dog 0123456789'
                combos = [c for c in vt.kids(dlg) if vt.cls(c) == 'ComboBox' and vt.visible(c)]
                samples = [c for c in vt.kids(dlg) if vt.cls(c) == 'Edit' and vt.visible(c) and vt.gettext(c) == sample_text]
                s.check('R9 a sample text box for each font setting (Font family, Text font, Code font)', len(samples) == 3, len(samples))
                under = []
                for e in samples:
                    er = rect(e)
                    above = [c for c in combos if abs(rect(c)[0] - er[0]) <= 2 and 0 <= er[1] - rect(c)[3] <= 30]
                    under.append(bool(above))
                s.check('R9 each sample box is right under its font list', samples and all(under), under)
                if samples and all(under):
                    e = samples[0]; er = rect(e)
                    combo = [c for c in combos if abs(rect(c)[0] - er[0]) <= 2 and 0 <= er[1] - rect(c)[3] <= 30][0]
                    page = u.GetParent(vt.H(combo)); cid = u.GetDlgCtrlID(vt.H(combo))
                    first = vt.send(combo, 0x147)   # CB_GETCURSEL
                    def choose(i):
                        vt.send(combo, 0x14E, i)     # CB_SETCURSEL, then the notification the list sends
                        vt.send(page, 0x111, (1 << 16) | cid, combo); time.sleep(.6)   # WM_COMMAND CBN_SELCHANGE
                    look = lambda: grab_rect(dlg, er).convert('L')
                    look()      # the first capture can come before the box is drawn on top: only the next ones are compared
                    a = look()
                    other = 0 if first != 0 else 1
                    choose(other)
                    b = look()
                    diff = sum(1 for x, y in zip(a.getdata(), b.getdata()) if abs(x - y) > 40)
                    s.check('R9 the sample text is drawn in the font chosen in the list', diff > 50, '%d pixels changed' % diff)
                    choose(first)
                    c2 = look()
                    back = sum(1 for x, y in zip(a.getdata(), c2.getdata()) if abs(x - y) > 40)
                    s.check('R9 the font chosen again draws the sample as before', back < 20, '%d pixels changed' % back)
                    enabled_before = bool(u.IsWindowEnabled(vt.H(apply_btn[0])))
                    vt.settext(e, 'Typed 0O il1'); time.sleep(.5)
                    s.check('R9 typing in the sample box changes no setting (Apply stays as it was)',
                            bool(u.IsWindowEnabled(vt.H(apply_btn[0]))) == enabled_before and vt.gettext(e) == 'Typed 0O il1', enabled_before)
                vt.post(dlg, 0x111, 2)   # Cancel
                gone = vt.wait(lambda: not u.IsWindow(vt.H(dlg)), 5)
                s.check('R9 Settings Center closes with Cancel', gone, [vt.txt(h) for h in app.dialogs()])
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

    # R10 the Light theme list holds light themes only, the Dark theme list dark ones; a pair of the wrong kind saved by
    # an older version (a dark theme as the light theme) is not used: light mode stays light
    import json, glob
    kinds = {}
    for f_ in glob.glob(os.path.join(vt.B, 'Packages', 'themes', '*.json')):
        d_ = json.load(open(f_, encoding='utf-8-sig')); kinds[d_['name']] = d_.get('type')
    with vt.Isolation(settings={'ThemeMode': 0, 'LightTheme': 'dracula', 'DarkTheme': 'github-light'}) as iso:
        app = vt.App([iso.file('a.txt', 'theme lists\n')])
        try:
            vt.wait(lambda: app.editor(), 10); time.sleep(1)
            dark = C.c_int(-1)
            C.windll.dwmapi.DwmGetWindowAttribute(vt.H(app.main), 20, C.byref(dark), 4)   # DWMWA_USE_IMMERSIVE_DARK_MODE
            s.check('R10 light mode with a dark theme saved as its theme: the window is light', dark.value == 0, dark.value)
            app.post_cmd(vt.R['ID_VIEW_APP_SETTINGS'])
            sc = vt.wait(lambda: [h for h in app.tops() if vt.txt(h) == 'Settings Center'], 10) or []
            if s.check('R10 Settings Center opens', bool(sc)):
                dlg = sc[0]; time.sleep(1)
                search = [c for c in vt.kids(dlg) if u.GetDlgCtrlID(vt.H(c)) == 0x7d2]
                apply_btn = [c for c in vt.kids(dlg) if u.GetDlgCtrlID(vt.H(c)) == 0x7d5]
                vt.settext(search[0], 'theme of'); time.sleep(1.5)

                def items(c):
                    out = []
                    for i in range(vt.send(c, 0x146) or 0):   # CB_GETCOUNT
                        n_ = vt.send(c, 0x149, i) or 0          # CB_GETLBTEXTLEN
                        b_ = C.create_unicode_buffer(n_ + 2)
                        vt.send(c, 0x148, i, C.cast(b_, C.c_void_p).value)   # CB_GETLBTEXT
                        out.append(b_.value)
                    return out
                lists = [(c, items(c)) for c in vt.kids(dlg) if vt.cls(c) == 'ComboBox' and vt.visible(c)]
                light = [x for x in lists if 'VinaText Light' in x[1]]
                darkl = [x for x in lists if 'VinaText Dark' in x[1]]
                if s.check('R10 the Light theme and Dark theme lists are shown', len(light) == 1 and len(darkl) == 1, [x[1] for x in lists]):
                    li, di = light[0][1], darkl[0][1]
                    base = lambda t: t.replace(' (high contrast)', '')
                    s.check('R10 the Light theme list: light themes only', all(kinds.get(base(t), 'light') == 'light' for t in li), li)
                    s.check('R10 the Dark theme list: dark themes only', all(kinds.get(base(t), 'dark') == 'dark' for t in di), di)
                    s.check('R10 every theme is in one list, once', sorted(map(base, li + di)) == sorted(set(map(base, li + di)))
                            and set(kinds) <= set(map(base, li + di)), sorted(set(kinds) - set(map(base, li + di))))
                    s.check('R10 no "(dark)" or "(light)" after the names', not [t for t in li + di if t.endswith(('(dark)', '(light)'))])
                    sel = lambda x: x[1][vt.send(x[0], 0x147)] if (vt.send(x[0], 0x147) or 0) >= 0 and x[1] else None   # CB_GETCURSEL
                    s.check('R10 the dark theme saved as the light theme shows as VinaText Light, the theme in use', sel(light[0]) == 'VinaText Light', sel(light[0]))
                    s.check('R10 the light theme saved as the dark theme shows as VinaText Dark', sel(darkl[0]) == 'VinaText Dark', sel(darkl[0]))
                    s.check('R10 opening Settings Center changes nothing (Apply is off)', apply_btn and not u.IsWindowEnabled(vt.H(apply_btn[0])))
                vt.post(dlg, 0x111, 2)   # Cancel
                vt.wait(lambda: not u.IsWindow(vt.H(dlg)), 5)
        finally:
            s.check('R10 closes normally', app.close() == 0)
        s.check('R10 no crash report', not iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
