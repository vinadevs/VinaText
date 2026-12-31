"""stress_test.py: repeated crashes, retention under pressure, two VinaText processes at once (Release build).

Same isolation as vinatext_crash_test.py: AppData and the VinaText registry key are backed up and restored, crash
reports go to a temporary folder, every start opens a temporary file, window messages go only to the test processes.

  1. 12 crashes in a row with the warning off and at most 4 reports: the folder never holds more than 4 + the newest,
     no handler or monitor is left behind, every start still works
  2. two VinaText processes (the second one in safe mode, which never hands over to a running window): each has its own handler and monitor; a crash of one shows one warning, for that
     process only; the other keeps running and closes normally

usage: python tests/crash/stress_test.py
"""
import os, sys, time, shutil, tempfile, subprocess
os.environ.setdefault('VINATEXT_RELEASE_CHECK_URL', 'off')   # no request to GitHub from the tests (tests/releasecheck: a mock server)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.argv = sys.argv[:1]
import vinatext_crash_test as V
T = V.T

results = []
def check(name, ok, detail=''):
    results.append(bool(ok))
    print('%s  %s %s' % ('ok  ' if ok else 'FAIL', name, detail))


def main():
    if V.processes('VinaText.exe'): raise SystemExit('another VinaText is running: not started')
    if V.ours('VinaTextCrashReporter.exe'): raise SystemExit('a VinaText crash reporter is running: not started')
    bak = os.path.join(tempfile.gettempdir(), 'VinaText.Test.CrashStress.AppData')
    # a backup left here is from a run that was interrupted before it could put the user's data back: that backup is
    # the user's data, the folder now holds test settings. Put it back first, never throw it away.
    if os.path.exists(bak):
        print('restoring the user data saved by an interrupted run (%s)' % bak)
        shutil.rmtree(V.AD, ignore_errors=True); shutil.copytree(bak, V.AD); shutil.rmtree(bak)
    shutil.copytree(V.AD, bak)
    work = tempfile.mkdtemp(prefix='vt-crash-stress-')
    regbak = os.path.join(work, 'registry.reg')
    subprocess.run(['reg', 'export', r'HKCU\Software\VinaText-Vinadevs', regbak, '/y'], capture_output=True)
    db = os.path.join(work, 'db')
    doc = os.path.join(work, 'note.txt'); open(doc, 'wb').write(b'stress\r\n')
    env = {'VINATEXT_CRASH_REPORTS_DIR': db}
    runs = []
    try:
        V.settings(ThemeMode=1, LogDirectory=os.path.join(work, 'logs'), CrashCaptureEnabled=1, CrashShowWarning=0,
                   CrashNotifyUnreviewed=0, CrashMaxReports=4)
        shutil.rmtree(os.path.join(V.AD, 'backup'), ignore_errors=True)

        print('-- 1. repeated crashes')
        kinds = ['access-violation', 'cpp-exception', 'abort', 'thread-access-violation']
        most, exits, t0 = 0, [], time.time()
        for i in range(12):
            r = V.Run([doc], env, crash=kinds[i % len(kinds)]); runs.append(r)
            exits.append(r.exit_code(60))
            V.wait(lambda: not V.ours('VinaTextCrashReporter.exe') and not V.ours('crashpad_handler.exe'), 20)
            most = max(most, len(V.reports(db)))
        check('every run crashed with an exception code', all(e and e >= 0xC0000000 for e in exits), ' '.join('%08X' % (e or 0) for e in exits))
        check('never more than 4 reports + the newest', most <= 5, 'at most %d' % most)
        check('no handler or monitor left behind', not V.ours('VinaTextCrashReporter.exe') and not V.ours('crashpad_handler.exe'))
        r = V.Run([doc], env); runs.append(r)
        time.sleep(3)
        check('the next start works and prunes to 4', r.main is not None and len(V.reports(db)) <= 4, '%d reports, %.0f s for 12 crashes' % (len(V.reports(db)), time.time() - t0))
        T.post(r.main, V.WM_CLOSE); r.exit_code(30)

        print('-- 2. two processes')
        V.settings(CrashShowWarning=1)
        a = V.Run([doc], env); runs.append(a)
        # a second start hands its files to the running window; /safeMode (as Restart VinaText after a crash) starts its own
        b = V.Run([doc, '/safeMode'], env, crash='access-violation@running'); runs.append(b)
        V.wait(lambda: len(V.ours('VinaTextCrashReporter.exe')) == 2, 5)
        handlers = V.ours('crashpad_handler.exe'); monitors = V.ours('VinaTextCrashReporter.exe')
        check('two windows, two handlers, two monitors', a.main and b.main and len(handlers) == 2 and len(monitors) == 2,
              '%d handlers, %d monitors' % (len(handlers), len(monitors)))
        code = b.exit_code(60)
        dlg = V.crash_dialog(30)
        time.sleep(2)
        dialogs = V.windows_of([p[0] for p in V.ours('VinaTextCrashReporter.exe')], V.CRASH_TITLE)
        check('the crashed process gets one warning', code == 0xC0000005 and dlg and len(dialogs) == 1, 'exit=%08X, %d warnings' % (code or 0, len(dialogs)))
        check('the other keeps running', a.p.poll() is None and T.u.IsWindow(T.H(a.main)))
        if dlg: V.close_dialog(dlg)
        T.post(a.main, V.WM_CLOSE)
        check('the other closes normally, without a warning', a.exit_code(30) == 0 and V.crash_dialog(4) is None)
        check('nothing left behind', V.wait(lambda: not V.ours('VinaTextCrashReporter.exe') and not V.ours('crashpad_handler.exe'), 15))
    finally:
        for r in runs: r.kill()
        for pid, _, _ in V.ours('VinaTextCrashReporter.exe'): subprocess.run(['taskkill', '/F', '/PID', str(pid)], capture_output=True)
        time.sleep(1)
        shutil.rmtree(V.AD); shutil.copytree(bak, V.AD); shutil.rmtree(bak)
        if os.path.exists(regbak):
            subprocess.run(['reg', 'delete', r'HKCU\Software\VinaText-Vinadevs', '/f'], capture_output=True)
            subprocess.run(['reg', 'import', regbak], capture_output=True)
        shutil.rmtree(work, ignore_errors=True)
    print('\n%d passed, %d failed' % (results.count(True), results.count(False)))
    sys.exit(0 if all(results) else 1)


if __name__ == '__main__':
    main()
