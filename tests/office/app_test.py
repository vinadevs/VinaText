"""app_test.py: the Office viewer (.docx .xlsx .pptx) in a running Release VinaText.

Integration, read-only regression, security, error handling, stress and leak checks. Uses the release harness
(tests/release/vt.py): isolated application data, window messages to VinaText's own windows only, no simulated
input, no clipboard (copy is checked through the "VinaText.Test.Office" query: the length and hash of the text Copy
would place, never the clipboard itself). Refuses to start while another VinaText runs.

usage: python tests/office/app_test.py            (VT_RESULTS=file.json writes the results for run_all.py)
"""
import ctypes as C
import hashlib
import os
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'release'))
import vt  # noqa: E402
from vt import u, H, send, post, kids, cls, txt, wait, settext, gettext  # noqa: E402

Q = u.RegisterWindowMessageW('VinaText.Test.Office')
R = vt.R
ID_FILE_CLOSE, ID_FILE_SAVE, ID_FILE_SAVE_AS, ID_FILE_PRINT, ID_FILE_PRINT_PREVIEW = 0xE102, 0xE103, 0xE104, 0xE107, 0xE109
ID_EDIT_CLEAR, ID_EDIT_COPY, ID_EDIT_CUT, ID_EDIT_PASTE, ID_EDIT_REPLACE, ID_EDIT_SELECT_ALL, ID_EDIT_UNDO, ID_EDIT_REDO = 0xE120, 0xE122, 0xE123, 0xE125, 0xE129, 0xE12A, 0xE12B, 0xE12C
TDM_CLICK_BUTTON = 0x400 + 102
WM_COMMAND = 0x111
READY, LOADING, FAILED = 1, 0, 2


def office_id(name): return R['ID_OFFICE_' + name]


def fnv(text):
    h = 2166136261
    data = text.encode('utf-16-le')
    for i in range(0, len(data), 2):
        h ^= data[i] | (data[i + 1] << 8)
        h = (h * 16777619) & 0xFFFFFFFF
    return h


def fingerprint(path):
    st = os.stat(path)
    return hashlib.sha256(open(path, 'rb').read()).hexdigest(), st.st_size, st.st_mtime_ns, st.st_ctime_ns


class Hung(Exception):
    pass


class Tab:
    """the Office view of the active tab"""
    def __init__(self, app, frame=None):
        self.app = app
        self.frame = frame or app.active_frame()
        self.view = None
        for c in kids(self.frame) if self.frame else []:
            if send(c, Q, 0, 0, 5000) == 0x0FF1CE:
                self.view = c
                break

    def q(self, w, l=0, t=20000):
        r = send(self.view, Q, w, l, t)
        if r is None:
            if u.IsWindow(H(self.view)):
                raise Hung('VinaText stopped responding (query %d)' % w)
            return -999   # the tab was closed
        return r

    def state(self): return self.q(1) & 0xF
    def kind(self): return (self.q(1) >> 4) & 0xF
    def flags(self): return self.q(1)
    def run(self, name): return self.q(20, office_id(name))
    def enabled(self, cmd): return self.q(21, cmd) == 1
    def child(self, ctrl_id, klass='Edit'):
        for c in kids(self.view):
            if cls(c) == klass and u.GetDlgCtrlID(H(c)) == ctrl_id: return c
        return None
    def wait_ready(self, t=60): return wait(lambda: self.state() in (READY, FAILED, 3), t) and self.state()


def situation(app, iso, path):
    """what VinaText was doing when an expected dialog did not come (seen once, not reproduced: keep this evidence)"""
    lines = []
    for d, ds, fs in os.walk(os.path.join(iso.work, 'logs')):
        for f in fs: lines += open(os.path.join(d, f), encoding='utf-8', errors='replace').read().splitlines()
    return dict(file_exists=os.path.exists(path), enabled=bool(vt.u.IsWindowEnabled(vt.H(app.main))), responsive=app.responsive(2000),
                windows=[(cls(h), txt(h)[:40], vt.visible(h)) for h in app.tops(False)], log=lines[-8:])


def untitled(app):
    """frames without a title: (visible, class, child classes)"""
    r = []
    for f in app.frames():
        if not txt(f).strip() and not cls(f).startswith('Afx:TabWnd'):   # the tab strip itself is a child of MDIClient too
            r.append((vt.visible(f), cls(f)[:40], sorted(set(cls(c)[:30] for c in kids(f)))[:8]))
    return r


def sel_param(r1, c1, r2, c2): return r1 | (c1 << 20) | (r2 << 34) | (c2 << 54)


def main():
    s = vt.Suite('office_viewer', 'office')
    import importlib.util
    spec = importlib.util.spec_from_file_location('make_fixtures', os.path.join(HERE, 'make_fixtures.py'))
    fx = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(fx)

    with vt.Isolation(settings=dict(ThemeMode=0)) as iso:
        F = os.path.join(iso.fixtures, 'office')
        os.makedirs(F)
        fx.make_word(F)
        fx.make_excel(F)
        fx.make_powerpoint(F)
        fx.make_powerpoint(F, 'many.pptx', 197)
        shutil.copy(os.path.join(F, 'basic.xlsx'), os.path.join(F, 'changing.xlsx'))
        watched = ['basic.docx', 'basic.xlsx', 'large.xlsx', 'basic.pptx', 'many.pptx', 'traversal.docx', 'external_image.docx', 'xxe.docx',
                   'deep.docx', 'macros.xlsx', 'truncated.docx', 'legacy.doc', 'legacy.xls', 'legacy.ppt', 'cfb_encrypted.docx', 'wrongkind.docx']
        before = {n: fingerprint(os.path.join(F, n)) for n in watched}
        listing_before = sorted(os.listdir(F))

        t0 = time.perf_counter()
        app = vt.App([os.path.join(F, 'basic.docx')])
        try:
            s.check('VinaText started', app.main is not None)
            dialogs_seen = []

            # ---------------------------------------------------------------- Word
            tab = Tab(app)
            s.check('Word: the tab is an Office tab', tab.view is not None)
            st = tab.wait_ready()
            s.check('Word: converted', st == READY, 'state %s' % st)
            s.metric('word_open_ms', round((time.perf_counter() - t0) * 1000), 'ms (process start included)')
            s.check('Word: kind', tab.kind() == 1)
            s.check('Word: words counted', tab.q(2) > 10, tab.q(2))
            loaded = wait(lambda: tab.flags() & 0x300, 40)
            if tab.flags() & 0x200:
                s.skip('Word: page shown by WebView2', 'the WebView2 Runtime could not start on this computer')
            else:
                s.check('Word: page shown by WebView2', tab.flags() & 0x100)
                s.check('Word: pictures served by the viewer', wait(lambda: tab.q(18) == 0, 10), 'pending %d' % tab.q(18))
                s.check('Word: no request outside the viewer', tab.q(8) == 0, tab.q(8))
                # find
                tab.run('FIND')
                edit = tab.child(101)
                s.check('Word: find bar', edit is not None and tab.flags() & 0x400)
                if edit:
                    settext(edit, 'Việt')
                    s.check('Word: find (Vietnamese)', wait(lambda: tab.q(5) > 0, 10), 'matches %d' % tab.q(5))
                    settext(edit, 'zzzz-not-there')
                    s.check('Word: find, no match', wait(lambda: tab.q(5) == 0, 10))
                    tab.q(20, office_id('FIND'))   # toggles the bar off when the box has no focus
            s.check('Word: never modified', tab.q(13) == 0, tab.q(13))
            for name, cmd in (('Save', ID_FILE_SAVE), ('Save As', ID_FILE_SAVE_AS), ('Save a Copy', R['ID_FILE_SAVE_A_COPY_AS']), ('Cut', ID_EDIT_CUT),
                              ('Paste', ID_EDIT_PASTE), ('Undo', ID_EDIT_UNDO), ('Redo', ID_EDIT_REDO), ('Replace', ID_EDIT_REPLACE), ('Delete', ID_EDIT_CLEAR),
                              ('Print', ID_FILE_PRINT), ('Save All', R['ID_FILE_SAVE_ALL'])):
                s.check('Word: %s disabled' % name, not tab.enabled(cmd))
            s.check('Word: Copy enabled', tab.enabled(ID_EDIT_COPY))
            # the commands sent anyway: nothing is written, nothing asks
            for cmd in (ID_FILE_SAVE, R['ID_FILE_SAVE_ALL']):
                post(app.main, WM_COMMAND, cmd)
            time.sleep(1.5)
            s.check('Word: Save sent anyway: no dialog', not app.dialogs(), [txt(d) for d in app.dialogs()])
            app.dismiss_boxes(vt.IDCANCEL)
            s.check('Word: zoom in', tab.run('ZOOM_IN') and tab.q(4) == 110, tab.q(4))
            tab.run('ZOOM_RESET')
            n0 = tab.q(15)
            tab.run('RELOAD')
            s.check('Word: reload', wait(lambda: tab.q(15) == n0 + 1 and tab.state() == READY, 30))
            # Document Information (modal: opened with a posted message, closed with a posted message)
            post(tab.view, Q, 20, office_id('INFO'))
            info = wait(lambda: [d for d in app.dialogs() if txt(d) == 'Document Information'], 10)
            if s.check('Word: Document Information', info):
                text = ''
                for c in kids(info[0]):
                    if cls(c) == 'Edit': text = gettext(c)
                s.check('Word: information says read-only', 'Read-only' in text)
                post(info[0], WM_COMMAND, vt.IDOK)
                wait(lambda: not app.dialogs(), 5)

            # ---------------------------------------------------------------- Excel
            s.check('every tab has a title (before Excel)' , not untitled(app), untitled(app))
            app.open_files([os.path.join(F, 'basic.xlsx')])
            wait(lambda: 'basic.xlsx' in ' '.join(app.titles()), 20)
            x = Tab(app)
            s.check('Excel: converted', x.wait_ready() == READY)
            s.check('Excel: kind', x.kind() == 2)
            s.check('Excel: sheets', x.q(2) == 3, x.q(2))
            s.check('Excel: sheet loaded', wait(lambda: x.q(17) > 0, 10), x.q(17))
            s.check('Excel: active cell from the file (B2)', x.q(9) == 1 | (1 << 32), hex(x.q(9)))
            s.check('Excel: frozen first row', x.q(27) == 1, x.q(27))
            s.check('Excel: opens at the top left corner (A1 visible, no stray scroll)', x.q(28) == 0, 'scroll x %d, y %d' % (x.q(28) & 0xFFFFFFFF, x.q(28) >> 32))
            addr, formula = x.child(12), x.child(13)
            s.check('Excel: formula bar', addr and formula)
            if addr and formula:
                s.check('Excel: address box', gettext(addr) == 'B2', gettext(addr))
                s.check('Excel: value of B2 (stored, not formatted)', gettext(formula) == '1234.5', gettext(formula))
                for a, expect in (('C5', '=B5*2'), ('C6', '=B6*2'), ('B5', '=SUM(B2:B3)'), ('E6', '#DIV/0!')):
                    settext(addr, a)
                    x.q(22)
                    s.check('Excel: Go To %s' % a, gettext(formula) == expect, gettext(formula))
                settext(addr, 'D7')
                x.q(22)
                s.check('Excel: formula without stored result is not calculated', gettext(formula).startswith('=NOW()') and 'does not calculate' in gettext(formula), gettext(formula))
                settext(addr, 'nonsense!!')
                x.q(22)
                time.sleep(.5)
                s.check('Excel: Go To an invalid address: no dialog, no change', not app.dialogs() and x.q(3) == 0)
                settext(addr, 'Second!A1')
                x.q(22)
                s.check('Excel: Go To another sheet', wait(lambda: x.q(3) == 1 and gettext(formula) == '3.14159', 10), gettext(formula))
                x.q(25, 0)
                wait(lambda: x.q(17) > 0, 10)
            # copy (TSV), checked without the clipboard
            x.q(26, sel_param(0, 0, 2, 2))
            expect = 'Name\tAmount\tDate\r\nTiếng Việt\t1,234.50\t2026-01-01\r\n中文\t-42.00\t1900-02-29\r\n'
            s.check('Excel: copy A1:C3 as TSV (length)', x.q(23) == len(expect), '%d, expected %d' % (x.q(23), len(expect)))
            s.check('Excel: copy A1:C3 as TSV (text)', (x.q(24) & 0xFFFFFFFF) == fnv(expect))
            x.q(26, sel_param(7, 0, 7, 0))
            s.check('Excel: merged cell copies its first cell', x.q(23) == 0)
            # find in the sheet
            x.run('FIND')
            fe = x.child(101)
            if fe:
                settext(fe, 'findme')
                s.check('Excel: find', wait(lambda: x.q(5) == 1, 10), x.q(5))
                s.check('Excel: find selects the cell (A10)', wait(lambda: x.q(9) == 9, 5), hex(x.q(9)))
                x.run('FIND')
            x.q(25, 2)
            s.check('Excel: hidden sheet shown on request', wait(lambda: x.q(3) == 2 and x.q(17) == 1, 10))
            s.check('Excel: zoom 200%', x.q(29, 200) == 200)
            x.q(29, 100)
            s.check('Excel: never modified', x.q(13) == 0)
            # the file is not locked while it is open
            p = os.path.join(F, 'basic.xlsx')
            try:
                os.rename(p, p + '.moved'); os.rename(p + '.moved', p); unlocked = True
            except OSError as e:
                unlocked = str(e)
            s.check('Excel: the file is not locked by the viewer', unlocked is True, unlocked)

            # large workbook
            t1 = time.perf_counter()
            app.open_files([os.path.join(F, 'large.xlsx')])
            wait(lambda: 'large.xlsx' in ' '.join(app.titles()), 20)
            big = Tab(app)
            s.check('Large: converted', big.wait_ready(120) == READY)
            s.check('Large: one million cells', wait(lambda: big.q(17) == 1000000, 60), big.q(17))
            s.metric('xlsx_1m_cells_open_ms', round((time.perf_counter() - t1) * 1000), 'ms')
            s.check('Large: responsive', app.responsive(3000))
            t2 = time.perf_counter()
            for r in range(0, 100000, 2500):
                big.q(26, sel_param(r, 3, r, 3))
            s.metric('xlsx_40_jumps_ms', round((time.perf_counter() - t2) * 1000), 'ms')
            s.check('Large: scrolled to the last rows', (big.q(28) >> 32) > 1000000, big.q(28) >> 32)
            big.run('SELECT_ALL')
            n = big.q(23)
            s.check('Large: copy of everything is bounded', 0 < (n & 0xFFFFFFFFFF) <= 32 * 1024 * 1024, n)
            big.run('FIND')
            fe = big.child(101)
            if fe:
                settext(fe, '99999')
                s.check('Large: find in a million cells', wait(lambda: big.q(5) > 0, 30), big.q(5))
                big.run('FIND')
            s.check('Large: responsive after search', app.responsive(3000))
            send(app.main, WM_COMMAND, ID_FILE_CLOSE)
            s.check('Large: closed without question', wait(lambda: 'large.xlsx' not in ' '.join(app.titles()), 10) and not app.dialogs())

            # ---------------------------------------------------------------- PowerPoint
            s.check('every tab has a title (before PowerPoint)' , not untitled(app), untitled(app))
            app.open_files([os.path.join(F, 'basic.pptx')])
            wait(lambda: 'basic.pptx' in ' '.join(app.titles()), 20)
            pp = Tab(app)
            s.check('PowerPoint: converted', pp.wait_ready() == READY)
            s.check('PowerPoint: kind', pp.kind() == 3)
            s.check('PowerPoint: slides', pp.q(2) == 3, pp.q(2))
            s.check('PowerPoint: slide drawn', wait(lambda: pp.q(14) & 1, 20), 'width %d' % (pp.q(14) >> 1))
            fit_width = pp.q(14) >> 1
            s.check('PowerPoint: shapes (master and layout content included)', (pp.q(19) >> 1) >= 6, pp.q(19) >> 1)
            notes = pp.child(22)
            s.check('PowerPoint: speaker notes', notes and 'Speaker notes for slide one' in gettext(notes), gettext(notes) if notes else '')
            s.check('PowerPoint: notice for content not shown', pp.q(7) > 0, pp.q(7))
            pp.run('SLIDE_NEXT')
            s.check('PowerPoint: next slide', wait(lambda: pp.q(3) == 1 and pp.q(14) & 1, 20))
            pp.q(25, 2)
            s.check('PowerPoint: hidden slide marked', wait(lambda: pp.q(3) == 2 and pp.q(19) >= 0 and pp.q(19) & 1, 20), pp.q(19))
            pp.run('SLIDE_FIRST')
            pp.run('FIND')
            fe = pp.child(101)
            if fe:
                settext(fe, 'findme')
                s.check('PowerPoint: find across slides', wait(lambda: pp.q(5) == 1 and pp.q(3) == 1, 20), 'matches %d, slide %d' % (pp.q(5), pp.q(3)))
                pp.run('FIND')
            s.check('PowerPoint: slide text for Copy', wait(lambda: pp.q(23) > 0, 10), pp.q(23))   # after the slide's render arrives
            s.check('PowerPoint: zoom 200%', pp.q(29, 200) == 200)
            want = pp.q(31)
            s.check('PowerPoint: 200% asks for a larger picture than Fit', want > fit_width, (fit_width, want))
            s.check('PowerPoint: drawn again at the new size', wait(lambda: (pp.q(14) >> 1) == want and pp.q(14) & 1, 20), (pp.q(14) >> 1, want))
            pp.run('ZOOM_FIT')
            s.check('PowerPoint: never modified', pp.q(13) == 0)

            app.open_files([os.path.join(F, 'many.pptx')])
            wait(lambda: 'many.pptx' in ' '.join(app.titles()), 20)
            m = Tab(app)
            s.check('Many slides: converted', m.wait_ready() == READY)
            s.check('Many slides: 200 slides', m.q(2) == 200, m.q(2))
            t3 = time.perf_counter()
            for i in range(30):
                m.run('SLIDE_NEXT')
            m.run('SLIDE_LAST')
            s.check('Many slides: last slide', wait(lambda: m.q(3) == 199 and m.q(14) & 1, 20))
            s.metric('pptx_32_slide_changes_ms', round((time.perf_counter() - t3) * 1000), 'ms')
            s.check('Many slides: thumbnails drawn when shown', wait(lambda: m.q(12) > 0, 20), m.q(12))
            s.check('Many slides: thumbnail memory bounded', m.q(11) <= 128 * 1024 * 1024, m.q(11))
            send(app.main, WM_COMMAND, ID_FILE_CLOSE)

            # ---------------------------------------------------------------- security and errors
            s.check('every tab has a title (before security and errors)' , not untitled(app), untitled(app))
            for name, expect in (('traversal.docx', READY), ('external_image.docx', READY), ('xxe.docx', FAILED), ('deep.docx', FAILED), ('macros.xlsx', READY), ('wrongkind.docx', READY)):
                app.open_files([os.path.join(F, name)])
                wait(lambda: name in ' '.join(app.titles()), 20)
                t = Tab(app)
                st = t.wait_ready() if t.view else None
                s.check('%s: %s' % (name, {READY: 'shown', FAILED: 'refused in the tab'}[expect]), st == expect, st)
                if name == 'external_image.docx' and not (t.flags() & 0x200):
                    wait(lambda: t.flags() & 0x100, 20)
                    s.check('external picture: never requested', t.q(8) == 0, t.q(8))
                if name in ('traversal.docx', 'macros.xlsx'):
                    s.check('%s: notice shown' % name, t.q(7) > 0, t.q(7))
                if name == 'wrongkind.docx':
                    s.check('a workbook named .docx is shown as a workbook', t.kind() == 2)
                send(app.main, WM_COMMAND, ID_FILE_CLOSE)
                wait(lambda: name not in ' '.join(app.titles()), 10)
            for name in ('truncated.docx', 'legacy.doc', 'legacy.xls', 'legacy.ppt', 'cfb_encrypted.docx', 'empty.docx', 'text.docx'):
                n_tabs = len(app.frames())
                # opened like a second VinaText would; the explanation is a dialog
                import threading
                th = threading.Thread(target=app.open_files, args=([os.path.join(F, name)],))
                th.start()
                d = wait(lambda: app.dialogs(), 10)
                s.check('%s: explained in a dialog' % name, d, '' if d else situation(app, iso, os.path.join(F, name)))
                for h in app.dialogs():
                    dialogs_seen.append(name)
                    post(h, TDM_CLICK_BUTTON, vt.IDOK)
                    post(h, WM_COMMAND, vt.IDOK)
                th.join(10)
                wait(lambda: not app.dialogs(), 5)
                s.check('%s: no empty tab left' % name, len(app.frames()) == n_tabs, app.titles())

            # ---------------------------------------------------------------- the file changes on disk
            s.check('every tab has a title (before the file changes on disk)' , not untitled(app), untitled(app))
            cp = os.path.join(F, 'changing.xlsx')
            app.open_files([cp])
            wait(lambda: 'changing.xlsx' in ' '.join(app.titles()), 20)
            c = Tab(app)
            c.wait_ready()
            n0 = c.q(15)
            shutil.copy(os.path.join(F, 'date1904.xlsx'), cp)
            os.utime(cp, (time.time() + 5, time.time() + 5))
            app.activate('basic.pptx')
            app.activate('changing.xlsx')
            s.check('changed by another program: read again', wait(lambda: c.q(15) == n0 + 1 and c.state() == READY, 20), c.q(15))

            # ---------------------------------------------------------------- leaks
            base = None
            for i in range(12):
                app.open_files([os.path.join(F, 'basic.pptx' if i % 2 else 'basic.xlsx')])
                time.sleep(.2)
                t = Tab(app)
                t.wait_ready()
                if (t.kind() == 3): wait(lambda: t.q(14) & 1, 10)
                send(app.main, WM_COMMAND, ID_FILE_CLOSE)
                time.sleep(.3)
                if i == 3: base = app.metrics()
            end = app.metrics()
            s.metric('gdi_after_8_more_open_close', end['gdi'] - base['gdi'], 'objects')
            s.metric('user_after_8_more_open_close', end['user'] - base['user'], 'objects')
            s.check('no GDI leak (12 open/close)', end['gdi'] - base['gdi'] <= 8, (base['gdi'], end['gdi']))
            s.check('no USER leak (12 open/close)', end['user'] - base['user'] <= 8, (base['user'], end['user']))
            s.metric('private_mb', end['private_mb'], 'MB')

            # ---------------------------------------------------------------- closing: nothing asks to save
            for _ in range(len(app.frames())):
                send(app.main, WM_COMMAND, ID_FILE_CLOSE)
                time.sleep(.3)
                if app.dialogs():
                    dialogs_seen.append('close: ' + ' | '.join(txt(d) for d in app.dialogs()))
                    break
            s.check('all tabs closed without a question', not [x for x in dialogs_seen if x.startswith('close')], dialogs_seen)
            s.check('still responsive', app.responsive(3000))
        except Hung as e:
            s.check('VinaText kept responding', False, str(e))
        finally:
            code = app.close()
        s.check('VinaText closed normally', code == 0, code)

        # ---------------------------------------------------------------- read-only regression and privacy
        after = {n: fingerprint(os.path.join(F, n)) for n in watched}
        for n in watched:
            b, a = before[n], after[n]
            s.check('unchanged: %s (SHA-256, size, modified time)' % n, b[:3] == a[:3], '' if b == a else (b, a))
        s.check('no file created next to the documents (lock or temporary files)', sorted(os.listdir(F)) == listing_before,
                set(os.listdir(F)) ^ set(listing_before))
        logs = ''
        for d, ds, fs in os.walk(os.path.join(iso.work, 'logs')):
            for f in fs:
                logs += open(os.path.join(d, f), encoding='utf-8', errors='replace').read()
        office_lines = [l for l in logs.splitlines() if 'Office Viewer' in l]
        s.check('the log has Office Viewer records', office_lines, len(office_lines))
        leaked = [l for l in office_lines if F.lower() in l.lower() or iso.fixtures.lower() in l.lower()]
        s.check('no document path in the Office Viewer log records', not leaked, leaked[:3])
        s.check('no crash report', not iso.crash_reports(), iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
