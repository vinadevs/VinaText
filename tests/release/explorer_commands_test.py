"""explorer_commands_test.py: the File Explorer shortcut menu, each command sent to the tree and checked on disk and in the tree.

New File and New Folder (created, then named in the tree's own label box), Rename (on disk; an open tab is closed first), Move to
Recycle Bin (the question; No keeps the file: the test never fills the Recycle Bin), Open All Files in Folder, Close File,
Expand All, Collapse All, Collapse Containing Folder, Go to Parent Folder (the selection moves up), Show This Folder Only,
Back to Desktop, Remove from
Explorer (an added workspace folder), Filter by Extension, Go to Path, Bookmark Path, List All Files and List All Folders (the
Path Search Results list: the entries of the folder itself), Find Files, Find Text and Replace Text in the folder (their panels open on the folder), Save
Active File Here (VinaText's Save dialog opens in that folder; the name typed into it), Use as Autocomplete Word List.
Not run: Open with Default Application, Terminal, Run Selected Path, Open Recycle Bin, Show in Windows Explorer, Windows Context
Menu and Properties start other programs or shell windows; Copy Path, Cut, Copy and Paste of one file use the clipboard.
Window messages only (tree-view messages, WM_COMMAND, WM_SETTEXT to VinaText's own edit boxes).
"""
import ctypes as C
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vt  # noqa: E402
from vt import H, R, cls, kids, send, txt, u, visible, wait  # noqa: E402
from explorer_tree_test import Tree  # noqa: E402

TVM_GETEDITCONTROL, TVM_ENDEDITLABELNOW, TVM_GETCOUNT = 0x110F, 0x1116, 0x1105
LVM_GETITEMCOUNT = 0x1004


def main():
    s = vt.Suite('explorer_commands', 'functional')
    with vt.Isolation() as iso:
        ws = os.path.join(iso.fixtures, 'ws')
        for d in ('Alpha/Inner/Deep', 'Beta', 'Gamma'):
            os.makedirs(os.path.join(ws, d))
        files = ('Alpha/a.txt', 'Alpha/Inner/i.txt', 'Alpha/Inner/Deep/d.txt', 'Beta/b1.txt', 'Beta/b2.md', 'Gamma/g.txt',
                 'root.txt', 'words.txt')
        for f in files:
            open(os.path.join(ws, f), 'w').write('text of %s\n' % f if f != 'words.txt' else 'zephyrine\nquixotical\n')
        added = os.path.join(iso.fixtures, 'added')
        os.makedirs(added)
        open(os.path.join(added, 'x.txt'), 'w').write('x\n')
        P = lambda *a: os.path.join(ws, *a)
        bufs = []

        app = vt.App([iso.file('start.txt', 'start\n')])
        t = None
        try:
            app.open_files([ws]); time.sleep(1.5)
            app.open_files([added]); time.sleep(1.5)
            t = Tree(app)
            if not s.check('the workspace is in the tree', t.h and wait(lambda: t.find(ws), 10)): return s.finish()

            def tcmd(name, pause=.6):
                vt.post(t.h, vt.WM_COMMAND, R[name]); time.sleep(pause)

            def item(*path):
                return wait(lambda: t.find(ws, *path), 6)

            def pick(*path):
                it = item(*path)
                if it: t.select(it); time.sleep(.2)
                return it

            def label(name):
                """types a name into the tree's label box and ends the edit"""
                e = wait(lambda: send(t.h, TVM_GETEDITCONTROL) or None, 5)
                if not e: return False
                b = C.create_unicode_buffer(name); bufs.append(b)
                send(e, vt.WM_SETTEXT, 0, C.addressof(b)); time.sleep(.1)
                send(t.h, TVM_ENDEDITLABELNOW, 0); time.sleep(.6)
                return True

            def dialog_with_text(value, t_=6):
                h = wait(app.dialogs, t_)
                if not h: return False
                edits = [c for c in kids(h[0]) if cls(c) == 'Edit' and visible(c)]
                if not edits:
                    send(h[0], vt.WM_COMMAND, vt.IDCANCEL); return False
                b = C.create_unicode_buffer(value); bufs.append(b)
                send(edits[0], vt.WM_SETTEXT, 0, C.addressof(b)); time.sleep(.2)
                send(h[0], vt.WM_COMMAND, vt.IDOK)
                wait(lambda: not app.dialogs(), 5)
                return True

            def close_boxes():
                for h in app.dialogs():
                    vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDOK); send(h, vt.WM_COMMAND, vt.IDCANCEL)
                wait(lambda: not app.dialogs(), 4)

            # ---- new file and new folder, named in the label box
            t.expand(ws); pick('Alpha'); before = set(os.listdir(P('Alpha')))
            tcmd('ID_TREEFILECTRL_CREATEFILE')
            made = set(os.listdir(P('Alpha'))) - before
            s.check('New File creates a file in the selected folder', len(made) == 1, made)
            s.check('... and opens its name for editing', label('made.txt'))
            s.check('the typed name is the name on disk and in the tree', wait(lambda: os.path.exists(P('Alpha', 'made.txt')), 4) and
                    item('Alpha', 'made.txt') and not any(os.path.exists(P('Alpha', m)) for m in made if m != 'made.txt'),
                    os.listdir(P('Alpha')))
            pick('Alpha'); before = set(os.listdir(P('Alpha')))
            tcmd('ID_TREEFILECTRL_CREATEFOLDER')
            made = set(os.listdir(P('Alpha'))) - before
            s.check('New Folder creates a folder', len(made) == 1 and os.path.isdir(P('Alpha', list(made)[0])) if made else False, made)
            label('NewDir')
            s.check('the new folder gets the typed name', wait(lambda: os.path.isdir(P('Alpha', 'NewDir')), 4) and
                    item('Alpha', 'NewDir'), os.listdir(P('Alpha')))

            # ---- rename a file that is open in a tab
            app.open_files([P('Gamma', 'g.txt')]); wait(lambda: any(x.startswith('g.txt') for x in app.titles()), 6)
            t.expand(ws, 'Gamma'); pick('Gamma', 'g.txt')
            tcmd('ID_TREEFILECTRL_RENAME'); label('g2.txt')
            ok = wait(lambda: os.path.exists(P('Gamma', 'g2.txt')) and not os.path.exists(P('Gamma', 'g.txt')), 4)
            s.check('Rename renames the file on disk and in the tree', ok and item('Gamma', 'g2.txt'), os.listdir(P('Gamma')))
            s.check('... the open tab is closed first, so nothing holds the file (by design)',
                    not any(x.startswith(('g.txt', 'g2.txt')) for x in app.titles()), app.titles())

            # ---- move to recycle bin: the question only
            pick('Gamma', 'g2.txt'); tcmd('ID_TREEFILECTRL_DELETE')
            h = wait(app.dialogs, 5)
            if h: vt.post(h[0], vt.TDM_CLICK_BUTTON, vt.IDNO); send(h[0], vt.WM_COMMAND, vt.IDNO)
            wait(lambda: not app.dialogs(), 5)
            s.check('Move to Recycle Bin asks; No keeps the file', h and os.path.exists(P('Gamma', 'g2.txt')) and item('Gamma', 'g2.txt'))

            # ---- open all, close
            pick('Beta'); tcmd('ID_TREEFILECTRL_OPEN_ALL_BY_VINATEXT', 1.5)
            s.check('Open All Files in Folder opens each file', wait(lambda: all(any(x.startswith(n) for x in app.titles())
                                                                               for n in ('b1.txt', 'b2.md')), 8), app.titles())
            t.expand(ws, 'Beta'); pick('Beta', 'b1.txt'); tcmd('ID_TREEFILECTRL_CLOSE')
            s.check('Close File closes its tab', wait(lambda: not any(x.startswith('b1.txt') for x in app.titles()), 4) and
                    any(x.startswith('b2.md') for x in app.titles()), app.titles())

            # ---- expand and collapse
            root = item(); t.select(root)
            tcmd('ID_TREEFILECTRL_EXPAND_ALL', 1.5)
            deep = item('Alpha', 'Inner', 'Deep')
            s.check('Expand All Subfolders', deep and t.expanded(item('Alpha', 'Inner')) and t.expanded(deep) and
                    t.expanded(item('Beta')))
            t.select(item('Alpha', 'Inner', 'Deep', 'd.txt')); tcmd('ID_TREEFILECTRL_COLLAPSE_PARENT')
            s.check('Collapse Containing Folder', not t.expanded(item('Alpha', 'Inner', 'Deep')) and t.expanded(item('Alpha', 'Inner')))
            t.select(root); tcmd('ID_TREEFILECTRL_COLLAPSE_ALL', 1)
            s.check('Collapse All Subfolders', not t.expanded(item('Alpha')) and not t.expanded(item('Beta')))

            # ---- filter by extension
            t.expand(ws, 'Beta')
            pick('Beta'); tcmd('ID_TREEFILECTRL_FILENAME_FILTER', .3)
            dialog_with_text('*.md'); time.sleep(1)
            t.expand(ws, 'Beta')
            names = t.names(ws, 'Beta')
            s.check('Filter by Extension shows only the matching files', 'b2.md' in names and 'b1.txt' not in names, names)
            pick('Beta'); tcmd('ID_TREEFILECTRL_FILENAME_FILTER', .3)
            dialog_with_text('*.*'); time.sleep(1)
            t.expand(ws, 'Beta')
            s.check('Filter *.* shows every file again', 'b1.txt' in t.names(ws, 'Beta'), t.names(ws, 'Beta'))

            # ---- go to path
            tcmd('ID_TREEFILECTRL_SETSELECTEDPATH', .3)
            dialog_with_text(P('Alpha', 'Inner', 'i.txt')); time.sleep(1)
            sel = t.selected()
            s.check('Go to Path selects the path in the tree', sel and t.text(sel) == 'i.txt', t.text(sel) if sel else None)

            # ---- bookmark path
            book = os.path.join(vt.AD, 'path-book-mark.dat')
            pick('Alpha', 'a.txt'); tcmd('ID_TREEFILECTRL_BOOKMARKPATH', .3)
            h = wait(app.dialogs, 6)
            if h: send(h[0], vt.WM_COMMAND, vt.IDOK); time.sleep(1)
            close_boxes()
            text = open(book, encoding='utf-8', errors='replace').read() if os.path.exists(book) else ''
            s.check('Bookmark Path adds the path to the bookmark list', P('Alpha', 'a.txt').lower() in text.lower(), text[-200:])

            # ---- list all files and folders: the Path Search Results list
            def path_results():
                panes = [h for h in kids(app.main) if txt(h) == 'Path Result Window']
                lists = [c for p in panes for c in kids(p) if cls(c) == 'SysListView32']
                return send(lists[0], LVM_GETITEMCOUNT) if lists else None
            disk_files = len([e for e in os.listdir(ws) if os.path.isfile(P(e))])   # the folder itself, not its subfolders
            disk_dirs = len([e for e in os.listdir(ws) if os.path.isdir(P(e))])
            t.select(item()); tcmd('ID_TREEFILECTRL_LIST_ALL_FILE', 1.5)
            n = path_results()
            s.check('List All Files lists the files of the folder', n == disk_files, (n, disk_files))
            t.select(item()); tcmd('ID_TREEFILECTRL_LIST_ALL_FOLDER', 1.5)
            n = path_results()
            s.check('List All Folders lists the folders of the folder', n == disk_dirs, (n, disk_dirs))

            # ---- search panels open on the folder
            def search_scope_texts():
                panes = [h for h in kids(app.main) if txt(h) == 'Search Text Window']
                return [vt.gettext(c) for p in panes for c in kids(p) if cls(c) == 'Edit'] if panes else []
            for name, label_ in (('ID_TREEFILECTRL_SEARCH_ON_FOLDER', 'Find Text'), ('ID_TREEFILECTRL_REPLACE_ON_FOLDER', 'Replace Text')):
                pick('Alpha'); tcmd(name, 1)
                shown = any(visible(h) for h in kids(app.main) if txt(h) == 'Search Text Window')
                s.check('Search in Folder > %s opens the search panel on the folder' % label_,
                        shown and any(P('Alpha').lower() in x.lower() for x in search_scope_texts()), search_scope_texts()[:6])
            tops = set(app.tops())
            pick('Alpha'); tcmd('ID_TREEFILECTRL_SEARCH_FILES', 1)
            new = [h for h in app.tops() if h not in tops] + [h for h in kids(app.main) if visible(h) and 'Find' in txt(h)]
            s.check('Search in Folder > Find Files opens the file search', bool(new), [txt(h) for h in new][:4])
            for h in [h for h in app.tops() if h not in tops]:
                vt.post(h, vt.WM_CLOSE)
            time.sleep(.5)

            # ---- save the active file here
            app.activate('start.txt')
            pick('Beta'); tcmd('ID_TREEFILECTRL_FILE_SAVE_AS', .3)
            target = P('Beta', 'saved-here.txt')
            h = wait(app.dialogs, 8)
            if h:
                edits = [c for c in kids(h[0]) if cls(c) == 'Edit' and visible(c)]
                b = C.create_unicode_buffer('saved-here.txt'); bufs.append(b)
                if edits: send(edits[0], vt.WM_SETTEXT, 0, C.addressof(b)); time.sleep(.2)
                send(h[0], vt.WM_COMMAND, vt.IDOK)
                wait(lambda: not app.dialogs(), 6)
            s.check('Save Active File Here saves it in the selected folder', wait(lambda: os.path.exists(target), 5) and
                    open(target).read() == 'start\n', os.listdir(P('Beta')))

            # ---- autocomplete word list
            log = os.path.join(iso.work, 'logs', 'vinatext.log')
            n = os.path.getsize(log) if os.path.exists(log) else 0
            pick('words.txt'); tcmd('ID_TREEFILECTRL_LOAD_AUTOCOMPLETE', .5)
            said = wait(lambda: 'Editor.AutoComplete.LoadedFile' in open(log, encoding='utf-8', errors='replace').read()[n:], 5)
            s.check('Use as Autocomplete Word List loads the file (VinaText says so)', said)
            close_boxes()

            # ---- show this folder only, parent folder, desktop, remove an added folder
            t.expand(ws); t.expand(ws, 'Alpha'); t.expand(ws, 'Alpha', 'Inner'); t.expand(ws, 'Alpha', 'Inner', 'Deep')
            pick('Alpha', 'Inner', 'Deep', 'd.txt'); tcmd('ID_TREEFILECTRL_UPONELEVEL', .5)
            sel = t.selected()
            s.check('Go to Parent Folder selects the containing folder', sel and t.text(sel) == 'Deep', t.text(sel) if sel else None)
            pick('Alpha'); tcmd('ID_TREEFILECTRL_SETROOTFOLDER', 1.5)
            tops_ = [t.text(c) for c in t.children(0)]
            s.check('Show This Folder Only makes it the root', any(x.lower().endswith('alpha') for x in tops_) and
                    not any(x == ws for x in tops_), tops_)
            app.open_files([added]); time.sleep(1.5)
            a = wait(lambda: t.find(added), 6)
            if a:
                t.select(a); tcmd('ID_TREEFILECTRL_REMOVE_FOLDER', 1)
                s.check('Remove from Explorer takes the added folder off the tree, not off the disk',
                        not t.find(added) and os.path.isdir(added))
            else:
                s.check('the added folder is in the tree', False, [t.text(c) for c in t.children(0)])
            tcmd('ID_TREEFILECTRL_BACK_TO_ORIGINAL', 2)
            tops_ = [t.text(c) for c in t.children(0)]
            s.check('Back to Desktop shows the desktop again', tops_ and not any(x == ws for x in tops_), tops_[:6])

            for name, why in (('Open with Default Application', 'starts another program'),
                              ('Terminal (6 commands) and Run Selected Path', 'start a console or the file'),
                              ('Open Recycle Bin, Show in Windows Explorer', 'open Windows Explorer'),
                              ('Windows Context Menu, Properties', 'shell windows of Windows'),
                              ('Copy Path (6 commands)', 'uses the clipboard (tests never read or write it)'),
                              ('Cut, Copy and Paste of a file', 'one file is put on the clipboard')):
                s.skip(name, why)
            s.check('VinaText answers', app.responsive())
        finally:
            if t: t.close()
            code = app.close()
        s.check('VinaText closes cleanly', code == 0, code)
        s.check('no crash report', not iso.crash_reports(), iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
