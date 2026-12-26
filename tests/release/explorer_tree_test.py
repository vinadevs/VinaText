"""explorer_tree_test.py: the File Explorer tree follows the disk (Release build, isolated, see vt.py).

  E1  files and folders made, deleted or renamed by another program appear in the tree on their own; the expanded
      folders stay expanded (2.1: the tree did not follow outside changes)
  E2  a burst of outside changes (300 files) is shown, and VinaText is idle again afterwards
  E3  Refresh keeps the tree as it was: expanded folders, the selected item, the scroll position and the added
      workspace folders (2.1: Refresh collapsed the tree and dropped the added folders)
  E4  a folder below an expanded one can be renamed and deleted by another program: VinaText holds no folder open
      inside the workspace (2.1: Explorer asked for administrator permission to delete such a folder)
  E5  deleting from outside the expanded folders that hold the file shown in the preview tab: VinaText stays idle and
      responsive, also while it asks about the deleted file (2.1: it spun at 100% CPU and looked frozen)
  E7  type-ahead: a letter key selects the next item whose name starts with it (2.1: only letters without a Ctrl
      shortcut in the tree, such as A, did)
  E6  VinaText closes cleanly afterwards: exit code 0, no crash dump (2.1: a build mixing two layouts of the tree
      control crashed on exit)

The tree is read with tree-view messages (its item texts with memory in VinaText's process); the disk is changed with
ordinary file operations, as another program would.

usage: python tests/release/explorer_tree_test.py
"""
import os, sys, time, shutil
import ctypes as C
import ctypes.wintypes as W
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt
from vt import H, R, cls, kids, send, post, wait

TVM_EXPAND, TVM_GETNEXTITEM, TVM_SELECTITEM, TVM_GETITEMSTATE, TVM_GETITEMW = 0x1102, 0x110A, 0x110B, 0x1127, 0x113E
TVM_SETITEMW = 0x113F
TVGN_ROOT, TVGN_NEXT, TVGN_CHILD, TVGN_FIRSTVISIBLE, TVGN_CARET = 0, 1, 4, 5, 9
TVE_EXPAND, TVIS_EXPANDED = 2, 0x20
WM_SETFOCUS = 0x07
WM_KEYDOWN = 0x100


class Tree:
    """the File Explorer tree of one VinaText"""
    def __init__(self, app):
        self.app = app
        trees = wait(lambda: [c for c in kids(app.main) if cls(c) == 'SysTreeView32' and vt.visible(c)], 15)
        self.h = trees[0] if trees else None
        self.mem = app.alloc(4096)

    def close(self):
        if self.mem: self.app.free(self.mem); self.mem = None

    def nxt(self, item, code): return send(self.h, TVM_GETNEXTITEM, code, item or 0) or 0

    def text(self, item):
        # TVITEMW (x64): mask, hItem, state, stateMask, pszText, cchTextMax, ...
        b = (1).to_bytes(8, 'little') + item.to_bytes(8, 'little') + bytes(8) + (self.mem + 1024).to_bytes(8, 'little') \
            + (1000).to_bytes(4, 'little') + bytes(40)
        self.app.write(self.mem, b)
        send(self.h, TVM_GETITEMW, 0, self.mem)
        return self.app.read(self.mem + 1024, 2000).decode('utf-16-le', 'replace').split('\0')[0]

    def set_text(self, item, s):
        """the label shown for an item (TVM_SETITEMW): nothing on disk changes"""
        self.app.write(self.mem + 1024, (s + '\0').encode('utf-16-le'))
        b = (1).to_bytes(8, 'little') + item.to_bytes(8, 'little') + bytes(8) + (self.mem + 1024).to_bytes(8, 'little') \
            + (len(s) + 1).to_bytes(4, 'little') + bytes(40)
        self.app.write(self.mem, b)
        return send(self.h, TVM_SETITEMW, 0, self.mem)

    def expanded(self, item): return bool((send(self.h, TVM_GETITEMSTATE, item, TVIS_EXPANDED) or 0) & TVIS_EXPANDED)

    def children(self, item):
        r, c = [], self.nxt(item, TVGN_CHILD) if item else self.nxt(0, TVGN_ROOT)
        while c: r.append(c); c = self.nxt(c, TVGN_NEXT)
        return r

    def find(self, *names):
        """the item at names (the first one is a top item: the workspace folder shows its full path)"""
        item = 0
        for n in names:
            item = next((c for c in self.children(item) if self.text(c).lower() == n.lower()), 0)
            if not item: return 0
        return item

    def names(self, *path):
        item = self.find(*path)
        return sorted(self.text(c) for c in self.children(item)) if item else None

    def expand(self, *path):
        item = self.find(*path)
        if item: send(self.h, TVM_EXPAND, TVE_EXPAND, item); time.sleep(.2)
        return item

    def select(self, item): send(self.h, TVM_SELECTITEM, TVGN_CARET, item)
    def selected(self): return self.nxt(0, TVGN_CARET)
    def first_visible(self): return self.nxt(0, TVGN_FIRSTVISIBLE)
    def refresh(self): send(self.h, vt.WM_COMMAND, R['ID_TREEFILECTRL_REFRESH']); time.sleep(.5)

    def state(self):
        """every shown item as a path of names, with its expanded state: what the user sees"""
        r = []
        def walk(item, prefix):
            for c in self.children(item):
                p = prefix + (self.text(c),)
                r.append((p, self.expanded(c)))
                if self.expanded(c): walk(c, p)
        walk(0, ())
        return r


def cpu_seconds(app):
    """user + kernel time of VinaText so far"""
    t = [W.FILETIME() for _ in range(4)]
    C.windll.kernel32.GetProcessTimes(H(app.hp), *[C.byref(x) for x in t])
    return sum((x.dwHighDateTime << 32 | x.dwLowDateTime) for x in t[2:]) / 1e7


def idle(app, seconds=3.0):
    c0 = cpu_seconds(app); time.sleep(seconds); return round(cpu_seconds(app) - c0, 3)


def main():
    s = vt.Suite('explorer_tree', 'regression')
    with vt.Isolation(settings={'EnablePreviewFile': 1}) as iso:
        ws = os.path.join(iso.fixtures, 'ws')
        for d in ('Alpha/Inner/Deep', 'Beta', 'Gamma', 'Top/Mid/Leaf', 'Other/Sub'):
            os.makedirs(os.path.join(ws, d))
        for f in ('Alpha/a.txt', 'Alpha/Inner/i.txt', 'Beta/b.txt', 'Gamma/g.txt', 'root.txt', 'Top/Mid/Leaf/doc.txt', 'Other/Sub/o.txt'):
            open(os.path.join(ws, f), 'w').write('text of %s\n' % f)
        added = os.path.join(iso.fixtures, 'added')
        os.makedirs(os.path.join(added, 'Sub'))
        open(os.path.join(added, 'Sub', 's.txt'), 'w').write('s\n')

        app = vt.App([iso.file('start.txt', 'start\n')])
        t = None
        try:
            # the workspace folder, then a folder added to it: what a second VinaText started with a folder does
            app.open_files([ws]); time.sleep(1.5)
            app.open_files([added]); time.sleep(1.5)
            t = Tree(app)
            if not s.check('the File Explorer tree is shown', t.h): return s.finish()
            root = wait(lambda: t.find(ws), 10)
            if not s.check('the workspace folder is in the tree', root, [t.text(c) for c in t.children(0)]): return s.finish()
            s.check('the added workspace folder is in the tree', t.find(added), [t.text(c) for c in t.children(0)])

            # ---- E1 outside changes
            for p in (('Alpha',), ('Alpha', 'Inner'), ('Gamma',)): t.expand(ws, *p)
            t.select(t.find(ws, 'Alpha', 'Inner', 'i.txt')); time.sleep(1)
            os.makedirs(os.path.join(ws, 'Alpha', 'Inner', 'NewFolder'))
            open(os.path.join(ws, 'Gamma', 'new.txt'), 'w').write('n\n')
            os.remove(os.path.join(ws, 'root.txt'))
            os.rename(os.path.join(ws, 'Beta'), os.path.join(ws, 'Beta2'))
            s.check('E1 a new folder appears', wait(lambda: 'NewFolder' in (t.names(ws, 'Alpha', 'Inner') or []), 5), t.names(ws, 'Alpha', 'Inner'))
            s.check('E1 a new file appears', wait(lambda: 'new.txt' in (t.names(ws, 'Gamma') or []), 5), t.names(ws, 'Gamma'))
            s.check('E1 a deleted file goes', wait(lambda: 'root.txt' not in (t.names(ws) or ['root.txt']), 5), t.names(ws))
            s.check('E1 a renamed folder shows its new name', wait(lambda: (lambda n: 'Beta2' in n and 'Beta' not in n)(t.names(ws) or []), 5), t.names(ws))
            s.check('E1 the expanded folders stay expanded', all(t.expanded(t.find(ws, *p)) for p in (('Alpha',), ('Alpha', 'Inner'), ('Gamma',))))
            s.check('E1 the selected file stays selected', t.text(t.selected()) == 'i.txt', t.text(t.selected()))

            # ---- E2 a burst of changes
            for i in range(300):
                open(os.path.join(ws, 'Gamma', 'file%03d.txt' % i), 'w').write('x\n')
            ok = wait(lambda: len([n for n in (t.names(ws, 'Gamma') or []) if n.startswith('file')]) == 300, 15)
            s.check('E2 300 new files appear', ok, len(t.names(ws, 'Gamma') or []))
            cpu = idle(app)
            s.metric('E2 CPU seconds over 3 s after the burst', cpu, 's')
            s.check('E2 VinaText is idle after the burst', cpu < 0.5, cpu)

            # ---- E3 Refresh keeps the tree as it was
            t.expand(added); t.expand(added, 'Sub')
            send(t.h, TVM_SELECTITEM, TVGN_FIRSTVISIBLE, t.find(ws, 'Gamma', 'file150.txt')); time.sleep(.3)
            before, first, sel = t.state(), t.text(t.first_visible()), t.text(t.selected())
            # a label changed only in the tree: a rebuilt tree shows the name on disk again (item handles are
            # addresses, which the rebuilt tree gets again, so they cannot tell)
            t.set_text(t.find(ws, 'Beta2'), 'Beta2 (marked)')
            s.check('E3 the marked label is shown before Refresh', t.find(ws, 'Beta2 (marked)'), t.names(ws))
            t.refresh()
            s.check('E3 the tree is built again', t.find(ws, 'Beta2') and not t.find(ws, 'Beta2 (marked)'), t.names(ws))
            after = t.state()
            s.check('E3 the same items are shown, expanded the same', after == before,
                    'lost: %s, new: %s' % ([x for x in before if x not in after][:5], [x for x in after if x not in before][:5]))
            s.check('E3 the selected item is kept', t.text(t.selected()) == sel, (sel, t.text(t.selected())))
            s.check('E3 the scroll position is kept', t.text(t.first_visible()) == first, (first, t.text(t.first_visible())))
            s.check('E3 the added workspace folder is kept, expanded', t.find(added) and t.expanded(t.find(added, 'Sub')))
            t.refresh()
            s.check('E3 a second Refresh keeps it too', t.state() == before)

            # ---- E7 type-ahead: a letter selects the next item starting with it (2.2: only letters with no Ctrl
            # shortcut in the tree, such as A, did; B, G, T, O... were taken by the shortcut code)
            t.select(t.find(ws, 'Alpha')); time.sleep(1.5)
            for letter, want in (('B', 'Beta2'), ('G', 'Gamma'), ('T', 'Top'), ('O', 'Other')):
                post(t.h, WM_KEYDOWN, ord(letter), 1)
                s.check('E7 the %s key selects %s' % (letter, want), wait(lambda: t.text(t.selected()) == want, 3), t.text(t.selected()))
                time.sleep(1.5)   # the tree joins letters typed close together into one search

            # ---- E4 no folder held open inside the workspace
            for p in (('Top',), ('Top', 'Mid'), ('Top', 'Mid', 'Leaf'), ('Other',), ('Other', 'Sub')): t.expand(ws, *p)
            time.sleep(.5)
            try:
                os.rename(os.path.join(ws, 'Other'), os.path.join(ws, 'OtherRenamed')); renamed = True
            except OSError as e:
                renamed = e
            s.check('E4 a folder holding expanded folders can be renamed', renamed is True, renamed)
            try:
                shutil.rmtree(os.path.join(ws, 'OtherRenamed')); removed = not os.path.exists(os.path.join(ws, 'OtherRenamed'))
            except OSError as e:
                removed = e
            s.check('E4 it can be deleted', removed is True, removed)
            s.check('E4 the tree follows', wait(lambda: not [n for n in (t.names(ws) or []) if n.startswith('Other')], 5), t.names(ws))

            # ---- E5 the folders of the previewed file deleted from outside
            doc = t.find(ws, 'Top', 'Mid', 'Leaf', 'doc.txt')
            t.select(doc)
            previewed = s.check('E5 doc.txt is shown in the preview tab', wait(lambda: vt.txt(app.active_frame() or 0) == 'doc.txt', 10), app.titles())
            shutil.rmtree(os.path.join(ws, 'Top', 'Mid'))
            s.check('E5 the deleted folders leave the tree', wait(lambda: t.names(ws, 'Top') == [], 5), t.names(ws, 'Top'))
            cpu = idle(app)
            s.metric('E5 CPU seconds over 3 s after the delete', cpu, 's')
            s.check('E5 VinaText is idle', cpu < 0.5, cpu)
            s.check('E5 VinaText is responsive', app.responsive(3000))
            if previewed:
                # the editor checks its file when it gets the focus: it asks about the deleted file
                ed = app.editor()
                post(u_parent(ed), WM_SETFOCUS)
                box = wait(lambda: app.dialogs(), 10)
                s.check('E5 VinaText asks about the deleted file', box, app.titles())
                open(os.path.join(ws, 'Top', 'while-asking.txt'), 'w').write('w\n')
                s.check('E5 the tree follows while the question is open', wait(lambda: 'while-asking.txt' in (t.names(ws, 'Top') or []), 5), t.names(ws, 'Top'))
                cpu = idle(app)
                s.metric('E5 CPU seconds over 3 s while asking', cpu, 's')
                s.check('E5 VinaText is idle while asking', cpu < 0.5, cpu)
                app.dismiss_boxes(vt.IDNO)            # "No": the deleted file's tab is closed
                s.check('E5 the question is answered', wait(lambda: not app.dialogs(), 10))
            else:
                s.skip('E5 the question about the deleted file', 'the preview tab did not open')
        finally:
            if t: t.close()
            code = app.close()
            s.check('E6 VinaText closes, exit code 0', code == 0, code)
        s.check('E6 no crash dump', not iso.crash_reports(), iso.crash_reports())
    return s.finish()


def u_parent(h): return vt.u.GetParent(H(h))


if __name__ == '__main__':
    sys.exit(main())
