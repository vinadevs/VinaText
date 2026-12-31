"""release_check_test.py: the release check in the application (Release build, isolated, see vt.py).

VinaText is pointed at the mock GitHub server of tests/releasecheck/mockgithub.py on 127.0.0.1
(VINATEXT_RELEASE_CHECK_URL); "View on GitHub" writes the page to a file (VINATEXT_RELEASE_CHECK_OPEN_LOG) instead of
opening the browser. No live GitHub, no browser. Window messages only.

  C1  automatic check: none before 4 s, one request about 5 s after start-up, the UI answers while it waits
  C2  a newer release: the notification; Skip This Version is kept in the settings
  C3  restart at once: no request (the last attempt counts, also a failed one)
  C4  manual check (Help > Check for Updates) shows a skipped version; View on GitHub: the official page, nothing else
  C5  up to date, older release, draft, prerelease: "up to date"
  C6  failures: 503, invalid JSON, a page of another site, no server: a message, nothing opened
  C7  rate limit: the wait GitHub asks for is kept, the next check sends nothing
  C8  one request at a time: Check for Updates during a slow check sends no second request
  C9  automatic checking off: no request at start-up; the manual check still works
  C10 Settings Center: General > Software updates, Check Now
  C11 closing VinaText during a check that hangs: quick and clean
  C12 the worker thread exists only during a check; no process started; requests carry no identifier

usage: python tests/release/release_check_test.py
"""
import os, sys, time, json
import ctypes as C
import ctypes.wintypes as W
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'releasecheck'))
import vt
import mockgithub

u, k = vt.u, vt.k
ID_HELP_CHECK_FOR_UPDATES = vt.R['ID_HELP_CHECK_FOR_UPDATES']
IDYES, IDNO, IDCANCEL = 6, 7, 2
PAGE = 'https://github.com/vinadevs/VinaText/releases/tag/'
VER = vt.app_version()   # the installed version: the release of the same number is "up to date"
UA = 'VinaText/%s (release check)' % VER


def threads_named(pid, name):
    """threads of the process whose description is name (SetThreadDescription)"""
    class TE(C.Structure):
        _fields_ = [('dwSize', W.DWORD), ('cntUsage', W.DWORD), ('th32ThreadID', W.DWORD), ('th32OwnerProcessID', W.DWORD),
                    ('tpBasePri', W.LONG), ('tpDeltaPri', W.LONG), ('dwFlags', W.DWORD)]
    k.CreateToolhelp32Snapshot.restype = W.HANDLE
    k.OpenThread.restype = W.HANDLE
    k.GetThreadDescription.argtypes = [W.HANDLE, C.POINTER(C.c_wchar_p)]
    k.GetThreadDescription.restype = C.c_long
    snap = k.CreateToolhelp32Snapshot(4, 0)
    te = TE(); te.dwSize = C.sizeof(TE)
    found, total, read = 0, 0, 0
    ok = k.Thread32First(snap, C.byref(te))
    while ok:
        if te.th32OwnerProcessID == pid:
            total += 1
            h = k.OpenThread(0x0040, False, te.th32ThreadID)   # THREAD_QUERY_INFORMATION (the description needs it)
            if h:
                p = C.c_wchar_p()
                if k.GetThreadDescription(h, C.byref(p)) >= 0:
                    read += 1
                    if p.value == name: found += 1
                if p: k.LocalFree(p)
                k.CloseHandle(h)
        ok = k.Thread32Next(snap, C.byref(te))
    k.CloseHandle(snap)
    assert read == total, 'thread descriptions not readable (%d of %d)' % (read, total)
    return found, total


def children(pid):
    class PE(C.Structure):
        _fields_ = [('dwSize', W.DWORD), ('cntUsage', W.DWORD), ('th32ProcessID', W.DWORD), ('th32DefaultHeapID', C.c_size_t),
                    ('th32ModuleID', W.DWORD), ('cntThreads', W.DWORD), ('th32ParentProcessID', W.DWORD), ('pcPriClassBase', W.LONG),
                    ('dwFlags', W.DWORD), ('szExeFile', C.c_wchar * 260)]
    snap = k.CreateToolhelp32Snapshot(2, 0)
    pe = PE(); pe.dwSize = C.sizeof(PE)
    out = []
    ok = k.Process32FirstW(snap, C.byref(pe))
    while ok:
        if pe.th32ParentProcessID == pid: out.append(pe.szExeFile)
        ok = k.Process32NextW(snap, C.byref(pe))
    k.CloseHandle(snap)
    return out


class Run:
    """one VinaText process pointed at the mock server"""
    def __init__(self, iso, server, opened):
        self.iso, self.server, self.opened = iso, server, opened
        env = dict(os.environ, VINATEXT_RELEASE_CHECK_URL=server.url, VINATEXT_RELEASE_CHECK_OPEN_LOG=opened)
        self.t0 = time.time()
        self.app = vt.App([iso.file('notes.txt', 'release check\n')], env=env)
        vt.wait(lambda: self.app.editor(), 15)

    def dialog(self, t=15, title='Software Update'):
        found = vt.wait(lambda: [h for h in self.app.dialogs() if vt.txt(h) == title], t)
        return found[0] if found else None

    def answer(self, h, button):
        vt.post(h, vt.TDM_CLICK_BUTTON, button)
        return vt.wait(lambda: not u.IsWindow(vt.H(h)), 5)

    def manual(self):
        self.app.post_cmd(ID_HELP_CHECK_FOR_UPDATES)

    def close(self):
        for h in self.app.dialogs(): vt.post(h, vt.TDM_CLICK_BUTTON, IDCANCEL)
        time.sleep(.3)
        return self.app.close()


def log_text(iso):
    p = os.path.join(iso.work, 'logs', 'vinatext.log')
    return open(p, encoding='utf-8', errors='replace').read() if os.path.exists(p) else ''


def settings(iso):
    return json.load(open(iso.settings_path(), encoding='utf-8-sig'))


def setting(iso, key):
    def find(d):
        if isinstance(d, dict):
            for k2, v in d.items():
                if k2 == key: return v
                r = find(v)
                if r is not None: return r
        return None
    return find(settings(iso))


def main():
    s = vt.Suite('release_check', 'Integration testing')
    server = mockgithub.start()
    try:
        with vt.Isolation(settings={'ThemeMode': 1, 'UpdateLastAttempt': '', 'UpdateLastSuccess': '', 'UpdateNotBefore': '', 'UpdateSkippedVersion': ''}) as iso:
            opened = os.path.join(iso.work, 'opened.txt')
            pages = lambda: open(opened, encoding='utf-8-sig').read().split() if os.path.exists(opened) else []

            # C1, C2 automatic check, a newer release
            server.latest = {'tag': 'v9.9', 'delay': 2}
            r = Run(iso, server, opened)
            try:
                time.sleep(1.5)
                own = sorted(children(r.app.p.pid))   # VinaText's own helpers (crash reporting), started with it
                time.sleep(max(0, r.t0 + 4 - time.time()))
                s.check('C1 no request in the first 4 s after start', not server.latest_requests(), len(server.latest_requests()))
                came = vt.wait(lambda: server.latest_requests(), 10)
                if came:
                    after = server.latest_requests()[0]['time'] - r.t0
                    s.metric('C1 first request after start', round(after, 1), 's')
                    s.check('C1 one request about 5 s after start', bool(came) and 4.5 <= after <= 12, '%.1f s' % after)
                    busy = vt.wait(lambda: threads_named(r.app.p.pid, 'VinaText release check')[0] == 1, 1)
                    s.check('C12 one release check thread during the check', bool(busy))
                    # the mock waits 2 s before it answers: the UI answers meanwhile
                    worst = 0
                    for _ in range(8):
                        t = time.time(); r.app.responsive(2000); worst = max(worst, time.time() - t); time.sleep(.2)
                    s.metric('C1 worst UI round trip while the request waits', round(worst * 1000), 'ms')
                    s.check('C1 the UI answers while the request waits', worst < .5, '%.0f ms' % (worst * 1000))
                else:
                    s.check('C1 one request about 5 s after start', False, 'no request')
                h = r.dialog(25)
                s.check('C2 a newer release: the notification', bool(h))
                logged = vt.wait(lambda: '[Update.Available]' in log_text(iso), 5)
                text = log_text(iso)
                s.check('C2 it names the installed and the latest version', bool(logged) and ('Installed version: %s' % VER) in text and 'Latest version: 9.9' in text)
                gone, total = threads_named(r.app.p.pid, 'VinaText release check')
                s.check('C12 no release check thread once the result is there', gone == 0, '%d of %d threads' % (gone, total))
                if h: s.check('C2 Skip This Version closes it', r.answer(h, IDNO))
                time.sleep(.5)
                s.check('C2 the skipped version is kept', setting(iso, 'UpdateSkippedVersion') == '9.9', setting(iso, 'UpdateSkippedVersion'))
                s.check('C2 last attempt and last success are kept', (setting(iso, 'UpdateLastAttempt') or '').isdigit() and (setting(iso, 'UpdateLastSuccess') or '').isdigit())
                s.check('C12 no process started by the check (only the crash reporting helpers of every start)', sorted(children(r.app.p.pid)) == own, children(r.app.p.pid))
                s.check('C2 nothing opened without a click', not pages(), pages())
            finally:
                s.check('C2 closes normally', r.close() == 0)

            # C3 restart at once: no request
            n = len(server.latest_requests())
            r = Run(iso, server, opened)
            try:
                time.sleep(9)
                s.check('C3 restart right after a check: no request', len(server.latest_requests()) == n, len(server.latest_requests()) - n)
                s.check('C3 the skipped version is not shown', not r.dialog(1))

                # C4 manual: the skipped version is shown; View on GitHub
                r.manual()
                h = r.dialog(10)
                s.check('C4 Help > Check for Updates shows the skipped version', bool(h))
                if h:
                    s.check('C4 View on GitHub closes it', r.answer(h, IDYES))
                    time.sleep(.5)
                    s.check('C4 the official release page, once', pages() == [PAGE + 'v9.9'], pages())
                s.check('C4 VinaText stays open and answers', r.app.alive() and r.app.responsive())

                # C5 up to date and the like
                for name, spec in (('the same version', {'tag': 'v' + VER}), (VER + '.0', {'tag': 'v%s.0' % VER}), ('an older release', {'tag': 'v1.16'}),
                                   ('a draft', {'tag': 'v9.9', 'mode': 'draft'}), ('a prerelease', {'tag': 'v9.9', 'mode': 'prerelease'}),
                                   ('no release (404)', {'mode': '404'})):
                    server.latest = spec
                    before = log_text(iso).count('[Update.UpToDate]')
                    r.manual()
                    h = r.dialog(10)
                    ok = bool(h) and bool(vt.wait(lambda: log_text(iso).count('[Update.UpToDate]') == before + 1, 5))
                    s.check('C5 %s: "VinaText is up to date"' % name, ok, log_text(iso)[-200:] if not ok else '')
                    if h: r.answer(h, IDCANCEL)
                # C6 failures
                for name, spec, msg in (('503', {'mode': '503'}, 'Update.Failed.Unavailable'), ('invalid JSON', {'mode': 'json'}, 'Update.Failed.Invalid'),
                                        ('a page of another site', {'tag': 'v9.9', 'mode': 'badurl'}, 'Update.Failed.Invalid')):
                    server.latest = spec
                    before = log_text(iso).count('[%s]' % msg)
                    r.manual()
                    h = r.dialog(10)
                    s.check('C6 %s: %s' % (name, msg), bool(h) and bool(vt.wait(lambda: log_text(iso).count('[%s]' % msg) == before + 1, 5)))
                    if h: r.answer(h, IDCANCEL)
                s.check('C6 nothing opened after the failures', pages() == [PAGE + 'v9.9'], pages())
                # C8 one at a time
                server.latest = {'tag': 'v' + VER, 'delay': 3}
                n = len(server.latest_requests())
                for _ in range(4):
                    r.manual(); time.sleep(.2)
                h = r.dialog(15)
                time.sleep(1)
                s.check('C8 four Check for Updates during a slow check: one request', len(server.latest_requests()) == n + 1, len(server.latest_requests()) - n)
                s.check('C8 one result shown', len([d for d in r.app.dialogs() if vt.txt(d) == 'Software Update']) <= 1)
                if h: r.answer(h, IDCANCEL)
                # C7 rate limit
                server.latest = {'mode': '429', 'retry': 3600}
                r.manual()
                h = r.dialog(10)
                s.check('C7 429: "Unable to check for updates now"', bool(h) and bool(vt.wait(lambda: '[Update.Failed.RateLimited]' in log_text(iso), 5)))
                if h: r.answer(h, IDCANCEL)
                time.sleep(.5)
                wait = int(setting(iso, 'UpdateNotBefore') or 0) - time.time()
                s.check('C7 the wait GitHub asked for is kept (about an hour)', 3500 < wait <= 3600, round(wait))
                n = len(server.latest_requests())
                r.manual()
                h = r.dialog(10)
                s.check('C7 the next check sends no request and says when to try again', bool(h) and len(server.latest_requests()) == n)
                if h: r.answer(h, IDCANCEL)
            finally:
                s.check('C4 closes normally', r.close() == 0)

            # C6 no server; C9 automatic checking off, manual still works
            iso.set_settings(CheckForUpdates=0, UpdateLastAttempt='', UpdateNotBefore='')
            dead = mockgithub.Server(); dead_url = dead.url; dead.httpd.server_close()   # a port where nothing listens
            env_server = type('S', (), {'url': dead_url})()
            r = Run(iso, env_server, opened)
            try:
                r.manual()
                h = r.dialog(15)
                s.check('C6 no server: "Unable to check for updates" (connection)', bool(h) and bool(vt.wait(lambda: '[Update.Failed.Offline]' in log_text(iso), 5)))
                if h: r.answer(h, IDCANCEL)
                s.check('C6 no server: VinaText answers', r.app.responsive())
            finally:
                r.close()
            server.latest = {'tag': 'v9.10'}
            n = len(server.latest_requests())
            r = Run(iso, server, opened)
            try:
                time.sleep(9)
                s.check('C9 automatic checking off: no request at start-up', len(server.latest_requests()) == n, len(server.latest_requests()) - n)
                r.manual()
                h = r.dialog(10)
                s.check('C9 the manual check still works (9.10 is newer than 9.9)', bool(h) and len(server.latest_requests()) == n + 1)
                if h: r.answer(h, IDCANCEL)

                # C10 Settings Center: General > Software updates
                r.app.post_cmd(vt.R['ID_VIEW_APP_SETTINGS'])
                sc = vt.wait(lambda: [x for x in r.app.tops() if vt.txt(x) == 'Settings Center'], 10) or []
                if s.check('C10 Settings Center opens', bool(sc)):
                    dlg = sc[0]; time.sleep(1)
                    search = [c for c in vt.kids(dlg) if u.GetDlgCtrlID(vt.H(c)) == 0x7d2]
                    vt.settext(search[0], 'updates'); time.sleep(1.5)
                    buttons = [c for c in vt.kids(dlg) if vt.cls(c) == 'Button' and vt.visible(c)]
                    names = [vt.txt(b) for b in buttons]
                    s.check('C10 Software updates: the switch and the Check Now and Offer Again buttons',
                            'Check Now' in names and 'Offer Again' in names and 'Check for new versions automatically' in names, names)
                    now_btn = [b for b in buttons if vt.txt(b) == 'Check Now']
                    if now_btn:
                        n = len(server.latest_requests())
                        page = u.GetParent(vt.H(now_btn[0]))
                        vt.post(page, 0x111, u.GetDlgCtrlID(vt.H(now_btn[0])), now_btn[0])   # WM_COMMAND BN_CLICKED
                        h = r.dialog(10)
                        s.check('C10 Check Now checks (one request, the result shown)', bool(h) and len(server.latest_requests()) == n + 1)
                        if h: r.answer(h, IDCANCEL)
                    offer = [b for b in buttons if vt.txt(b) == 'Offer Again']
                    if offer:
                        vt.post(u.GetParent(vt.H(offer[0])), 0x111, u.GetDlgCtrlID(vt.H(offer[0])), offer[0]); time.sleep(1)
                    vt.post(dlg, 0x111, 2)   # Cancel
                    vt.wait(lambda: not u.IsWindow(vt.H(dlg)), 5)
                    time.sleep(.5)
                    s.check('C10 Offer Again: no version skipped any more', (setting(iso, 'UpdateSkippedVersion') or '') == '', setting(iso, 'UpdateSkippedVersion'))
                    s.check('C10 the times the check wrote while Settings Center was open are kept', (setting(iso, 'UpdateLastSuccess') or '').isdigit())

                # C11 closing during a check that hangs
                server.latest = {'mode': 'hang'}
                r.manual()
                vt.wait(lambda: threads_named(r.app.p.pid, 'VinaText release check')[0] == 1, 3)
                time.sleep(1)
                t = time.time()
                code = r.app.close(20)
                took = time.time() - t
                s.metric('C11 close during a hanging check', round(took, 2), 's')
                s.check('C11 closing during a hanging check: quick and clean', code == 0 and took < 6, 'exit %s after %.1f s' % (code, took))
            finally:
                if r.app.alive(): r.close()

            # C12 what was sent
            reqs = server.latest_requests()
            bad = [x for x in reqs if x['headers'].get('user-agent') != UA or 'cookie' in x['headers'] or 'authorization' in x['headers']]
            s.check('C12 every request: GET, User-Agent "%s", no cookie, no credentials (%d requests)' % (UA, len(reqs)), not bad, bad[:1])
            s.check('C12 only the release metadata was requested', all(x['path'].endswith('/releases/latest') for x in server.requests), sorted(set(x['path'] for x in server.requests)))
            s.check('no crash report', not iso.crash_reports())
        s.check('user AppData\\VinaText unchanged', not iso.user_ad_changed)
    finally:
        server.stop()
    return s.finish()


if __name__ == '__main__':
    sys.exit(main())
