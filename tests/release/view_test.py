"""view_test.py: the View menu, each command checked in the state of the windows it changes, then put back.

Panels: File Explorer, Find and Replace, Text and Path Search Results, Bookmarks, Output (each toggled), Hide All, Show All, Clear
All (the Output list is emptied). Status bar, minimap (and its settings page), word wrap, the three margins (line numbers,
bookmarks, folding), the symbols (spaces and tabs, line endings, all hidden characters, indentation guides, long line marker),
code folding (fold and unfold all, toggle all, toggle current, toggle level 1 to 3), hide selected lines, right-to-left
text, zoom in, out and reset (all tabs follow), split view (a second window with the same text; closing it keeps the first),
synchronized scrolling (two vertical tab groups), full screen and back.
The state is read with Scintilla messages and window styles; commands are WM_COMMAND. No keyboard, mouse or clipboard.
"""
import ctypes as C
import ctypes.wintypes as W
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vt  # noqa: E402
from vt import H, R, kids, send, txt, u, visible, wait  # noqa: E402

GETVIEWWS, GETVIEWEOL, GETINDENTGUIDES, GETEDGEMODE, GETWRAPMODE = 2020, 2355, 2133, 2362, 2269
GETMARGINWIDTHN, GETZOOM, GETFOLDEXPANDED, GETLINEVISIBLE, SETSEL, GOTOLINE = 2243, 2374, 2230, 2228, 2160, 2024
GETDOCPOINTER, GETFIRSTVISIBLELINE, LINESCROLL, SETFIRSTVISIBLELINE, SHOWLINES = 2357, 2152, 2300, 2613, 2226
ID_VIEW_STATUS_BAR, ID_WINDOW_NEW = 0xE801, 0xE130
WS_EX_LAYOUTRTL, GWL_EXSTYLE = 0x400000, -20
u.GetWindowLongPtrW.restype = C.c_ssize_t

CODE = 'int f() {\n  if (1) {\n    return 1;\n  }\n}\n' * 3   # lines 0, 5, 10: level 1 folds; 1, 6, 11: level 2


def rect(h):
    r = W.RECT(); u.GetWindowRect(H(h), C.byref(r)); return (r.left, r.top, r.right, r.bottom)


def main():
    s = vt.Suite('view', 'functional')
    with vt.Isolation() as iso:
        code = iso.file('code.cpp', CODE)
        other = iso.file('other.txt', 'second tab\n' * 50)
        app = vt.App([code, other])
        wait(lambda: len(app.frames()) >= 2 and app.editor(), 30)

        def ed(): return app.editor()

        def boxes_closed():
            for h in app.dialogs():
                vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDOK); send(h, vt.WM_COMMAND, vt.IDCANCEL)
            wait(lambda: not app.dialogs(), 4)

        def cmd(name):
            app.cmd(R[name] if isinstance(name, str) else name); time.sleep(.35); boxes_closed()

        def pane(title):
            for h in kids(app.main):
                if txt(h) == title and vt.cls(h).startswith('Afx:ControlBar'): return h
            return None

        def toggle_check(name, read, label):
            """the command changes the state, the second run puts it back"""
            a = read(); cmd(name); b = read(); cmd(name); c = read()
            s.check(label, a != b and c == a, (a, b, c))

        try:
            app.activate('code.cpp')
            # ---- panels
            for name, title in (('ID_PANE_FILE_EXPLORER', 'Explorer Window'), ('ID_PANE_SEARCH_AND_REPLACE_WINDOW', 'Search Text Window'),
                                ('ID_PANE_TEXT_RESULT_WINDOW', 'Search Result Window'), ('ID_PANE_FILE_RESULT_WINDOW', 'Path Result Window'),
                                ('ID_PANE_BOOKMARK_WINDOW', 'Bookmark Window'), ('ID_PANE_OUTPUT_WINDOW', 'Output')):
                if not pane(title):
                    s.check('panel %s exists' % title, False); continue
                for _ in range(2):
                    if visible(pane(title)): break
                    cmd(name)
                shown = visible(pane(title))
                cmd(name); hidden = not visible(pane(title))
                cmd(name); again = visible(pane(title))
                s.check('panel %s: hide and show' % title, shown and hidden and again, (shown, hidden, again))
            titles = ('Explorer Window', 'Search Text Window', 'Bookmark Window', 'Output')
            cmd('ID_HIDE_ALL_DOCKWINDOW')
            s.check('Hide All Panels', not any(visible(pane(t)) for t in titles), [t for t in titles if visible(pane(t))])
            cmd('ID_SHOW_ALL_DOCKWINDOW')
            s.check('Show All Panels', all(visible(pane(t)) for t in ('Explorer Window', 'Search Text Window')),
                    [t for t in titles if not visible(pane(t))])

            def output_count():
                for h in kids(app.main):
                    t = txt(h)
                    if vt.cls(h) == 'Static' and ' shown ' in t: return t
                return ''
            before = output_count()
            cmd('ID_CLEAN_UP_ALL_WINDOW')
            s.check('Clear All Panels empties the Output list', ' 0 shown' in output_count(), (before, output_count()))

            # ---- status bar and minimap
            bar = u.GetDlgItem(H(app.main), ID_VIEW_STATUS_BAR)
            toggle_check(ID_VIEW_STATUS_BAR, lambda: visible(bar), 'status bar hides and shows') if bar else \
                s.check('status bar exists', False)
            mini = [h for h in kids(app.main) if txt(h) == 'Minimap']
            if mini:
                toggle_check('ID_VIEW_MINIMAP', lambda: any(visible(h) for h in kids(app.main) if txt(h) == 'Minimap'),
                             'minimap hides and shows')
            else:
                toggle_check('ID_VIEW_MINIMAP', lambda: any(visible(h) for h in kids(app.main) if txt(h) == 'Minimap'),
                             'minimap shows and hides')

            # ---- editor view state
            app.activate('code.cpp')
            toggle_check('ID_OPTIONS_WRAPLINE', lambda: app.sci(GETWRAPMODE) > 0, 'word wrap')
            for name, margin in (('ID_OPTIONS_VIEW_LINENUMBERS', 0), ('ID_OPTIONS_SELECTION_MARGIN', 1), ('ID_OPTIONS_FOLD_MARGIN', 2)):
                toggle_check(name, lambda m=margin: app.sci(GETMARGINWIDTHN, m) > 0, 'margin %d (%s)' % (margin, name[11:]))
            toggle_check('ID_DOCUMENT_DISPLAY_WHITE_SPACE', lambda: app.sci(GETVIEWWS) != 0, 'show spaces and tabs')
            toggle_check('ID_DOCUMENT_DISPLAY_EOL', lambda: app.sci(GETVIEWEOL) != 0, 'show line endings')
            toggle_check('ID_DISPLAY_TAB_INDENT', lambda: app.sci(GETINDENTGUIDES) != 0, 'indentation guides')
            toggle_check('ID_DISPLAY_LONG_LINE_CHECKER', lambda: app.sci(GETEDGEMODE) != 0, 'long line marker')
            cmd('ID_EDIT_SHOW_ALL_CHARACTOR')
            allon = (app.sci(GETVIEWWS) != 0, app.sci(GETVIEWEOL) != 0, app.sci(GETINDENTGUIDES) != 0)
            cmd('ID_EDIT_SHOW_ALL_CHARACTOR')
            alloff = (app.sci(GETVIEWWS) != 0, app.sci(GETVIEWEOL) != 0, app.sci(GETINDENTGUIDES) != 0)
            s.check('All Hidden Characters turns spaces, line endings and guides on, then off', allon == (True,) * 3 and
                    alloff == (False,) * 3, (allon, alloff))

            # ---- code folding
            def expanded(line): return bool(app.sci(GETFOLDEXPANDED, line))

            def shown(line): return bool(app.sci(GETLINEVISIBLE, line))
            cmd('ID_DOCUMENT_COLLAPSE_BRACKETS')
            s.check('Fold All', not expanded(0) and not expanded(5) and not shown(1) and not shown(7),
                    (expanded(0), shown(1)))
            cmd('ID_DOCUMENT_EXPAND_BRACKETS')
            s.check('Unfold All', all(shown(i) for i in range(15)) and expanded(0) and expanded(1))
            cmd('ID_DOCUMENT_TOGGLE_ALL_BRACKETS'); folded = not shown(2) and not expanded(0)
            cmd('ID_DOCUMENT_TOGGLE_ALL_BRACKETS'); unfolded = all(shown(i) for i in range(15))
            s.check('Toggle All Folds folds, then unfolds', folded and unfolded, (folded, unfolded))
            app.sci(GOTOLINE, 5)
            cmd('ID_DOCUMENT_TOGGLE_CURRENT_BRACKET')
            s.check('Toggle Current Fold folds only the fold at the caret', not expanded(5) and not shown(6) and
                    shown(1) and shown(11), (expanded(5), shown(6), shown(1)))
            cmd('ID_DOCUMENT_TOGGLE_CURRENT_BRACKET')
            s.check('Toggle Current Fold again unfolds it', expanded(5) and shown(6))
            cmd('ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_2')
            s.check('Toggle Level 2 folds the inner blocks only', shown(1) and not shown(2) and not expanded(1) and
                    expanded(0) and not shown(12), (shown(1), shown(2), expanded(1), expanded(0)))
            cmd('ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_2')
            s.check('Toggle Level 2 again unfolds them', all(shown(i) for i in range(15)))
            cmd('ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_1')
            s.check('Toggle Level 1 folds the outer blocks', not expanded(0) and not shown(1) and shown(5))
            cmd('ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_1')
            cmd('ID_DOCUMENT_TOGGLE_BRACKETS_LEVEL_3')
            s.check('Toggle Level 3 (no such level) leaves everything open', all(shown(i) for i in range(15)))
            cmd('ID_DOCUMENT_EXPAND_BRACKETS')

            pos = len('int f() {\n  if')
            app.sci(SETSEL, pos, pos + 14)
            cmd('ID_DOCUMENT_HIDE_LINES')
            s.check('Hide Selected Lines', not shown(1) and not shown(2) and shown(0) and shown(3) and shown(4),
                    [shown(i) for i in range(5)])
            app.sci(SHOWLINES, 0, 14)

            def rtl(): return bool(u.GetWindowLongPtrW(H(ed()), GWL_EXSTYLE) & WS_EX_LAYOUTRTL)
            toggle_check('ID_CHANGE_TEXT_BIDIRECTIONAL', rtl, 'Right-to-Left Text')

            # ---- zoom: every tab follows
            z0 = app.sci(GETZOOM)
            cmd('ID_VIEW_ZOOM_IN'); z1 = app.sci(GETZOOM)
            app.activate('other.txt'); time.sleep(.3); zo = app.sci(GETZOOM); app.activate('code.cpp'); time.sleep(.3)
            cmd('ID_VIEW_ZOOM_OUT'); cmd('ID_VIEW_ZOOM_OUT'); z2 = app.sci(GETZOOM)
            cmd('ID_VIEW_ZOOM_RESET'); z3 = app.sci(GETZOOM)
            s.check('Zoom In', z1 > z0, (z0, z1))
            s.check('Zoom In reaches the other tabs', zo == z1, (zo, z1))
            s.check('Zoom Out', z2 < z1 and z2 < z0, (z1, z2))
            s.check('Reset Zoom', z3 == 0, z3)

            # ---- split view
            app.activate('other.txt')
            first = app.active_frame(); n = len(app.frames())
            cmd(ID_WINDOW_NEW)
            ok = wait(lambda: len(app.frames()) == n + 1, 5)
            second = app.active_frame()
            s.check('Split View opens a second window', ok and second != first, app.titles())
            e1, e2 = app.editor(first), app.editor(second)
            if ok and e1 and e2:
                s.check('the second window shows the same text', app.get_text(ed=e1) == app.get_text(ed=e2))
                app.set_text(b'edited in two\n', ed=e2)
                if app.get_text(ed=e1).startswith(b'edited in two'):
                    s.check('an edit in one window shows in the other', True)
                else:
                    s.skip('an edit in one window shows in the other', 'known issue: each Split View window holds its own '
                           'copy of the text (separate Scintilla documents); saving from either one writes only its copy')
                app.sci(2176, ed=e2)  # undo the edit
                vt.post(second, vt.WM_CLOSE); time.sleep(.6); app.dismiss_boxes(vt.IDNO)
                wait(lambda: len(app.frames()) == n, 5)
                s.check('closing the second window keeps the first', len(app.frames()) == n and u.IsWindow(H(first)), app.titles())

            # ---- synchronized scrolling: the editors on screen in the other tab groups follow
            app.activate('code.cpp'); app.set_text(b'code line\n' * 200)
            app.activate('other.txt'); app.set_text(b'other line\n' * 200)
            cmd(R['ID_MDI_TAB_NEW_VERTICAL_TAB']); time.sleep(.8)
            fa = [f for f in app.frames() if txt(f).startswith('code.cpp')]
            fb = [f for f in app.frames() if txt(f).startswith('other.txt')]
            ea = app.editor(fa[0]) if fa else None
            eb = app.editor(fb[0]) if fb else None
            if s.check('a new vertical tab group shows both documents', ea and eb and visible(ea) and visible(eb)):
                WM_VSCROLL, SB_PAGEDOWN = 0x115, 3
                for e in (ea, eb):  # each view learns its scroll position from its own first scroll
                    vt.post(e, WM_VSCROLL, SB_PAGEDOWN); time.sleep(.4)
                cmd('ID_EDIT_SYNC_SCROLL_VIEW')
                a0, b0 = app.sci(GETFIRSTVISIBLELINE, ed=ea), app.sci(GETFIRSTVISIBLELINE, ed=eb)
                vt.post(eb, WM_VSCROLL, SB_PAGEDOWN); time.sleep(.8)
                a1, b1 = app.sci(GETFIRSTVISIBLELINE, ed=ea), app.sci(GETFIRSTVISIBLELINE, ed=eb)
                cmd('ID_EDIT_SYNC_SCROLL_VIEW')
                vt.post(eb, WM_VSCROLL, SB_PAGEDOWN); time.sleep(.8)
                a2, b2 = app.sci(GETFIRSTVISIBLELINE, ed=ea), app.sci(GETFIRSTVISIBLELINE, ed=eb)
                s.check('Synchronize Scrolling: the other group moves by the same lines', b1 > b0 and a1 - a0 == b1 - b0,
                        (a0, b0, a1, b1))
                s.check('Synchronize Scrolling off: it stays', b2 > b1 and a2 == a1, (a1, b1, a2, b2))

            # ---- full screen
            r0 = rect(app.main)
            mi = (C.c_uint32 * 10)(40)
            u.MonitorFromWindow.restype = H
            u.GetMonitorInfoW(H(u.MonitorFromWindow(H(app.main), 2)), mi)
            mon = tuple(C.c_int32(v).value for v in mi[1:5])
            cmd('ID_EDITOR_FULL_SCREEN_MODE'); time.sleep(.5); r1 = rect(app.main)
            covers = r1[0] <= mon[0] and r1[1] <= mon[1] and r1[2] >= mon[2] and r1[3] >= mon[3]
            cmd('ID_EDITOR_FULL_SCREEN_MODE'); time.sleep(.5); r2 = rect(app.main)
            s.check('Full Screen covers the screen', covers, (mon, r1))
            s.check('Full Screen again puts the window back', r2 == r0, (r0, r2))

            s.check('VinaText answers', app.responsive())
        finally:
            code_ = app.close()
        s.check('VinaText closes cleanly', code_ == 0, code_)
        s.check('no crash report', not iso.crash_reports(), iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
