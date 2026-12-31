"""vinatext_crash_test.py: crash reporting of the Release VinaText (Crashpad, monitor, crash warning, manager).

Isolation: bin/x64/Release/AppData is backed up and restored; crash reports go to a temporary folder
(VINATEXT_CRASH_REPORTS_DIR) and the log to a temporary folder (LogDirectory setting). Every start opens a temporary
file. Window messages go only to VinaText's own test processes (VinaText.exe, VinaTextCrashReporter.exe started by
it). The Restart button is not pressed (it starts VinaText without files) and Copy is not pressed (clipboard).
Crashes are injected with VINATEXT_CRASH_TEST=<kind>[@startup|@running|@shutdown] (src/CrashReporting.cpp).

usage: python tests/crash/vinatext_crash_test.py [--screenshots <folder>]
"""
import os, sys, json, time, shutil, tempfile, subprocess
import ctypes as C
import ctypes.wintypes as W
os.environ.setdefault('VINATEXT_RELEASE_CHECK_URL', 'off')   # no request to GitHub from the tests (tests/releasecheck: a mock server)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'markdown'))
import app_test as T

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
B = os.path.join(ROOT, 'bin', 'x64', 'Release')
AD = os.path.join(B, 'AppData')
EXE = os.path.join(B, 'VinaText.exe')
WM_COMMAND, WM_CLOSE, BM_GETCHECK, LVM_GETITEMCOUNT = 0x111, 0x10, 0xF0, 0x1004
IDCANCEL = 2
IDC = dict(version=1004, os=1005, exception=1006, module=1007, status=1008, safemode=1009, details=1010, github=1015, text=1017, list=1021)
ID_HELP_REPORT_CRASH = 37541
CRASH_TITLE = 'VinaText has encountered an unexpected error'
SHOTS = sys.argv[sys.argv.index('--screenshots') + 1] if '--screenshots' in sys.argv else None

results = []
def check(name, ok, detail=''):
    results.append(bool(ok))
    print('%s  %s %s' % ('ok  ' if ok else 'FAIL', name, detail))


def processes(name):
    """[(pid, command line, executable)] of a process name"""
    q = ("Get-CimInstance Win32_Process -Filter \"Name='%s'\" | ForEach-Object { '{0}|{1}|{2}' -f $_.ProcessId, $_.ExecutablePath, $_.CommandLine }" % name)
    out = subprocess.run(['powershell', '-NoProfile', '-Command', q], capture_output=True, text=True, encoding='mbcs', errors='replace').stdout
    r = []
    for line in out.splitlines():
        parts = line.split('|', 2)
        if len(parts) == 3 and parts[0].strip().isdigit(): r.append((int(parts[0]), parts[2], parts[1]))
    return r

def ours(name):
    return [p for p in processes(name) if os.path.normcase(p[2] or '') == os.path.normcase(os.path.join(B, name))]

def windows_of(pids, title=None):
    r = []
    def f(h, l):
        d = W.DWORD(); T.u.GetWindowThreadProcessId(T.H(h), C.byref(d))
        if d.value in pids and T.u.IsWindowVisible(T.H(h)) and (title is None or T.txt(h) == title): r.append(h)
        return True
    T.u.EnumWindows(T.CB(f), None)
    return r

def shot(h, path):
    """the dialog as it is on screen (PrintWindow leaves out its controls), exactly its visible frame, on top"""
    from PIL import ImageGrab
    T.u.SetWindowPos(T.H(h), T.H(-1), 0, 0, 0, 0, 0x13)      # HWND_TOPMOST, no move/size/activate
    time.sleep(1.2)
    r = W.RECT()
    C.windll.dwmapi.DwmGetWindowAttribute(T.H(h), 9, C.byref(r), C.sizeof(r))   # DWMWA_EXTENDED_FRAME_BOUNDS
    ImageGrab.grab(bbox=(r.left, r.top, r.right, r.bottom), all_screens=True).save(path)
    T.u.SetWindowPos(T.H(h), T.H(-2), 0, 0, 0, 0, 0x13)

def wait(f, t):
    end = time.time() + t
    while time.time() < end:
        v = f()
        if v: return v
        time.sleep(.2)
    return f()

def item(dlg, idc):
    """text of a control of the reporter: WM_GETTEXT (GetWindowText does not read edit controls of other processes)"""
    h = T.u.GetDlgItem(T.H(dlg), idc)
    n = T.u.SendMessageW(h, 0x0E, 0, 0)             # WM_GETTEXTLENGTH
    b = C.create_unicode_buffer(n + 2)
    T.u.SendMessageW(h, 0x0D, n + 2, b)             # WM_GETTEXT
    return b.value

def reports(db):
    d = os.path.join(db, 'reports')
    return sorted(f for f in os.listdir(d) if f.endswith('.dmp')) if os.path.isdir(d) else []

def review(db):
    p = os.path.join(db, 'review-state.json')
    return json.load(open(p, encoding='utf-8'))['reports'] if os.path.exists(p) else {}

def theme_file(db):
    """reporter-theme.ini as a dict (empty when it is missing)"""
    p = os.path.join(db, 'reporter-theme.ini')
    if not os.path.exists(p): return {}
    return dict(l.split('=', 1) for l in open(p, encoding='ascii').read().splitlines() if '=' in l and not l.startswith(';'))

def pixel(h, x, y):
    """color of a point of a window as it is on screen"""
    from PIL import ImageGrab
    r = W.RECT(); T.u.GetWindowRect(T.H(h), C.byref(r))
    return ImageGrab.grab(bbox=(r.left + x, r.top + y, r.left + x + 1, r.top + y + 1), all_screens=True).getpixel((0, 0))[:3]

def settings(**values):
    F = os.path.join(AD, 'vinatext-app-settings.json')
    doc = json.load(open(F, encoding='utf-8')); v = doc['VinaText Setting']
    v['DisplayLanguage'] = 'en-US'          # the checks look for English texts; the user's own choice comes back afterwards
    v.update({k: str(x) for k, x in values.items()})
    json.dump(doc, open(F, 'w', encoding='utf-8'), indent=4)


class Run:
    """one VinaText process with an optional injected crash"""
    def __init__(self, files, env, crash=None, wait_window=True):
        e = dict(os.environ); e.update(env)
        e.pop('VINATEXT_CRASH_TEST', None)
        if crash: e['VINATEXT_CRASH_TEST'] = crash
        self.p = subprocess.Popen([EXE] + files, cwd=B, env=e)
        self.app = T.App.__new__(T.App); self.app.p = self.p
        self.main = None
        if wait_window:
            m = wait(lambda: [h for h in self.app.tops() if T.u.GetMenu(T.H(h))] or (self.p.poll() is not None and ['exit']), 60)
            self.main = m[0] if m and m[0] != 'exit' else None

    def exit_code(self, t=60):
        try: return self.p.wait(t) & 0xFFFFFFFF
        except subprocess.TimeoutExpired: return None

    def kill(self):
        if self.p.poll() is None: self.p.kill(); self.p.wait()


def crash_dialog(t=30):
    pids = [p[0] for p in ours('VinaTextCrashReporter.exe')]
    w = wait(lambda: windows_of([p[0] for p in ours('VinaTextCrashReporter.exe')], CRASH_TITLE), t)
    return w[0] if w else None

def close_dialog(h):
    T.post(h, WM_COMMAND, IDCANCEL)
    return wait(lambda: not T.u.IsWindow(T.H(h)), 10)


def main():
    if processes('VinaText.exe'): raise SystemExit('another VinaText is running: not started')
    if ours('VinaTextCrashReporter.exe'): raise SystemExit('a VinaText crash reporter is running: not started')
    bak = os.path.join(tempfile.gettempdir(), 'VinaText.Test.Crash.AppData')
    # a backup left here is from a run that was interrupted before it could put the user's data back: that backup is
    # the user's data, the folder now holds test settings. Put it back first, never throw it away.
    if os.path.exists(bak):
        print('restoring the user data saved by an interrupted run (%s)' % bak)
        shutil.rmtree(AD, ignore_errors=True); shutil.copytree(bak, AD); shutil.rmtree(bak)
    shutil.copytree(AD, bak)
    work = tempfile.mkdtemp(prefix='vt-crash-')
    # the window and workspace state VinaText writes when it closes (restored at the end)
    regbak = os.path.join(work, 'registry.reg')
    subprocess.run(['reg', 'export', r'HKCU\Software\VinaText-Vinadevs', regbak, '/y'], capture_output=True)
    db = os.path.join(work, 'crash reports ü')        # spaces and non-ASCII characters
    logs = os.path.join(work, 'logs')
    doc = os.path.join(work, 'note.txt')
    open(doc, 'wb').write(b'crash test document\r\n')
    env = {'VINATEXT_CRASH_REPORTS_DIR': db}
    r = None
    try:
        # no previous session (the workspace of the backed-up AppData stays untouched), test log folder
        settings(ThemeMode=1, DarkTheme='vinatext-dark', LightTheme='vinatext-light', LogDirectory=logs, CrashCaptureEnabled=1, CrashShowWarning=1, CrashNotifyUnreviewed=1)
        for n in ('backup',):
            shutil.rmtree(os.path.join(AD, n), ignore_errors=True)

        print('-- 1. normal start and close')
        t0 = time.time()
        r = Run([doc], env)
        check('VinaText starts with crash capture', r.main is not None, '(%.1f s to the main window)' % (time.time() - t0))
        def menu_items(menu):
            r = []
            for i in range(T.u.GetMenuItemCount(T.H(menu))):
                b = C.create_unicode_buffer(200); T.u.GetMenuStringW(T.H(menu), i, b, 200, 0x400)   # MF_BYPOSITION
                r.append(b.value)
            return r
        bar = T.u.GetMenu(T.H(r.main)) if r.main else None
        tops = menu_items(bar) if bar else []
        help_items = menu_items(T.u.GetSubMenu(T.H(bar), tops.index('&Help'))) if '&Help' in tops else []
        check('Help menu: Report a Bug and Report a Crash only', [x for x in help_items if 'Crash' in x or 'Bug' in x] == ['Report a &Bug', 'Report a &Crash...'], str(help_items))
        handlers = wait(lambda: ours('crashpad_handler.exe'), 10)
        monitors = wait(lambda: ours('VinaTextCrashReporter.exe'), 10)
        check('one crash handler runs', len(handlers) == 1, str(len(handlers)))
        check('one monitor runs, for this process', len(monitors) == 1 and ('--pid %d ' % r.p.pid) in monitors[0][1] and '--monitor' in monitors[0][1])
        check('the handler has no upload URL', handlers and '--url' not in handlers[0][1] and '--no-periodic-tasks' in handlers[0][1], handlers[0][1][-120:] if handlers else '')
        check('the monitor gets an inherited process handle', monitors and '--handle ' in monitors[0][1])
        time.sleep(4)
        settings_file = os.path.join(db, 'settings.dat')
        check('the crash database exists (settings written)', os.path.exists(settings_file))
        acl = subprocess.run(['icacls', db], capture_output=True, text=True, encoding='mbcs', errors='replace').stdout
        entries = [l.strip() for l in acl.replace(db, '').splitlines() if ':(' in l]
        who = sorted(set(e.split(':(')[0].strip().split('\\')[-1] for e in entries))
        check('the report folder is private (you and SYSTEM only, not inherited)', len(entries) >= 1 and all('(I)' not in e for e in entries)
              and set(who) <= {os.environ.get('USERNAME', ''), 'SYSTEM'}, '%d entries' % len(entries))
        th = theme_file(db)
        keys = ('back', 'card', 'side', 'border', 'text', 'secondary', 'accent', 'accentText', 'field', 'hover', 'selection', 'error', 'titleBack', 'titleText', 'titleBorder')
        check('the crash reporter gets the theme colors (dark theme)', th.get('version') == '1' and th.get('themed') == '1' and th.get('dark') == '1'
              and all(len(th.get(k, '')) == 6 for k in keys), str({k: th.get(k) for k in ('dark', 'back', 'accent')}))
        T.post(r.main, WM_CLOSE)
        code = r.exit_code(30)
        check('closes normally', code == 0, str(code))
        gone = wait(lambda: not ours('VinaTextCrashReporter.exe') and not ours('crashpad_handler.exe'), 15)
        check('monitor and handler end with VinaText (no orphans)', gone)
        check('no crash report, no crash warning', reports(db) == [] and not windows_of([p[0] for p in ours('VinaTextCrashReporter.exe')]))

        print('-- 2. crashes')
        cases = [
            ('access-violation', 0xC0000005, 'Access violation', True, 'running'),
            ('cpp-exception', 0xE06D7363, 'Unhandled C++ exception', True, 'running'),
            ('stack-overflow', 0xC00000FD, 'Stack overflow', True, 'running'),
            ('abort', 0xE0564101, 'Abort', True, 'running'),
            ('thread-access-violation', 0xC0000005, 'Access violation', True, 'running'),
            ('assert', 0xE0564101, 'Abort', True, 'running'),
            ('access-violation@startup', 0xC0000005, 'Access violation', True, 'startup'),
            ('fail-fast', 0xC0000409, 'Fail-fast (security check)', False, 'running'),
        ]
        for kind, code, category, dump, phase in cases:
            before = reports(db)
            r = Run([doc], env, crash=kind, wait_window=(phase != 'startup'))
            got = r.exit_code(60)
            dlg = crash_dialog(30)
            after = reports(db)
            new = [f for f in after if f not in before]
            ok = got == code and dlg is not None and bool(new) == dump
            exc = item(dlg, IDC['exception']) if dlg else ''
            status = item(dlg, IDC['status']) if dlg else ''
            ok = ok and exc.startswith(category)
            ok = ok and (status.startswith('Saved on this computer') if dump else status.startswith('Not generated'))
            if dump and new:
                ok = ok and status.endswith('(ID %s)' % new[0][:8]) and review(db).get(new[0][:-4]) == 'reviewed'
            if phase == 'startup' and dlg:
                ok = ok and T.send(T.u.GetDlgItem(T.H(dlg), IDC['safemode']), BM_GETCHECK) == 1
            check('%-26s' % kind, ok, 'exit=0x%08X  exception="%s"  module="%s"  status="%s"' % (got or 0, exc, item(dlg, IDC['module']) if dlg else '', status))
            if SHOTS and dlg and kind == 'access-violation':
                os.makedirs(SHOTS, exist_ok=True)
                shot(dlg, os.path.join(SHOTS, 'crash_warning.png'))
                T.post(dlg, WM_COMMAND, IDC['details'])
                d2 = wait(lambda: [h for h in windows_of([p[0] for p in ours('VinaTextCrashReporter.exe')], 'Crash Report Details')], 10)
                if d2:
                    text = item(d2[0], IDC['text'])
                    check('details: shareable summary and local information are separate', 'DIAGNOSTIC SUMMARY (shareable)' in text and 'LOCAL INFORMATION (not shared' in text)
                    check('details: no user name or folder in the shareable part', os.environ.get('USERNAME', '#').lower() not in text.split('LOCAL INFORMATION')[0].lower())
                    shot(d2[0], os.path.join(SHOTS, 'crash_details.png'))
                    close_dialog(d2[0])
                T.post(dlg, WM_COMMAND, IDC['github'])
                d3 = wait(lambda: [h for h in windows_of([p[0] for p in ours('VinaTextCrashReporter.exe')], 'Report on GitHub')], 10)
                if d3:
                    text = item(d3[0], IDC['text'])
                    check('GitHub preview: title and summary, no user name', text.startswith('Title:\r\n[Crash] VinaText') and os.environ.get('USERNAME', '#').lower() not in text.lower())
                    shot(d3[0], os.path.join(SHOTS, 'crash_github_preview.png'))
                    close_dialog(d3[0])     # Cancel: no browser, nothing sent
                check('GitHub preview cancelled: state stays reviewed', review(db).get(new[0][:-4]) == 'reviewed' if new else False)
            if dlg: close_dialog(dlg)
            check('  reporter and handler end', wait(lambda: not ours('VinaTextCrashReporter.exe') and not ours('crashpad_handler.exe'), 15))
            r.kill()

        print('-- 3. crash during shutdown')
        before = reports(db)
        r = Run([doc], env, crash='access-violation@shutdown')
        T.post(r.main, WM_CLOSE)
        got = r.exit_code(60)
        dlg = crash_dialog(30)
        new = [f for f in reports(db) if f not in before]
        check('a crash while closing is captured and shown', got == 0xC0000005 and dlg is not None and len(new) == 1, 'exit=0x%08X' % (got or 0))
        if dlg: close_dialog(dlg)
        wait(lambda: not ours('VinaTextCrashReporter.exe'), 10)

        print('-- 4. warning off: the next start mentions the report')
        settings(CrashShowWarning=0)
        before = reports(db)
        r = Run([doc], env, crash='access-violation')
        r.exit_code(60)
        time.sleep(3)
        new = [f for f in reports(db) if f not in before]
        check('no warning when it is turned off', len(new) == 1 and crash_dialog(2) is None)
        check('the report stays unreviewed', new and review(db).get(new[0][:-4]) in (None, 'unreviewed'))
        wait(lambda: not ours('VinaTextCrashReporter.exe'), 10)
        settings(CrashShowWarning=1)
        r = Run([doc], env)
        time.sleep(7)
        logtext = ''
        for f in os.listdir(logs) if os.path.isdir(logs) else []:
            logtext += open(os.path.join(logs, f), encoding='utf-8', errors='replace').read()
        check('VinaText tells about the unreviewed report at start', 'Crash.Unreviewed' in logtext and 'not reviewed' in logtext)

        print('-- 5. crash report list (Help > Report a Crash)')
        T.post(r.main, WM_COMMAND, ID_HELP_REPORT_CRASH)
        man = wait(lambda: windows_of([p[0] for p in ours('VinaTextCrashReporter.exe')], 'Report a Crash'), 15)
        n = T.send(T.u.GetDlgItem(T.H(man[0]), IDC['list']), LVM_GETITEMCOUNT) if man else -1
        check('the manager lists every report', man and n == len(reports(db)), '%d listed, %d stored' % (n, len(reports(db))))
        T.post(r.main, WM_COMMAND, ID_HELP_REPORT_CRASH)
        time.sleep(2)
        check('a second request does not open a second manager', len(windows_of([p[0] for p in ours('VinaTextCrashReporter.exe')], 'Report a Crash')) == 1)
        if man:
            T.u.SetWindowPos(T.H(man[0]), T.H(-1), 0, 0, 0, 0, 0x13); time.sleep(1)
            before = pixel(man[0], 12, 60)
            back = th.get('back', '000000')
            check('the report list is drawn in the theme', before == tuple(int(back[i:i + 2], 16) for i in (0, 2, 4)), '%s, theme %s' % (before, back))
            # VinaText applies a theme: the file is written again and the open list is told
            stamp = os.path.getmtime(os.path.join(db, 'reporter-theme.ini')); time.sleep(1.1)
            T.send(r.main, T.u.RegisterWindowMessageW('VinaText.ApplicationThemeChanged'))
            check('a theme change in VinaText rewrites the colors', os.path.getmtime(os.path.join(db, 'reporter-theme.ini')) > stamp)
            # another theme, as VinaText writes it, posted the way VinaText posts it
            light = dict(th, dark='0', back='F3F3F3', card='FFFFFF', side='F7F7F7', text='1A1A1A', field='FFFFFF')
            open(os.path.join(db, 'reporter-theme.ini'), 'w', encoding='ascii', newline='').write(''.join('%s=%s\r\n' % kv for kv in light.items()))
            T.post(man[0], T.u.RegisterWindowMessageW('VinaText.CrashReporterThemeChanged')); time.sleep(1.5)
            after = pixel(man[0], 12, 60)
            check('the open report list takes the new colors at once', after == (0xF3, 0xF3, 0xF3), str(after))
            T.u.SetWindowPos(T.H(man[0]), T.H(-2), 0, 0, 0, 0, 0x13)
            close_dialog(man[0])
        T.post(r.main, WM_CLOSE)
        check('closes normally afterwards', r.exit_code(30) == 0)
        check('no crash report from the normal close', crash_dialog(3) is None)

        print('-- 6. crash capture off, missing handler')
        settings(CrashCaptureEnabled=0)
        r = Run([doc], env)
        time.sleep(2)
        check('capture off: no handler, no monitor', r.main is not None and not ours('crashpad_handler.exe') and not ours('VinaTextCrashReporter.exe'))
        T.post(r.main, WM_CLOSE); r.exit_code(30)
        settings(CrashCaptureEnabled=1)
        handler = os.path.join(B, 'crashpad_handler.exe')
        os.rename(handler, handler + '.off')
        try:
            r = Run([doc], env)
            time.sleep(2)
            check('handler missing: VinaText still starts and works', r.main is not None and r.p.poll() is None)
            T.post(r.main, WM_CLOSE)
            check('handler missing: closes normally', r.exit_code(30) == 0)
        finally:
            os.rename(handler + '.off', handler)

        print('-- 7. safe mode (/safeMode, as Restart VinaText starts it after a crash during startup)')
        settings(AutoSaveFileWhenCloseApp=1)
        r = Run([doc], env)
        r.app.main = r.main
        T.send(r.main, WM_COMMAND, 0xE100); time.sleep(.8)               # ID_FILE_NEW
        ed = [e for e in r.app.editors() if r.app.frame_of(e) == T.send(r.app.mdi(), 0x229)]   # WM_MDIGETACTIVE
        r.app.hp = None
        pt, n = r.app.remote('SAFE-MODE-KEEP')
        T.send(ed[0], 2181, 0, pt)                                       # SCI_SETTEXT
        time.sleep(.5)
        T.post(r.main, WM_CLOSE)
        check('an unsaved document is kept at close', r.exit_code(30) == 0)
        def titles(run):
            run.app.main = run.main
            return [T.txt(f) for f in run.app.frames()]
        r = Run([doc, '/safeMode'], env)
        time.sleep(3)
        t = titles(r)
        check('safe mode: the kept document is not reopened', r.main and not any('untitled' in x for x in t) and any('note.txt' in x for x in t), str(t))
        T.post(r.main, WM_CLOSE)
        check('safe mode: closes without a question', r.exit_code(30) == 0)
        logtext = ''.join(open(os.path.join(logs, f), encoding='utf-8', errors='replace').read() for f in os.listdir(logs))
        check('safe mode: VinaText says it started in safe mode', 'Application.SafeMode' in logtext)
        r = Run([doc], env)
        time.sleep(3)
        t = titles(r)
        check('next normal start: the kept document comes back', any('untitled' in x and x.endswith('*') for x in t), str(t))
        T.post(r.main, WM_CLOSE)
        for i in range(20):                                              # the question about the untitled document: Don't Save
            if r.p.poll() is not None: break
            for h in [h for h in r.app.tops() if T.cls(h) == '#32770']: T.post(h, 0x400 + 102, 7)
            time.sleep(.5)
        r.kill()

        print('-- 8. retention')
        kept = reports(db)
        check('reports are within the limits', 0 < len(kept) <= 20, '%d reports' % len(kept))
    finally:
        if r: r.kill()
        for pid, _, _ in ours('VinaTextCrashReporter.exe'): subprocess.run(['taskkill', '/F', '/PID', str(pid)], capture_output=True)
        time.sleep(1)
        shutil.rmtree(AD); shutil.copytree(bak, AD); shutil.rmtree(bak)
        if os.path.exists(regbak):
            subprocess.run(['reg', 'delete', r'HKCU\Software\VinaText-Vinadevs', '/f'], capture_output=True)
            subprocess.run(['reg', 'import', regbak], capture_output=True)
        shutil.rmtree(work, ignore_errors=True)
    print('\n%d passed, %d failed' % (results.count(True), results.count(False)))
    sys.exit(0 if all(results) else 1)


if __name__ == '__main__':
    main()
