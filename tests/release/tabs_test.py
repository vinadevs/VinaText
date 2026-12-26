"""tabs_test.py: the document tab menu and the Workspace and File commands that act on tabs.

Close (one, all but this, all to the left, all to the right, all unchanged, all: a changed tab asks and Cancel keeps it), New File
and New File in a new tab group, Next and Previous Tab, Reopen Last Closed File, Reopen All Closed Files, Clear Recent List,
Reload from Disk (a changed tab asks first), Clone File (a copy on disk, opened), Rename File (VinaText's own file dialog,
the name typed into it), Send File to Recycle Bin (the question; No keeps the file: the test never fills the Recycle Bin),
tab groups (new vertical and horizontal group, move to the next and previous group, move all), Manage Open Tabs (opens),
Reveal Active File in Explorer and Reveal in File Explorer Panel (the tree selects the file), Bookmark This File (written to the bookmark list), the Workspace
switches Preview Files on Selection and Refresh Explorer Automatically, Move to New Window (a second VinaText opens the
file and this one closes the tab), and File > Exit.
Not run (they need the clipboard, a browser or Windows Explorer): Get Path String, Copy File To Clipboard, Open File In
Chrome/Edge/Firefox, Reveal in Container Folder.
Window messages only.
"""
import ctypes as C
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vt  # noqa: E402
from vt import H, R, cls, kids, send, txt, u, visible, wait  # noqa: E402
from explorer_tree_test import Tree  # noqa: E402

WM_INITMENUPOPUP, WM_UNINITMENUPOPUP, MF_CHECKED = 0x117, 0x125, 0x8
ID_APP_EXIT, ID_FILE_NEW = 0xE141, 0xE100
NAMES = ['t1.txt', 't2.txt', 't3.txt', 't4.txt', 't5.txt']


def popup_of(menu, command):
    for i in range(u.GetMenuItemCount(H(menu))):
        sub = u.GetSubMenu(H(menu), i)
        if sub:
            r = popup_of(sub, command)
            if r is not None: return [(sub, i)] + r
        elif u.GetMenuItemID(H(menu), i) == command: return []


def checked(app, command):
    """the check mark of a menu command, as the menu shows it when opened"""
    bar = u.GetMenu(H(app.main))
    path = popup_of(bar, command) or []
    for sub, i in path: send(app.main, WM_INITMENUPOPUP, sub, i)
    state = u.GetMenuState(H(bar), command, 0)
    for sub, i in reversed(path): send(app.main, WM_UNINITMENUPOPUP, sub, 0)
    return bool(state & MF_CHECKED) and state != 0xFFFFFFFF


def vinatext_pids():
    out = subprocess.run(['tasklist', '/fi', 'imagename eq VinaText.exe', '/fo', 'csv', '/nh'], capture_output=True, text=True).stdout
    return {int(l.split('","')[1]) for l in out.splitlines() if l.startswith('"VinaText')}


def main():
    s = vt.Suite('tabs', 'functional')
    with vt.Isolation() as iso:
        ws = os.path.join(iso.fixtures, 'tabs')
        os.makedirs(ws)
        paths = []
        for n in NAMES:
            p = os.path.join(ws, n); open(p, 'w').write('text of %s\n' % n); paths.append(p)
        app = vt.App([paths[0]])
        for p in paths[1:]:
            app.open_files([p]); time.sleep(.4)
        wait(lambda: all(any(t.startswith(n) for t in app.titles()) for n in NAMES), 20)
        bufs = []

        def names(): return sorted(t.rstrip('*').strip() for t in app.titles() if t.strip())

        def active(): return txt(app.active_frame()).rstrip('*').strip()

        def cmd(name, t=.6):
            app.post_cmd(R[name] if isinstance(name, str) else name); time.sleep(t)

        def answer(button, t=4):
            h = wait(app.dialogs, t)
            if not h: return False
            vt.post(h[0], vt.TDM_CLICK_BUTTON, button); send(h[0], vt.WM_COMMAND, button)
            return bool(wait(lambda: not app.dialogs(), 5))

        def reopen_all():
            for p in paths:
                if os.path.exists(p) and not any(t.rstrip('*').strip() == os.path.basename(p) for t in app.titles()):
                    app.open_files([p]); time.sleep(.4)
            wait(lambda: len([n for n in NAMES if n in names()]) == len([p for p in paths if os.path.exists(p)]), 10)

        try:
            s.check('five tabs open', all(n in names() for n in NAMES), names())

            # ---- next and previous tab
            app.activate('t3.txt')
            cmd('ID_MDI_SWITCH_TO_NEXT_TAB'); nxt = active()
            cmd('ID_MDI_SWITCH_TO_PREVIOUS_TAB'); back = active()
            s.check('Next Tab, then Previous Tab', nxt != 't3.txt' and back == 't3.txt', (nxt, back))

            # ---- close commands
            app.activate('t3.txt'); cmd('ID_MDI_TAB_CLOSE_ALL_DOC_LEFT')
            s.check('Close All Left', names() == ['t3.txt', 't4.txt', 't5.txt'], names())
            reopen_all(); app.activate('t3.txt'); cmd('ID_MDI_TAB_CLOSE_ALL_DOC_RIGHT')
            left_kept = names()
            s.check('Close All Right', 't3.txt' in left_kept and 't4.txt' not in left_kept and 't5.txt' not in left_kept, left_kept)
            reopen_all(); app.activate('t2.txt'); cmd('ID_MDI_TAB_CLOSE_ALL_DOC_BUT_THIS')
            s.check('Close All But This', names() == ['t2.txt'], names())
            reopen_all()
            app.activate('t4.txt'); app.append_text(b'changed\n'); time.sleep(.3)
            cmd('ID_MDI_TAB_CLOSE_ALL_UNCHANGE_FILE')
            s.check('Close All Unchanged keeps only the changed tab', names() == ['t4.txt'], names())
            reopen_all()
            app.activate('t4.txt'); app.post_cmd(R['ID_MDI_TAB_CLOSE'])
            s.check('closing a changed tab asks first; Cancel keeps it', answer(vt.IDCANCEL) and 't4.txt' in names(), names())
            app.post_cmd(R['ID_MDI_TAB_CLOSE_ALL_DOC'])
            s.check('Close All asks for the changed tab; Cancel stops', answer(vt.IDCANCEL) and 't4.txt' in names(), names())
            app.activate('t4.txt'); app.post_cmd(R['ID_MDI_TAB_CLOSE'])
            s.check("closing it with Don't Save", answer(vt.IDNO, 8) and wait(lambda: 't4.txt' not in names(), 5) and
                    open(paths[3]).read() == 'text of t4.txt\n', names())

            # ---- reopen closed files
            cmd('ID_FILE_OPEN_CLOSED_RECENT', 1.2)
            s.check('Reopen Last Closed File', 't4.txt' in names(), names())
            app.activate('t1.txt'); cmd('ID_MDI_TAB_CLOSE'); app.activate('t2.txt'); cmd('ID_MDI_TAB_CLOSE')
            cmd('ID_FILE_OPEN_ALL_CLOSED_RECENT', 1.5)
            s.check('Reopen All Closed Files', 't1.txt' in names() and 't2.txt' in names(), names())
            app.activate('t5.txt'); cmd('ID_MDI_TAB_CLOSE')
            cmd('ID_FILE_CLEAR_CLOSED_RECENT'); app.dismiss_boxes(vt.IDOK)
            cmd('ID_FILE_OPEN_CLOSED_RECENT', 1.2); app.dismiss_boxes(vt.IDOK); time.sleep(.3)
            s.check('Clear Recent List: nothing to reopen', 't5.txt' not in names(), names())
            reopen_all()

            # ---- new file
            n = len(app.frames()); cmd(R['ID_MDI_TAB_NEW_FILE'])
            s.check('New File (tab menu) opens an empty tab', wait(lambda: len(app.frames()) == n + 1, 5) and app.get_text() == b'',
                    app.titles())
            app.post_cmd(R['ID_MDI_TAB_CLOSE']); time.sleep(.5); app.dismiss_boxes(vt.IDNO)

            # ---- reload from disk
            app.activate('t1.txt'); open(paths[0], 'wb').write(b'new text on disk\n')
            time.sleep(.5); app.dismiss_boxes(6)  # the outside change: Yes, reload; time.sleep(.5)
            cmd('ID_MDI_TAB_RELOAD', 1)
            s.check('Reload from Disk', app.get_text() == b'new text on disk\n', app.get_text())
            app.append_text(b'edit\n'); app.post_cmd(R['ID_MDI_TAB_RELOAD'])
            s.check('Reload of a changed tab asks; Cancel keeps the edit', answer(vt.IDCANCEL) and app.get_text().endswith(b'edit\n'))
            app.post_cmd(R['ID_MDI_TAB_RELOAD'])
            s.check('No drops the edit', answer(vt.IDNO) and app.get_text() == b'new text on disk\n', app.get_text())

            # ---- clone file
            before = set(os.listdir(ws)); app.activate('t2.txt'); cmd('ID_MDI_TAB_CLONE_FILE', 1.5)
            new = sorted(set(os.listdir(ws)) - before)
            s.check('Clone File makes a copy next to it and opens it', len(new) == 1 and new[0].startswith('t2_') and
                    open(os.path.join(ws, new[0])).read() == 'text of t2.txt\n' and new[0] in names(), (new, names()))
            if new:
                app.activate(new[0]); cmd('ID_MDI_TAB_CLOSE'); os.remove(os.path.join(ws, new[0]))

            # ---- rename file: VinaText's own Save dialog, the name typed in
            app.activate('t3.txt'); app.post_cmd(R['ID_MDI_TAB_RENAME'])
            dlg = wait(app.dialogs, 8)
            renamed = os.path.join(ws, 'renamed.txt')
            if dlg:
                edits = [c for c in kids(dlg[0]) if cls(c) == 'Edit' and visible(c)]
                if edits:
                    b = C.create_unicode_buffer(renamed); bufs.append(b)
                    send(edits[0], vt.WM_SETTEXT, 0, C.addressof(b)); time.sleep(.2)
                    send(dlg[0], vt.WM_COMMAND, vt.IDOK)
                wait(lambda: not app.dialogs(), 6)
            ok = wait(lambda: os.path.exists(renamed) and not os.path.exists(paths[2]), 5)
            s.check('Rename File renames it on disk and in the tab', ok and 'renamed.txt' in names() and 't3.txt' not in names(),
                    (os.listdir(ws), names()))
            if ok:
                app.activate('renamed.txt'); cmd('ID_MDI_TAB_CLOSE'); os.replace(renamed, paths[2])
            reopen_all()

            # ---- send to recycle bin: the question only
            app.activate('t5.txt'); app.post_cmd(R['ID_MDI_TAB_DELETE_FILE'])
            s.check('Send File to Recycle Bin asks; No keeps the file and the tab', answer(vt.IDNO) and os.path.exists(paths[4]) and
                    't5.txt' in names())

            # ---- tab groups: the editors of one group share a rectangle
            def groups():
                g = {}
                for f in app.frames():
                    e = app.editor(f) if txt(f).strip() else None
                    if not e: continue
                    r = vt.W.RECT(); u.GetWindowRect(H(e), C.byref(r))
                    g.setdefault((r.left, r.top, r.right, r.bottom), set()).add(txt(f).rstrip('*').strip())
                return g

            def group_of(name): return next((k for k, v in groups().items() if name in v), None)
            app.activate('t1.txt'); cmd('ID_MDI_TAB_NEW_VERTICAL_TAB', 1)
            g = groups()
            s.check('New Vertical Tab Group: t1 alone in a group on the right', len(g) == 2 and {'t1.txt'} in g.values() and
                    group_of('t1.txt')[0] > min(k[0] for k in g), g)
            app.activate('t2.txt'); cmd('ID_MDI_TAB_MOVE_NEXT_TAB', 1)
            s.check('Move To Next Tab Group', group_of('t2.txt') == group_of('t1.txt'), groups())
            app.activate('t2.txt'); cmd('ID_MDI_TAB_MOVE_PREVIOUS_TAB', 1)
            s.check('Move To Previous Tab Group', group_of('t2.txt') != group_of('t1.txt'), groups())
            app.activate('t1.txt'); cmd('ID_MDI_TAB_MOVE_ALL_PREVIOUS_TAB', 1)
            s.check('Move All To Previous Tab Group leaves one group', len(groups()) == 1, groups())
            app.activate('t3.txt'); cmd('ID_MDI_TAB_NEW_HORIZONTAL_TAB', 1)
            g = groups()
            s.check('New Horizontal Tab Group: t3 alone in a group below', len(g) == 2 and {'t3.txt'} in g.values() and
                    group_of('t3.txt')[1] > min(k[1] for k in g), g)
            app.activate('t3.txt'); cmd('ID_MDI_TAB_MOVE_ALL_PREVIOUS_TAB', 1)
            n = len(app.frames()); app.activate('t3.txt'); cmd(R['ID_MDI_TAB_NEW_FILE_VERTICAL_GROUP'], 1)
            g = groups()
            s.check('New File In New Tab Group', len(g) == 2 and any(len(v) == 1 and not (v & set(NAMES)) for v in g.values()), g)
            app.post_cmd(R['ID_MDI_TAB_CLOSE']); time.sleep(.5); app.dismiss_boxes(vt.IDNO)
            s.check('closing the last tab of a group removes the group', wait(lambda: len(groups()) == 1, 5), groups())

            # ---- manage open tabs
            app.post_cmd(R['ID_CURRENT_WINDOWS']); h = wait(app.dialogs, 6)
            s.check('Manage Open Tabs opens', bool(h))
            if h: send(h[0], vt.WM_COMMAND, vt.IDCANCEL); wait(lambda: not app.dialogs(), 4)

            # ---- workspace: reveal, bookmark, switches
            app.open_files([ws]); time.sleep(1.5)
            t = Tree(app)
            try:
                for name, target in (('ID_SWITCH_EPLORER_TO_ACTIVE_TAB', 't4.txt'), ('ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER', 't2.txt')):
                    app.activate(target); cmd(name, 1)
                    sel = wait(lambda: t.selected() if t.selected() and t.text(t.selected()) == target else None, 5)
                    s.check('%s selects the active file in the tree' % ('Workspace > Reveal Active File in Explorer' if 'SWITCH' in name
                            else 'Tab menu > Reveal in File Explorer Panel'), sel, t.text(t.selected()) if t.selected() else None)
            finally:
                t.close()
            book = os.path.join(vt.AD, 'path-book-mark.dat')
            app.activate('t4.txt')
            app.post_cmd(R['ID_MDI_TAB_BOOKMARK_FILE']); h = wait(app.dialogs, 6)
            if h: send(h[0], vt.WM_COMMAND, vt.IDOK); time.sleep(1)
            text = open(book, encoding='utf-8', errors='replace').read() if os.path.exists(book) else ''
            s.check('Bookmark This File writes the path to the bookmark list', paths[3].lower() in text.lower(), text[-200:])
            for h in app.dialogs(): send(h, vt.WM_COMMAND, vt.IDCANCEL); vt.post(h, vt.WM_CLOSE)
            wait(lambda: not app.dialogs(), 4)
            for name in ('ID_TOOLS_PREVIEW_MODE', 'ID_TOOLS_AUTOREFRESH'):
                a = checked(app, R[name]); cmd(name, .4); app.dismiss_boxes(vt.IDOK); b = checked(app, R[name])
                cmd(name, .4); app.dismiss_boxes(vt.IDOK); c = checked(app, R[name])
                s.check('Workspace > %s switches on and off' % name[9:], a != b and c == a, (a, b, c))

            # ---- move to new window: another VinaText opens the file
            before_pids = vinatext_pids()
            app.activate('t5.txt'); cmd('ID_MDI_TAB_MOVE_NEW_WINDOW', 3)
            new_pids = wait(lambda: vinatext_pids() - before_pids, 15)
            gone = wait(lambda: 't5.txt' not in names(), 5)
            other_has = False
            for pid in new_pids or ():
                mains = wait(lambda: [h for h in windows_of(pid) if u.GetMenu(H(h)) and visible(h)], 20) or []
                if mains:
                    other = vt.App.__new__(vt.App); other.main = mains[0]
                    other_has = bool(wait(lambda: any(txt(f).startswith('t5.txt') for f in other.frames()), 15))
                    vt.post(mains[0], vt.WM_CLOSE)
                end = time.time() + 20
                while time.time() < end and pid in vinatext_pids():
                    for h in windows_of(pid):
                        if cls(h) == '#32770': vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDNO)
                    time.sleep(.4)
                if pid in vinatext_pids():
                    subprocess.run(['taskkill', '/pid', str(pid), '/f'], capture_output=True)
            s.check('Move to New Window: a second VinaText opens the file, this one closes the tab', new_pids and gone and other_has,
                    (new_pids, gone, other_has))

            for name in ('Get Path String (all 7)', 'Copy File To Clipboard'):
                s.skip(name, 'uses the clipboard (tests never read or write it)')
            s.skip('Open File In Chrome / Edge / Firefox', 'starts a browser')
            s.skip('Reveal in Container Folder', 'opens Windows Explorer (another program)')

            s.check('VinaText answers', app.responsive())

            # ---- File > Exit
            app.post_cmd(ID_APP_EXIT)
            end = time.time() + 20
            while time.time() < end and app.alive():
                app.dismiss_boxes(vt.IDNO); time.sleep(.4)
            s.check('File > Exit closes VinaText', not app.alive())
        finally:
            code = app.close()
        s.check('VinaText exits cleanly', code == 0, code)
        s.check('no crash report', not iso.crash_reports(), iso.crash_reports())
    s.finish()


def windows_of(pid):
    """the top-level windows of a process (the VinaText this test started)"""
    found = []

    def enum(h, l):
        p = C.c_ulong(); u.GetWindowThreadProcessId(H(h), C.byref(p))
        if p.value == pid: found.append(h)
        return True
    u.EnumWindows(vt.CB(enum), 0)
    return found


if __name__ == '__main__':
    main()
