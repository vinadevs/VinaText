"""explorer_menu_test.py: File Explorer context menu "Open" for files, not folders (Release build).

The test instance reveals its active file in the File Explorer panel, opens the panel's context menu with
WM_CONTEXTMENU (keyboard style), reads the shown menu (MN_GETHMENU) and closes it with Escape: window messages to the
test instance only. Then the Open command opens a closed file again.
"""
import os, sys, time, tempfile, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'markdown'))
import app_test as T
from release_smoke import ReleaseApp, CID
from app_test import u, H, C, txt, cls, send, post, kids, check, results

WM_COMMAND, WM_CONTEXTMENU, WM_KEYDOWN, WM_CLOSE = 0x111, 0x7B, 0x100, 0x10
TVM_GETNEXTITEM, TVM_SELECTITEM, TVGN_CARET, TVGN_PARENT = 0x110A, 0x110B, 9, 3
MN_GETHMENU = 0x01E1
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
ID_REVEAL = None
for line in open(os.path.join(ROOT, 'src', 'Resource.h'), encoding='utf-8', errors='replace'):
    p = line.split()
    if len(p) >= 3 and p[0] == '#define':
        if p[1] == 'ID_MDI_TAB_LOCATE_IN_FILE_EXPLORER': ID_REVEAL = int(p[2])
        if p[1] == 'ID_TREEFILECTRL_OPEN_IN_VINATEXT': ID_OPEN = int(p[2])


def tree(app):
    t = [c for c in kids(app.main) if cls(c) == 'SysTreeView32' and u.IsWindowVisible(H(c))]
    return t[0] if t else None


def item_text(app, tv, item):
    """the text of a tree item (TVM_GETITEMW with a buffer in the test instance)"""
    import struct
    k = T.k
    if not app.hp: app.remote(b'')
    size = 48 + 520
    mem = k.VirtualAllocEx(H(app.hp), None, size, 0x3000, 0x04)
    tvi = struct.pack('<IIQIIQiiiiQ', 0x0001, 0, item, 0, 0, mem + 64, 260, 0, 0, 0, 0)   # TVIF_TEXT
    k.WriteProcessMemory(H(app.hp), H(mem), tvi, len(tvi), None)
    send(tv, 0x113E, 0, mem)   # TVM_GETITEMW
    buf = C.create_string_buffer(520)
    k.ReadProcessMemory(H(app.hp), H(mem + 64), buf, 520, None)
    k.VirtualFreeEx(H(app.hp), H(mem), 0, 0x8000)
    return buf.raw.decode('utf-16-le', 'ignore').split('\0')[0]


def shown_menu(app, tv):
    post(tv, WM_CONTEXTMENU, tv, -1)
    m = app.wait(lambda: [h for h in app.tops() if cls(h) == '#32768'], 5)
    if not m: return None
    hm = send(m[0], MN_GETHMENU)
    items = []
    for i in range(u.GetMenuItemCount(H(hm))):
        b = C.create_unicode_buffer(200); u.GetMenuStringW(H(hm), i, b, 200, 0x400)
        items.append((u.GetMenuItemID(H(hm), i), b.value))
        sub = u.GetSubMenu(H(hm), i)
        if sub and b.value == 'Termina&l':
            for j in range(u.GetMenuItemCount(H(sub))):
                c = C.create_unicode_buffer(200); u.GetMenuStringW(H(sub), j, c, 200, 0x400)
                items.append((u.GetMenuItemID(H(sub), j), 'Termina&l > ' + c.value))
    post(m[0], WM_KEYDOWN, 0x1B, 1)   # Escape
    app.wait(lambda: not [h for h in app.tops() if cls(h) == '#32768'], 5)
    return items


def main():
    # a visible folder: the panel does not list hidden ones such as AppData (where %TEMP% is)
    d = os.path.join(os.path.dirname(os.path.abspath(__file__)), '_explorer_fixture')
    shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    a = os.path.join(d, 'note.txt'); open(a, 'w').write('hello\n')
    app = ReleaseApp([a])
    try:
        send(app.main, WM_COMMAND, ID_REVEAL); time.sleep(1)
        tv = tree(app)
        check('File Explorer panel found', tv)
        sel = lambda: send(tv, TVM_GETNEXTITEM, TVGN_CARET, 0)
        if not app.wait(lambda: item_text(app, tv, sel()) == 'note.txt', 10):
            send(app.main, WM_COMMAND, ID_REVEAL)
            app.wait(lambda: item_text(app, tv, sel()) == 'note.txt', 10)
        item = sel()
        check('the file is selected in the panel', item_text(app, tv, item) == 'note.txt', item_text(app, tv, item))
        m = shown_menu(app, tv) or []
        names = [t for i, t in m]
        check('file: Open is the first item', m and m[0][0] == ID_OPEN and m[0][1] == '&Open\tEnter', str(names[:4]))
        term = [t.split(' > ', 1)[1].replace('&', '').split('	')[0] for i, t in m if t.startswith('Termina&l > ')]
        check('explorer Terminal submenu: no Command Prompt with ...', term and not any(t.startswith('Command Prompt with') for t in term)
              and 'Open Command Prompt Window' in term and 'Run Selected Path' in term, str(term))
        bar = u.GetMenu(H(app.main)); tm = None
        for i in range(u.GetMenuItemCount(H(bar))):
            b = C.create_unicode_buffer(200); u.GetMenuStringW(H(bar), i, b, 200, 0x400)
            if b.value == 'Termina&l': tm = u.GetSubMenu(H(bar), i)
        mt = []
        for i in range(u.GetMenuItemCount(H(tm)) if tm else 0):
            b = C.create_unicode_buffer(200); u.GetMenuStringW(H(tm), i, b, 200, 0x400); mt.append(b.value.replace('&', '').split('	')[0])
        check('menu bar Terminal: no Command Prompt with ...', len(mt) == 7 and not any(t.startswith('Command Prompt with') for t in mt), str(mt))
        check('file: Open with Default Application still there', any(t.startswith('Open w&ith Default') for t in names))
        keys = [t[t.index('&') + 1].lower() for t in names if '&' in t and ' > ' not in t]
        check('file menu mnemonics unique', len(keys) == len(set(keys)), str(names))
        parent = send(tv, TVM_GETNEXTITEM, TVGN_PARENT, item)
        send(tv, TVM_SELECTITEM, TVGN_CARET, parent); time.sleep(.5)
        m = shown_menu(app, tv) or []
        check('folder: no Open', m and not any(i == ID_OPEN for i, t in m), str([t for i, t in m][:6]))
        # the command: close the file, open it again from the panel
        fr = [f for f in app.frames() if txt(f) == 'note.txt']
        if fr:
            post(fr[0], WM_CLOSE)
            app.wait(lambda: not [f for f in app.frames() if txt(f) == 'note.txt'], 5)
        send(tv, TVM_SELECTITEM, TVGN_CARET, item); time.sleep(.3)
        post(tv, WM_COMMAND, ID_OPEN)
        back = app.wait(lambda: [f for f in app.frames() if txt(f) == 'note.txt'], 5)
        check('Open opens the file in a tab', back)
        check('application responsive', send(app.main, 0, 0, 0, 5000) is not None)
    finally:
        app.close(); shutil.rmtree(d, ignore_errors=True)
    failed = [r for r in results if not r[1]]
    print('\n%d passed, %d failed' % (len(results) - len(failed), len(failed)))
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
