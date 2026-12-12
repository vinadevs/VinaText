"""release_smoke.py: a Release VinaText opens a comparison from its tab commands (window messages to the test instance only).

Select for Compare on the first file's tab, Compare with Selected on the second: the comparison tab must open, stay
responsive and leave both files unchanged. AppData of the Release folder is backed up and restored.
"""
import os, re, sys, time, hashlib, tempfile, shutil
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'markdown'))
import app_test as T

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
CID = {m.group(1): int(m.group(2)) for m in re.finditer(r'#define\s+ID_COMPARE_(\w+)\s+(\d+)', open(os.path.join(ROOT, 'src', 'Resource.h'), encoding='utf-8', errors='replace').read())}
WM_COMMAND, WM_MDIACTIVATE, WM_MDIGETACTIVE = 0x111, 0x222, 0x229


class ReleaseApp(T.App):
    def __init__(self, files):
        # the helper's start, with the Release folder
        real = os.path.join
        b = real(ROOT, 'bin', 'x64', 'Release')
        def join(*p):
            r = real(*p)
            return r.replace(real(ROOT, 'bin', 'x64', 'Debug'), b)
        os.path.join = join
        try:
            T.App.__init__(self, files)
        finally:
            os.path.join = real
        self.B, self.AD = b, real(b, 'AppData')


def main():
    d = tempfile.mkdtemp(prefix='vt-cmp-rel-')
    a, b = os.path.join(d, 'a.cpp'), os.path.join(d, 'b.cpp')
    open(a, 'w').write('int f()\n{\n    return 1;\n}\n' + ''.join('int g%d();\n' % i for i in range(50)))
    open(b, 'w').write('int f()\n{\n    return 2;\n}\n' + ''.join('int g%d();\n' % i for i in range(50) if i != 20))
    ha, hb = (hashlib.sha256(open(p, 'rb').read()).hexdigest() for p in (a, b))
    app = ReleaseApp([a, b])
    ok = True
    try:
        print('Release folder:', app.B)
        fr = {T.txt(f): f for f in app.frames() if T.txt(f)}
        T.send(app.mdi(), WM_MDIACTIVATE, fr['a.cpp']); time.sleep(.3)
        T.send(app.main, WM_COMMAND, CID['SELECT_FOR_COMPARE'])
        T.send(app.mdi(), WM_MDIACTIVATE, fr['b.cpp']); time.sleep(.3)
        t0 = time.time()
        T.send(app.main, WM_COMMAND, CID['WITH_SELECTED'])
        act = app.wait(lambda: (lambda h: h if h and '↔' in T.txt(h) else None)(T.send(app.mdi(), WM_MDIGETACTIVE)), 10)
        print('comparison tab:', T.txt(act) if act else None, '(%.0f ms)' % ((time.time() - t0) * 1000))
        ok = ok and bool(act)
        for c in ('NEXT', 'LAST', 'FIRST', 'UNIFIED', 'SHOW_ALL', 'SHOW_CONTEXT', 'SIDE_BY_SIDE', 'SWAP', 'SWAP', 'REFRESH'):
            T.send(app.main, WM_COMMAND, CID[c]); time.sleep(.2)
        # an edit attempt: the read-only message, once; Close leaves everything as it was
        panes = sorted(app.editors(), key=lambda h: T.rect(h)[0])
        ro = lambda: [h for h in app.dialogs() if T.txt(h) == 'Text Compare']
        if panes:
            for i in range(5): T.post(panes[-1], 0x102, ord('x'), 1)   # WM_CHAR, posted to the test instance's pane
            dl = app.wait(ro, 5); time.sleep(.5)
            shown = len(ro()) == 1
            print('typing shows the read-only message once:', shown); ok = ok and shown
            if dl:
                T.post(dl[0], 0x400 + 102, 2); time.sleep(.3)   # TDM_CLICK_BUTTON Close
                if T.u.IsWindow(T.H(dl[0])): T.post(dl[0], WM_COMMAND, 2)
                closed = bool(app.wait(lambda: not ro(), 5))
                print('message closed:', closed); ok = ok and closed
        alive = T.send(app.main, 0, 0, 0, 5000) is not None and app.p.poll() is None
        print('responsive after commands:', alive); ok = ok and alive
        same = (hashlib.sha256(open(a, 'rb').read()).hexdigest(), hashlib.sha256(open(b, 'rb').read()).hexdigest()) == (ha, hb)
        print('files unchanged:', same); ok = ok and same
        if act:
            T.post(act, 0x10)   # WM_CLOSE: closes without a save prompt
            gone = app.wait(lambda: not T.u.IsWindow(T.H(act)), 5)
            print('closed without a prompt:', bool(gone) and not app.dialogs()); ok = ok and bool(gone) and not app.dialogs()
    finally:
        app.close()
        shutil.rmtree(d, ignore_errors=True)
    print('PASS' if ok else 'FAIL')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
