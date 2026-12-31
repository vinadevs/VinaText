"""release_check_perf_test.py: what the release check costs, measured (Release build, isolated, mock GitHub server).

  P1  start-up, 5 runs with the check off and 5 with an automatic check (mock: up to date, answers at once):
      time to the main window, then 12 s after start (the check has run): private memory, handles, threads, CPU time.
      Medians are reported; the checks only catch a gross cost (the numbers are in the report).
  S1  stress, one VinaText: 40 manual checks in a row (up to date, 503, invalid JSON, newer, in turn).
      Handles, threads and private memory before and after; one request per check; the UI answers throughout.

usage: python tests/release/release_check_perf_test.py [--runs N]
"""
import os, sys, time, statistics
import ctypes as C
import ctypes.wintypes as W
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'releasecheck'))
import vt
import mockgithub
from release_check_test import threads_named

u, k = vt.u, vt.k
ID_HELP_CHECK_FOR_UPDATES = vt.R['ID_HELP_CHECK_FOR_UPDATES']
IDCANCEL = 2
NAME = 'VinaText release check'


def cpu_ms(hp):
    c, e, kt, ut = W.FILETIME(), W.FILETIME(), W.FILETIME(), W.FILETIME()
    k.GetProcessTimes(vt.H(hp), C.byref(c), C.byref(e), C.byref(kt), C.byref(ut))
    v = lambda f: (f.dwHighDateTime << 32 | f.dwLowDateTime) / 10000
    return v(kt) + v(ut)


def sample(app):
    m = app.metrics()
    m['threads'] = threads_named(app.p.pid, NAME)[1]
    m['cpu_ms'] = cpu_ms(app.hp)
    return m


def start_once(iso, url):
    iso.set_settings(UpdateLastAttempt='', UpdateLastSuccess='', UpdateNotBefore='')
    env = dict(os.environ, VINATEXT_RELEASE_CHECK_URL=url)
    app = vt.App([iso.file('notes.txt', 'release check\n')], env=env)
    try:
        vt.wait(lambda: app.editor(), 15)
        window = app.t_window
        time.sleep(max(0, 12 - (time.perf_counter() - app.t_start)))
        m = sample(app)
        m['window_s'] = window
        m['dialogs'] = len(app.dialogs())
    finally:
        app.close()
    return m


def main():
    runs = int(sys.argv[sys.argv.index('--runs') + 1]) if '--runs' in sys.argv else 5
    s = vt.Suite('release_check_perf', 'Performance testing')
    server = mockgithub.start()
    try:
        with vt.Isolation(settings={'ThemeMode': 1, 'UpdateSkippedVersion': ''}) as iso:
            # P1: off and on in turn, so a slow moment of the machine falls on both
            off, on = [], []
            server.latest = {'tag': 'v' + vt.app_version()}
            for i in range(runs):
                n = len(server.latest_requests())
                off.append(start_once(iso, 'off'))
                s.check('P1 run %d, check off: no request' % (i + 1), len(server.latest_requests()) == n)
                n = len(server.latest_requests())
                on.append(start_once(iso, server.url))
                s.check('P1 run %d, check on: one request, no dialog (up to date)' % (i + 1),
                        len(server.latest_requests()) == n + 1 and on[-1]['dialogs'] == 0, len(server.latest_requests()) - n)
            med = lambda rows, key: statistics.median(r[key] for r in rows)
            for key, unit, fmt in (('window_s', 's', 3), ('private_mb', 'MB', 1), ('working_set_mb', 'MB', 1),
                                   ('handles', '', 0), ('threads', '', 0), ('cpu_ms', 'ms', 0)):
                a, b = med(off, key), med(on, key)
                s.metric('P1 %s, check off (median of %d)' % (key, runs), round(a, fmt) if fmt else int(a), unit)
                s.metric('P1 %s, check on (median of %d)' % (key, runs), round(b, fmt) if fmt else int(b), unit)
                s.metric('P1 %s, on minus off' % key, round(b - a, fmt) if fmt else int(b - a), unit)
                s.metric('P1 %s, spread off / on' % key, '%s..%s / %s..%s' % tuple(round(x, fmt) for x in (
                    min(r[key] for r in off), max(r[key] for r in off), min(r[key] for r in on), max(r[key] for r in on))), unit)
            s.check('P1 the main window is not later with the check on (median, within 0.3 s: the check starts 5 s after)',
                    med(on, 'window_s') - med(off, 'window_s') < .3, '%.3f vs %.3f s' % (med(on, 'window_s'), med(off, 'window_s')))
            s.check('P1 private memory after the check: within 8 MB of the check off (median)', med(on, 'private_mb') - med(off, 'private_mb') < 8)
            # the first check loads WinHTTP and its TLS stack once (measured: about 66 handles, kept for the process); S1 shows no growth after
            s.check('P1 handles after the first check: within 100 of the check off (median; WinHTTP loaded once)', med(on, 'handles') - med(off, 'handles') < 100,
                    '%d vs %d' % (med(on, 'handles'), med(off, 'handles')))
            s.check('P1 threads after the check: not more than with the check off + 3 (median; WinHTTP keeps its own pool)',
                    med(on, 'threads') - med(off, 'threads') <= 3, '%d vs %d' % (med(on, 'threads'), med(off, 'threads')))

            # S1: 40 checks in a row on one VinaText
            iso.set_settings(UpdateLastAttempt='', UpdateNotBefore='', CheckForUpdates=0)
            app = vt.App([iso.file('notes.txt', 'release check\n')], env=dict(os.environ, VINATEXT_RELEASE_CHECK_URL=server.url))
            try:
                vt.wait(lambda: app.editor(), 15)
                modes = [{'tag': 'v' + vt.app_version()}, {'mode': '503'}, {'mode': 'json'}, {'tag': 'v9.9'}]

                def one(i):
                    server.latest = modes[i % len(modes)]
                    n = len(server.latest_requests())
                    t = time.perf_counter()
                    app.post_cmd(ID_HELP_CHECK_FOR_UPDATES)
                    h = vt.wait(lambda: [d for d in app.dialogs() if vt.txt(d) == 'Software Update'], 10)
                    took = time.perf_counter() - t
                    if h:
                        vt.post(h[0], vt.TDM_CLICK_BUTTON, IDCANCEL)
                        vt.wait(lambda: not u.IsWindow(vt.H(h[0])), 5)
                    vt.wait(lambda: threads_named(app.p.pid, NAME)[0] == 0, 3)
                    return bool(h), len(server.latest_requests()) - n, took

                for i in range(4): one(i)   # first use of WinHTTP, the dialogs, the fonts: not counted
                time.sleep(1)
                before = sample(app)
                results, worst = [], 0
                for i in range(40):
                    results.append(one(i))
                    t = time.time(); app.responsive(3000); worst = max(worst, time.time() - t)
                time.sleep(2)
                after = sample(app)
                s.check('S1 40 checks: each showed its result', all(r[0] for r in results), sum(1 for r in results if not r[0]))
                s.check('S1 40 checks: one request each', all(r[1] == 1 for r in results), [r[1] for r in results if r[1] != 1])
                s.metric('S1 one check, median from the command to the result', round(statistics.median(r[2] for r in results) * 1000), 'ms')
                s.metric('S1 worst UI round trip between checks', round(worst * 1000), 'ms')
                for key, unit in (('handles', ''), ('threads', ''), ('private_mb', 'MB'), ('gdi', ''), ('user', '')):
                    s.metric('S1 %s before / after 40 checks' % key, '%s / %s' % (before[key], after[key]), unit)
                s.check('S1 handles: not more than 10 above (40 checks)', after['handles'] - before['handles'] <= 10, '%d -> %d' % (before['handles'], after['handles']))
                s.check('S1 threads: not more than 2 above', after['threads'] - before['threads'] <= 2, '%d -> %d' % (before['threads'], after['threads']))
                s.check('S1 GDI and USER objects: not more than 10 above', after['gdi'] - before['gdi'] <= 10 and after['user'] - before['user'] <= 10)
                s.check('S1 private memory: not more than 4 MB above', after['private_mb'] - before['private_mb'] <= 4, '%.1f -> %.1f MB' % (before['private_mb'], after['private_mb']))
                s.check('S1 no release check thread left', threads_named(app.p.pid, NAME)[0] == 0)
            finally:
                s.check('S1 closes normally', app.close() == 0)
            s.check('no crash report', not iso.crash_reports())
        s.check('user AppData\\VinaText unchanged', not iso.user_ad_changed)
    finally:
        server.stop()
    return s.finish()


if __name__ == '__main__':
    sys.exit(main())
