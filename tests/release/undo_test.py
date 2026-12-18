"""undo_test.py: undo and redo in every kind of document tab, with the keys (Ctrl+Z, Ctrl+Y) and with the menu command.

Before each key, Document > Edit is "opened and closed" while Undo or Redo is not available: a command left disabled in the
closed menu made Windows ignore its shortcut. Also: the find boxes of the viewers undo their own text.
Keys are messages posted to VinaText's own windows, with Ctrl set in that thread's key state only (no simulated input); the
clipboard is not used.
"""
import ctypes as C
import os
import sys
import time
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'promptstudio'))
import fixtures  # noqa: E402
import vt  # noqa: E402
from vt import H, R, cls, kids, post, send, u, wait  # noqa: E402

UNDO, REDO = 0xE12B, 0xE12C
Z, Y, A = 0x5A, 0x59, 0x41
WM_KEYDOWN, WM_INITMENUPOPUP, WM_UNINITMENUPOPUP, WM_COMMAND, EM_REPLACESEL, EM_GETSEL = 0x100, 0x117, 0x125, 0x111, 0xC2, 0xB0


def focus(app):
    b = C.create_string_buffer(72)
    C.memmove(b, (72).to_bytes(4, 'little'), 4)
    u.GetGUIThreadInfo(u.GetWindowThreadProcessId(H(app.main), None), b)
    return int.from_bytes(b.raw[16:24], 'little')


def key(app, vk):
    """Ctrl + a key, through VinaText's message loop"""
    tid, me, h = u.GetWindowThreadProcessId(H(app.main), None), vt.k.GetCurrentThreadId(), focus(app)
    u.AttachThreadInput(me, tid, 1)
    try:
        old = C.create_string_buffer(256)
        u.GetKeyboardState(old)
        new = C.create_string_buffer(old.raw, 256)
        new[0x11] = new[0xA2] = b'\x80'
        u.SetKeyboardState(new)
        post(h, WM_KEYDOWN, vk, 1)
        time.sleep(.3)
        send(app.main, 0)
        u.SetKeyboardState(old)
    finally:
        u.AttachThreadInput(me, tid, 0)
    time.sleep(.2)


def popup_of(menu, command):
    """the popup that holds a command, and its parents: [(popup, index), ...]"""
    for i in range(u.GetMenuItemCount(H(menu))):
        s = u.GetSubMenu(H(menu), i)
        if s:
            r = popup_of(s, command)
            if r is not None: return [(s, i)] + r
        elif u.GetMenuItemID(H(menu), i) == command: return []


def grey(app): return [bool(u.GetMenuState(H(u.GetMenu(H(app.main))), i, 0) & 3) for i in (UNDO, REDO)]


def open_close_menu(app):
    """what Windows sends when the menu is opened and closed; the state of Undo and Redo while it was open"""
    path = popup_of(u.GetMenu(H(app.main)), UNDO)
    for s, i in path: send(app.main, WM_INITMENUPOPUP, s, i)
    r = grey(app)
    for s, i in reversed(path): send(app.main, WM_UNINITMENUPOPUP, s, 0)
    return r


def cycle(s, app, name, change, state):
    """change; undo and redo with the keys, then with the command; the menu shows the right state each time"""
    before = state()
    s.check('%s: nothing to undo: the menu shows it' % name, open_close_menu(app)[0])
    change()
    wait(lambda: state() != before, 10)
    after = state()
    s.check('%s: changed' % name, after != before, (before, after))
    s.check('%s: the menu offers Undo, not Redo' % name, open_close_menu(app) == [False, True])
    key(app, Z); s.check('%s: Ctrl+Z' % name, wait(lambda: state() == before, 5), state())
    s.check('%s: the menu offers Redo, not Undo' % name, open_close_menu(app) == [True, False])
    key(app, Y); s.check('%s: Ctrl+Y' % name, wait(lambda: state() == after, 5), state())
    key(app, Z); s.check('%s: Ctrl+Z again' % name, wait(lambda: state() == before, 5), state())
    app.post_cmd(REDO); s.check('%s: the Redo command' % name, wait(lambda: state() == after, 5), state())
    app.post_cmd(UNDO); s.check('%s: the Undo command' % name, wait(lambda: state() == before, 5), state())


def find_box(s, app, name, find):
    """Ctrl+A and Ctrl+Z in the find box work on its text, not on the document"""
    app.post_cmd(R[find])
    if not s.check('%s: the find box has the keyboard' % name, wait(lambda: cls(focus(app) or 0) == 'Edit', 10), cls(focus(app) or 0)): return
    h = focus(app)
    open_close_menu(app)
    t = C.create_unicode_buffer('needle')
    send(h, EM_REPLACESEL, 1, C.cast(t, C.c_void_p).value); time.sleep(.4)
    key(app, A); n = send(h, EM_GETSEL)
    s.check('%s: Ctrl+A selects the text of the find box' % name, vt.gettext(h) == 'needle' and n == 6 << 16, (vt.gettext(h), n))
    key(app, Z)
    s.check('%s: Ctrl+Z in the find box' % name, vt.gettext(h) == '', vt.gettext(h))


def docx(path):
    with zipfile.ZipFile(path, 'w') as z:
        z.writestr('[Content_Types].xml', '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Override PartName="/word/document.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/></Types>')
        z.writestr('_rels/.rels', '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="r1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="word/document.xml"/></Relationships>')
        z.writestr('word/document.xml', '<w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"><w:body><w:p><w:r><w:t>Hello</w:t></w:r></w:p></w:body></w:document>')
    return path


def main():
    from app_test import Q, Tab, atom_query, sample
    s = vt.Suite('undo', 'functional')
    with vt.Isolation() as iso:
        f = fixtures.basic_set(iso)
        prompt = iso.file('a.vprompt', sample())
        word = docx(iso.file('a.docx'))
        arc = iso.file('a.zip')
        with zipfile.ZipFile(arc, 'w') as z: z.writestr('in.txt', 'inside')
        app = vt.App([f['cpp']])
        app.open_files([prompt, f['png'], f['pdf'], word, arc]); time.sleep(3)
        try:
            app.activate('main.cpp'); time.sleep(.5)
            cycle(s, app, 'text', lambda: app.append_text(b'hello'), app.get_text)

            app.activate('a.vprompt'); time.sleep(.8)
            t = Tab(app); t.ready()
            atom_query(t.view, Q, 21, 'notes'); time.sleep(.3)
            s.check('prompt: a field has the keyboard', cls(focus(app)) == 'Edit', cls(focus(app)))
            cycle(s, app, 'prompt, typed in a field', lambda: t.type('notes', 'some notes'), lambda: t.q(16))
            t.row(0); send(t.q(23, 0), 7)
            cycle(s, app, 'prompt, section added', lambda: t.run('ADD_SECTION'), lambda: t.q(16))

            # image: the edit panel has its own undo; applied edits are undone in the document
            app.activate('picture.png'); time.sleep(.8)
            app.post_cmd(R['ID_IMAGE_ADJUST'])
            sliders = wait(lambda: [h for h in kids(app.active_frame()) if cls(h) == 'msctls_trackbar32' and vt.visible(h)], 10) or []
            if s.check('image: the edit panel opens', bool(sliders)):
                def slide(v):
                    send(sliders[0], 0x405, 1, v)                                   # TBM_SETPOS, then what dragging sends
                    for code in (5, 8): send(u.GetParent(H(sliders[0])), 0x114, code | (v & 0xFFFF) << 16, sliders[0])
                start = send(sliders[0], 0x400)
                u.GetParent.restype = H
                cycle(s, app, 'image, edit panel', lambda: slide(start + 30), lambda: send(sliders[0], 0x400))
                slide(start + 30); time.sleep(.3)
                app.post_cmd(R['ID_IMAGE_EDIT_APPLY'])
                starred = lambda: '*' in vt.txt(app.active_frame())
                s.check('image: the edit is applied', wait(starred, 10), vt.txt(app.active_frame()))
                key(app, Z); s.check('image, applied edit: Ctrl+Z', wait(lambda: not starred(), 5))
                cycle(s, app, 'image, applied edit (redo)', lambda: key(app, Y), starred)

            for name, find in (('manual.pdf', 'ID_QUICK_SEARCH'), ('a.docx', 'ID_QUICK_SEARCH'), ('a.zip', 'ID_QUICK_SEARCH')):
                app.activate(name); time.sleep(1)
                s.check('%s: read-only, no undo or redo' % name, open_close_menu(app) == [True, True])
                find_box(s, app, name, find)
            # the preview of Markdown and the comparison of two tabs
            app.open_files([f['md'], f['txt']]); wait(lambda: app.activate('readme.md'), 10); time.sleep(.5)
            old = set(app.frames())
            app.post_cmd(R['ID_MARKDOWN_OPEN_PREVIEW'])
            new = wait(lambda: [h for h in app.frames() if h not in old], 15) or []
            time.sleep(6)
            if new:
                send(app.mdi(), 0x222, new[0]); time.sleep(.5)                          # WM_MDIACTIVATE
                s.check('Markdown preview: read-only, no undo or redo', open_close_menu(app) == [True, True])
                find_box(s, app, 'Markdown preview', 'ID_MARKDOWN_FIND')
            else: s.skip('Markdown preview', 'the preview did not open')
            app.activate('notes.txt'); time.sleep(.4); app.cmd(R['ID_COMPARE_SELECT_FOR_COMPARE'], .4)
            app.activate('main.cpp'); time.sleep(.4); app.cmd(R['ID_COMPARE_WITH_SELECTED'], .4)
            if s.check('comparison opens', wait(lambda: '\u2194' in vt.txt(app.active_frame()), 10), vt.txt(app.active_frame())):
                time.sleep(1)
                s.check('comparison: read-only, no undo or redo', open_close_menu(app) == [True, True])
                find_box(s, app, 'comparison', 'ID_QUICK_SEARCH')
            s.check('no command is left disabled in the closed menu', grey(app) == [False, False])
        finally:
            for d in app.dialogs(): print('open dialog:', vt.txt(d))
            s.check('VinaText closes', app.close() == 0)
    return s.finish()


if __name__ == '__main__':
    sys.exit(main())
