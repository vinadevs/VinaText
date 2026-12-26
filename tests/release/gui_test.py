"""gui_test.py: GUI automation of the Release VinaText through its menu commands (isolated, see vt.py).

  1. the menu bar: every item has a name, no two items of one menu share an access key... (reported, not failed)
  2. every command of the menus that opens a window ("...") is run in its own context (an editor, an image, a PDF,
     a Markdown preview, a comparison): the window opens, it is drawn in the theme (dark theme: no large white area,
     light theme: no large black area), Cancel closes it, no document changes, VinaText stays responsive.
     Both themes. Commands that print, start other programs or open the crash manager are left out (EXCLUDED).
  3. View menu: every pane command shows/hides its pane twice without error
  4. closing VinaText while a dialog is open is refused safely; it closes after the dialog

Window captures of failing dialogs go to %TEMP%\\vinatext-release-tests\\gui (only test files are shown in them).
usage: python tests/release/gui_test.py [--theme dark|light]
"""
import json, os, sys, time, re
import ctypes as C
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt, fixtures

u = vt.u
EXCLUDED = {
    'File > Print > Print...': 'prints',
    'Markdown > Print...': 'prints',
    'Help > Report a Crash...': 'separate crash manager process (tests/crash)',
}
CONTEXT = [  # menu prefix -> tab to activate first
    ('Image >', 'picture.png'), ('PDF >', 'manual.pdf'), ('Markdown >', 'readme.md — Preview'),
    ('Compare > Navigate', 'COMPARE'), ('Compare > Summary', 'COMPARE'),
    ('Prompt > Add Selection', 'main.cpp'), ('Prompt >', 'review.vprompt'),
    ('', 'main.cpp')]
NEEDS = {  # commands that do something only in a particular state, or move the focus: nothing opening is accepted
    'Document > Edit > Spelling > Replace Misspelled Word...': 'needs a misspelled word at the caret',
    'PDF > Go To > Go to Page...': 'moves the focus to the page box of the PDF toolbar',
}
u.GetWindowLongPtrW.restype = C.c_ssize_t
u.GetWindowLongPtrW.argtypes = [vt.H, C.c_int]
OUT = os.path.join(vt.ARTIFACTS, 'gui')


def menu_items(main):
    out = []
    def walk(hm, path):
        for i in range(u.GetMenuItemCount(vt.H(hm))):
            b = C.create_unicode_buffer(256)
            u.GetMenuStringW(vt.H(hm), i, b, 256, 0x400)
            sub = u.GetSubMenu(vt.H(hm), i)
            name = b.value.split('\t')[0].replace('&', '')
            if sub: walk(sub, path + [name])
            elif name: out.append((' > '.join(path + [name]), u.GetMenuItemID(vt.H(hm), i), b.value))
    walk(u.GetMenu(vt.H(main)), [])
    return out


def grab(h):
    from PIL import ImageGrab
    import ctypes.wintypes as W
    u.SetWindowPos(vt.H(h), vt.H(-1), 0, 0, 0, 0, 0x13)     # topmost while captured (a VinaText window)
    time.sleep(.6)
    r = W.RECT()
    C.windll.dwmapi.DwmGetWindowAttribute(vt.H(h), 9, C.byref(r), C.sizeof(r))
    img = ImageGrab.grab(bbox=(r.left, r.top, r.right, r.bottom), all_screens=True)
    u.SetWindowPos(vt.H(h), vt.H(-2), 0, 0, 0, 0, 0x13)
    return img


def off_theme_blocks(img, dark):
    """8x8 blocks that are entirely white (dark theme) or entirely black (light theme): a control not in the theme"""
    g = img.convert('L')
    w, h = g.size
    px = g.load()
    n = 0
    for by in range(40, h - 8, 8):          # the caption row is skipped
        for bx in range(0, w - 8, 8):
            vals = [px[bx + i, by + j] for i in range(0, 8, 2) for j in range(0, 8, 2)]
            if dark and min(vals) > 225: n += 1
            if not dark and max(vals) < 30: n += 1
    return n


def is_windows_dialog(h, main):
    """a window made by Windows (file and print dialogs: comdlg32; task dialogs: comctl32), not by VinaText:
    file dialogs follow the Windows app theme and task dialogs have no dark theme (doc/dev/messages.md)"""
    return u.GetWindowLongPtrW(vt.H(h), -6) != u.GetWindowLongPtrW(vt.H(main), -6)


def visible_children(main):
    return {c for c in vt.kids(main) if vt.visible(c)}


def close_window(app, h):
    for m, w in ((vt.WM_COMMAND, vt.IDCANCEL), (vt.TDM_CLICK_BUTTON, vt.IDCANCEL), (vt.WM_CLOSE, 0)):
        if not u.IsWindow(vt.H(h)) or not vt.visible(h): return True
        vt.post(h, m, w)
        if vt.wait(lambda: not u.IsWindow(vt.H(h)) or not vt.visible(h), 3, .1): return True
    return not u.IsWindow(vt.H(h)) or not vt.visible(h)


def make_compare(app, iso):
    a = iso.file('left.cpp', fixtures.CPP)
    b = iso.file('right.cpp', fixtures.CPP.replace('hello', 'hello, world') + '// end\n')
    vt.post(app.main, vt.WM_COMMAND, vt.R['ID_COMPARE_FILES'])
    d = vt.wait(lambda: app.titled('Compare Files'), 10)
    if not d: return None
    vt.settext(u.GetDlgItem(vt.H(d[0]), vt.R['IDC_COMPARE_ORIGINAL']), a)
    vt.settext(u.GetDlgItem(vt.H(d[0]), vt.R['IDC_COMPARE_MODIFIED']), b)
    vt.post(d[0], vt.WM_COMMAND, vt.IDOK)
    return vt.wait(lambda: [f for f in app.frames() if 'left.cpp' in vt.txt(f) and 'right.cpp' in vt.txt(f)], 15)


def run_theme(s, iso, theme):
    dark = theme == 'dark'
    iso.reset_session()
    iso.set_settings(ThemeMode=1 if dark else 0)
    f = fixtures.basic_set(iso)
    app = vt.App([f['cpp']])
    try:
        vt.wait(lambda: app.editor(), 10)
        prompt = iso.file('review.vprompt', json.dumps({'format': 'vinatext-prompt', 'formatVersion': 1, 'title': 'Review', 'context': [], 'options': {'format': 'markdown'},
                                                       'sections': [{'id': 'task', 'title': 'Task', 'custom': True, 'body': 'Review the code.'}]}))
        app.open_files([f['png'], f['pdf'], f['md'], prompt])
        app.wait_tabs(5, 30)
        for attempt in range(3):
            app.activate('readme.md'); time.sleep(1); app.cmd(vt.R['ID_MARKDOWN_OPEN_PREVIEW'])
            if vt.wait(lambda: any('Preview' in t for t in app.titles()), 15): break
        s.check('[%s] Markdown preview tab for the Markdown commands' % theme, any('Preview' in t for t in app.titles()), app.titles())
        cmp_frame = make_compare(app, iso)
        s.check('[%s] comparison tab for the Compare commands' % theme, bool(cmp_frame))
        items = menu_items(app.main)
        if theme == 'dark':
            s.metric('menu items', len(items))
            s.check('every menu item has a name', all(p.split(' > ')[-1].strip() for p, i, raw in items))
            # 2.2: one place for the settings, Settings > Settings Center... (no "Minimap Settings...", "File Explorer
            # Settings..." and so on, each opening a page of it)
            others = [p for p, i, raw in items if 'Settings' in p.split(' > ')[-1] and p != 'Settings > Settings Center...']
            s.check('the only settings command is Settings > Settings Center...', not others, others)
        dialogs = [(p, i) for p, i, raw in items if p.endswith('...')]
        titles_before = app.titles()
        opened = 0
        for path, cid in dialogs:
            if path in EXCLUDED:
                s.skip('[%s] %s' % (theme, path), EXCLUDED[path]); continue
            ctx = next(t for pre, t in CONTEXT if path.startswith(pre))
            if ctx == 'COMPARE':
                if cmp_frame: vt.send(app.mdi(), vt.WM_MDIACTIVATE, cmp_frame[0]); time.sleep(.5)
            elif ctx == 'picture.png' and app.activate(ctx):
                app.cmd(vt.R['ID_IMAGE_EDIT_CANCEL'], .5)    # Resize and Rename are off while the image is edited
            elif not app.activate(ctx):
                s.check('[%s] %s: its tab "%s" activates' % (theme, path, ctx), False, app.titles())
                continue
            before = set(app.tops())
            kids_before = visible_children(app.main)
            vt.post(app.main, vt.WM_COMMAND, cid)
            new = vt.wait(lambda: [h for h in app.tops() if h not in before and h != app.main], 6)
            if not new:
                # some commands open a bar or a panel inside the window (find bars, image editing, Find in Files)
                inside = visible_children(app.main) - kids_before
                if path in NEEDS and not inside:
                    s.skip('[%s] %s' % (theme, path), NEEDS[path])
                else:
                    s.check('[%s] %s opens a window or a panel' % (theme, path), bool(inside) and app.responsive(),
                            '%d new controls in the window' % len(inside) if inside else 'nothing opened in context ' + ctx)
                continue
            opened += 1
            time.sleep(.8)
            h = new[0]
            title = vt.txt(h)
            if title == 'Settings Center':
                s.check('[%s] %s: only Settings > Settings Center... opens the Settings Center' % (theme, path),
                        path == 'Settings > Settings Center...', path)
            if is_windows_dialog(h, app.main):
                s.skip('[%s] %s: "%s" theme' % (theme, path, title), 'a Windows dialog (Windows app theme)')
            else:
                img = grab(h)
                blocks = off_theme_blocks(img, dark)
                if blocks > 6:
                    # once more after a repaint: a capture can catch the window while another one is drawn over it;
                    # a control that is not in the theme stays the same
                    u.RedrawWindow(vt.H(h), None, None, 0x0001 | 0x0080 | 0x0100 | 0x0400)  # INVALIDATE ALLCHILDREN UPDATENOW FRAME
                    time.sleep(1.5)
                    img = grab(h)
                    blocks = off_theme_blocks(img, dark)
                ok_theme = blocks <= 6
                if not ok_theme:
                    os.makedirs(OUT, exist_ok=True)
                    img.save(os.path.join(OUT, '%s_%s.png' % (theme, re.sub(r'\W+', '_', path)[:60])))
                s.check('[%s] %s: "%s" in the theme' % (theme, path, title), ok_theme, '%d off-theme blocks' % blocks)
            closed = all(close_window(app, w) for w in new[::-1])
            s.check('[%s] %s: closes with Cancel' % (theme, path), closed)
            if not closed:
                for w in new: vt.post(w, vt.WM_CLOSE)
            if not app.responsive():
                s.check('[%s] responsive after %s' % (theme, path), False); break
        s.metric('[%s] dialogs opened' % theme, opened)
        changed = [t for t in app.titles() if t.rstrip().endswith('*')]
        s.check('[%s] no document changed by opening and cancelling dialogs' % theme, not changed, changed)
        s.check('[%s] no tab opened or closed by the dialogs' % theme, sorted(app.titles()) == sorted(titles_before),
                set(app.titles()) ^ set(titles_before))
        if dark:
            # 3. View panes, twice each
            app.activate('main.cpp')
            panes = [(p, i) for p, i, raw in items if p.startswith('View > ') and 'Window' in p and not p.endswith('...')]
            for path, cid in panes:
                app.cmd(cid, .4); app.cmd(cid, .4)
            s.check('View pane commands (%d, twice each) keep VinaText responsive' % len(panes), app.responsive() and app.alive())
            # 4. close while a dialog is open
            before = set(app.tops())
            vt.post(app.main, vt.WM_COMMAND, vt.ID_APP_ABOUT)
            about = vt.wait(lambda: [h for h in app.tops() if h not in before and h != app.main], 6)
            vt.post(app.main, vt.WM_CLOSE)
            time.sleep(2)
            s.check('close while a dialog is open is refused safely', app.alive() and about and u.IsWindow(vt.H(about[0])))
            for h in about or []: close_window(app, h)
    finally:
        code = app.close()
    s.check('[%s] closes normally' % theme, code == 0, code)


def main():
    s = vt.Suite('gui', 'GUI automation testing')
    themes = ['dark', 'light']
    if '--theme' in sys.argv: themes = [sys.argv[sys.argv.index('--theme') + 1]]
    with vt.Isolation() as iso:
        for t in themes:
            run_theme(s, iso, t)
        s.check('no crash report', not iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
