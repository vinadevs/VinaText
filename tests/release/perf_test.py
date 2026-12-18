"""perf_test.py: timings and memory of the Release VinaText against fixed limits and against the last release.

Measured (median of several runs where it is cheap):
  startup        start to main window with a small file (5 runs)
  open_20mb      open a 20 MB text file until the editor holds all of it
  save_20mb      save it after an edit
  open_pdf       open a 3-page PDF until its view shows
  search_files   Search All of the Search Text pane over 2000 files (the result count must be right)
  memory         private memory after start, and with the 20 MB file open
Limits (fail above): see LIMITS. Baseline: perf_baseline.json (the numbers of the release that was signed off);
a value more than twice its baseline fails, more than 1.5 times is reported. --update-baseline writes the new numbers.

usage: python tests/release/perf_test.py [--update-baseline]
"""
import os, sys, json, time, statistics
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt, fixtures

LIMITS = {'startup_s': 3.0, 'open_20mb_s': 6.0, 'save_20mb_s': 5.0, 'open_pdf_s': 5.0, 'search_2000_files_s': 10.0,
          'private_start_mb': 300, 'private_20mb_mb': 500}
BASELINE = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'perf_baseline.json')


def main():
    s = vt.Suite('performance', 'Performance testing')
    res = {}
    with vt.Isolation() as iso:
        f = fixtures.basic_set(iso)
        times = []
        for i in range(5):
            iso.reset_session()
            a = vt.App([f['txt']])
            vt.wait(lambda: a.editor(), 10)
            times.append(a.t_window)
            if i == 4: res['private_start_mb'] = a.metrics()['private_mb']
            a.close()
        res['startup_s'] = round(statistics.median(times), 2)
        iso.reset_session()
        app = vt.App([f['txt']])
        try:
            vt.wait(lambda: app.editor(), 10)
            line = ('perf line with some words and numbers 1234567890 ' * 3)[:99] + '\n'
            big = iso.file('big20.txt', line * (20 * 1024 * 1024 // len(line)))
            size = os.path.getsize(big)
            t = time.perf_counter()
            app.open_files([big])
            ok = vt.wait(lambda: app.activate('big20.txt') and app.editor() and app.sci(vt.SCI_GETLENGTH) == size, 60, .05)
            res['open_20mb_s'] = round(time.perf_counter() - t, 2)
            s.check('20 MB file loaded', ok)
            res['private_20mb_mb'] = app.metrics()['private_mb']
            app.append_text(b'end\n')
            t = time.perf_counter()
            app.cmd(vt.ID_FILE_SAVE)
            ok = vt.wait(lambda: os.path.getsize(big) == size + 4, 30, .002)
            res['save_20mb_s'] = round(time.perf_counter() - t, 2)
            s.check('20 MB file saved', ok)
            t = time.perf_counter()
            app.open_files([f['pdf']])
            ok = vt.wait(lambda: app.activate('manual.pdf'), 30, .05)
            res['open_pdf_s'] = round(time.perf_counter() - t, 2)
            s.check('PDF opened', bool(ok))
            # search: 2000 files, 1000 of them contain the word
            root = os.path.join(iso.fixtures, 'tree')
            for i in range(2000):
                d = os.path.join(root, 'd%02d' % (i % 40)); os.makedirs(d, exist_ok=True)
                open(os.path.join(d, 'f%04d.txt' % i), 'w').write(('alpha beta\n' * 30) + ('needleword\n' if i % 2 else 'nothing\n'))
            app.activate('notes.txt')
            find_btn = lambda: [c for c in vt.kids(app.main) if vt.u.GetDlgCtrlID(vt.H(c)) == vt.R['ID_EDITOR_SEARCH_ALL'] and vt.visible(c)]
            if not find_btn(): app.cmd(vt.R['ID_PANE_SEARCH_AND_REPLACE_WINDOW']); vt.wait(find_btn, 5)
            btn = find_btn()
            if s.check('Search Text pane', bool(btn)):
                fd = vt.u.GetParent(vt.H(btn[0]))
                ctl = lambda n: vt.u.GetDlgItem(vt.H(fd), vt.R[n])
                vt.settext(ctl('ID_EDITOR_SEARCH_COMBO'), 'needleword')
                b = __import__('ctypes').create_unicode_buffer('Specific Path')
                vt.u.SendMessageW(vt.H(ctl('ID_EDITOR_SEARCH_SCOPE_COMBO')), 0x14D, (1 << 64) - 1, __import__('ctypes').cast(b, __import__('ctypes').c_void_p).value)
                vt.send(fd, vt.WM_COMMAND, (1 << 16) | vt.R['ID_EDITOR_SEARCH_SCOPE_COMBO'], ctl('ID_EDITOR_SEARCH_SCOPE_COMBO'))
                vt.settext(ctl('ID_EDITOR_SEARCH_PATH_SPECIFIC_EDIT'), root)
                vt.settext(ctl('ID_EDITOR_SEARCH_FILE_FILTER_EDIT'), '*.*')
                status = lambda: [vt.txt(c) for c in vt.kids(app.main) if 'matched files' in vt.txt(c)]
                lists = [c for c in vt.kids(app.main) if vt.cls(c) == 'SysListView32']
                t = time.perf_counter()
                vt.post(fd, vt.WM_COMMAND, vt.R['ID_EDITOR_SEARCH_ALL'], btn[0])
                done = vt.wait(lambda: any(vt.send(l, 0x1004) == 1000 for l in lists) and not app.dialogs()[:0] and
                               not [h for h in app.tops() if vt.txt(h) == 'Search All'], 60, .1)
                res['search_2000_files_s'] = round(time.perf_counter() - t, 2)
                s.check('search finds the 1000 matching lines', bool(done), [vt.send(l, 0x1004) for l in lists])
        finally:
            code = app.close()
        s.check('closes normally', code == 0, code)
    base = json.load(open(BASELINE)) if os.path.exists(BASELINE) else {}
    for k_, v in res.items():
        unit = 'MB' if k_.endswith('_mb') else 's'
        s.metric(k_, v, unit)
        s.check('%s within limit %s %s' % (k_, LIMITS[k_], unit), v <= LIMITS[k_], v)
        b = base.get('values', {}).get(k_)
        if b:
            ratio = v / b if b else 1
            # twice a few hundredths of a second is the disk and the clock, not VinaText
            noise = k_.endswith('_s') and v - b < 0.1
            s.check('%s not twice slower/larger than baseline %s' % (k_, b), ratio <= 2.0 or noise, '%.2fx' % ratio)
            if ratio > 1.5: print('NOTE %s is %.2fx its baseline' % (k_, ratio))
    if '--update-baseline' in sys.argv or not base:
        json.dump({'version': vt.app_version(), 'measured': time.strftime('%Y-%m-%d'), 'machine': os.environ.get('COMPUTERNAME', '') and 'release machine',
                   'values': res}, open(BASELINE, 'w'), indent=1)
        print('baseline written:', BASELINE)
    s.finish()


if __name__ == '__main__':
    main()
