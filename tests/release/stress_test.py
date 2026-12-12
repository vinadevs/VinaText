"""stress_test.py: VinaText under load (Release build, isolated, see vt.py).

  1. 100 files handed over at once: 100 tabs, still responsive; Close All closes them
  2. a 50 MB text file opens completely and the editor can go to its end
  3. a 5 MB file that is one single line
  4. a 2 MB binary file (random bytes) opens without a crash
  5. 2000 small edits in a row, then undo of all of them gives the original text
  6. 10 start and close cycles in a row: every start works, every close exits with code 0
The crash stress test (repeated crashes, two processes) is tests/crash/stress_test.py (run by run_all.py).

usage: python tests/release/stress_test.py
"""
import os, sys, time, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt, fixtures


def main():
    s = vt.Suite('stress', 'Stress testing')
    with vt.Isolation() as iso:
        f = fixtures.basic_set(iso)
        app = vt.App([f['txt']])
        try:
            vt.wait(lambda: app.editor(), 10)
            # 1
            many = [iso.file('many/file_%03d.txt' % i, 'file %d\n' % i * 20) for i in range(100)]
            t = time.perf_counter()
            app.open_files(many)
            ok = app.wait_tabs(101, 120)
            s.check('100 files open in tabs', ok, '%d tabs' % len(app.frames()))
            s.metric('open 100 files', round(time.perf_counter() - t, 1), 's')
            s.check('responsive with 101 tabs', app.responsive())
            app.activate('notes.txt')
            app.cmd(vt.R['ID_MDI_TAB_CLOSE_ALL_DOC_BUT_THIS'])
            s.check('Close All but This closes them', vt.wait(lambda: len([t_ for t_ in app.titles() if t_]) == 1, 60), len(app.frames()))
            # 2
            line = ('0123456789 abcdefghijklmnopqrstuvwxyz ABCDEFGHIJKLMNOPQRSTUVWXYZ ' * 2)[:127] + '\n'
            big = iso.file('big50.txt', line * (50 * 1024 * 1024 // len(line)))
            size = os.path.getsize(big)
            t = time.perf_counter()
            app.open_files([big])
            loaded = vt.wait(lambda: app.activate('big50.txt') and app.editor() and app.sci(vt.SCI_GETLENGTH) == size, 120, .3)
            s.check('50 MB file opens completely', loaded, '%s of %d' % (app.sci(vt.SCI_GETLENGTH), size))
            s.metric('open 50 MB', round(time.perf_counter() - t, 1), 's')
            app.sci(vt.SCI_GOTOPOS, size)
            s.check('go to the end of 50 MB', app.responsive(10000))
            # 3
            one = iso.file('oneline.txt', 'x' * (5 * 1024 * 1024))
            app.open_files([one])
            s.check('5 MB single line opens', vt.wait(lambda: app.activate('oneline.txt') and app.editor() and app.sci(vt.SCI_GETLENGTH) == 5 * 1024 * 1024, 60, .3))
            # 4
            rnd = random.Random(7)
            binf = iso.file('random.bin', bytes(rnd.getrandbits(8) for _ in range(2 * 1024 * 1024)))
            app.open_files([binf])
            time.sleep(5)
            for h in app.dialogs(): vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDCANCEL); vt.post(h, vt.WM_COMMAND, vt.IDCANCEL)
            s.check('binary file: no crash, responsive', app.alive() and app.responsive())
            app.activate('notes.txt')
            app.cmd(vt.R['ID_MDI_TAB_CLOSE_ALL_DOC_BUT_THIS'])
            vt.wait(lambda: len([t_ for t_ in app.titles() if t_]) == 1, 30)
            for h in app.dialogs(): vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDNO)
            # 5
            edits = iso.file('edits.txt', 'start\n')
            app.open_files([edits]); vt.wait(lambda: app.activate('edits.txt'), 20); vt.wait(lambda: app.editor(), 5)
            t = time.perf_counter()
            for i in range(2000):
                app.append_text(b'%d ' % i)
            s.metric('2000 edits', round(time.perf_counter() - t, 1), 's')
            n = 0
            while app.sci(vt.SCI_CANUNDO) and n < 5000:
                app.sci(vt.SCI_UNDO); n += 1
            s.check('undo of 2000 edits gives the original text', app.get_text() == b'start\n', '%d undo steps' % n)
            s.check('responsive after the edits', app.responsive())
        finally:
            code = app.close()
        s.check('closes normally after the load', code == 0, code)
        # 6
        codes = []
        for i in range(10):
            iso.reset_session()
            a = vt.App([f['txt']])
            started = a.main is not None and vt.wait(lambda: a.editor(), 10)
            codes.append((bool(started), a.close()))
        s.check('10 start/close cycles', all(st and c == 0 for st, c in codes), codes)
        s.check('no crash report', not iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
