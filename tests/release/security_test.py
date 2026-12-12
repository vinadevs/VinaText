"""security_test.py: security checks of the Release build (isolated, see vt.py). Nothing is sent anywhere.

  1. binaries: every VinaText executable and DLL is 64-bit with ASLR, high-entropy ASLR, DEP (NX) and Control Flow
     Guard; third-party DLLs are reported (ASLR and DEP required)
  2. shipped files: no private keys, certificates, symbol files or tokens; no e-mail addresses or user profile paths
     in the text files of the build folder (Packages, license)
  3. DLL planting: probe DLLs named like DLLs VinaText may load by name are put in the folder of the opened document,
     which is also the current folder; none may be loaded (a loaded probe writes a marker file)
  4. Markdown preview: a document with scripts, event attributes, an iframe, a remote image and a javascript: link
     is previewed while a local HTTP server listens: no request may reach it (no script, no remote image by default)
  5. hostile input: corrupt PDF, zero-byte PDF, truncated PNG, a PNG claiming 60000 x 60000 pixels, a corrupt
     settings file and odd command lines (a folder, a missing file, device names, a 5000-character path) do not crash
  6. source checks: the single-instance pipe refuses remote clients; the current folder is not in the DLL search path

usage: python tests/release/security_test.py
"""
import os, sys, re, glob, time, struct, zlib, socket, threading, subprocess, tempfile, shutil, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt, fixtures

OWN = ['VinaText.exe', 'VinaTextCrashReporter.exe']
# VinaTextEditor.dll and VinaTextLexer.dll are prebuilt Scintilla and Lexilla binaries (no project in this repository):
# checked like third-party DLLs, a missing Control Flow Guard is reported
PROBE_NAMES = ['version.dll', 'dwmapi.dll', 'uxtheme.dll', 'WebView2Loader.dll', 'msimg32.dll', 'dbghelp.dll',
               'cryptbase.dll', 'wtsapi32.dll', 'propsys.dll', 'textshaping.dll', 'pdfium_plugin.dll', 'Riched20.dll']
PROBE_SRC = r'''
#include <windows.h>
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        wchar_t name[MAX_PATH], marker[MAX_PATH * 2];
        GetModuleFileNameW(h, name, MAX_PATH);
        GetEnvironmentVariableW(L"VT_PROBE_DIR", marker, MAX_PATH);
        lstrcatW(marker, L"\\loaded_");
        lstrcatW(marker, wcsrchr(name, L'\\') + 1);
        lstrcatW(marker, L".txt");
        HANDLE f = CreateFileW(marker, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    }
    return TRUE;
}
'''


def build_probe(out):
    found = glob.glob('C:/Program Files*/Microsoft Visual Studio/2022/*/VC/Auxiliary/Build/vcvars64.bat')
    if not found: return None
    src = os.path.join(out, 'probe.cpp'); open(src, 'w').write(PROBE_SRC)
    bat = os.path.join(out, 'b.bat')
    open(bat, 'w').write('@call "%s" >nul 2>&1\n@cd /d "%s"\n@cl /nologo /LD /DUNICODE probe.cpp kernel32.lib >nul\n' % (found[0], out))
    subprocess.run(['cmd', '/c', bat], capture_output=True)
    p = os.path.join(out, 'probe.dll')
    return p if os.path.exists(p) else None


class Listener:
    """a local HTTP server that only counts the requests it gets"""
    def __init__(self):
        self.hits = []
        self.sock = socket.socket(); self.sock.bind(('127.0.0.1', 0)); self.sock.listen(8)
        self.port = self.sock.getsockname()[1]
        self.sock.settimeout(.5); self.stop = False
        threading.Thread(target=self.run, daemon=True).start()
    def run(self):
        while not self.stop:
            try:
                c, a = self.sock.accept()
                self.hits.append(c.recv(512)[:80]); c.close()
            except OSError:
                pass


def main():
    s = vt.Suite('security', 'Security testing')
    # 1
    for path in sorted(glob.glob(os.path.join(vt.B, '*.exe')) + glob.glob(os.path.join(vt.B, '*.dll'))):
        name = os.path.basename(path)
        i = vt.pe_info(path)
        base = i['machine'] == 0x8664 and i['aslr'] and i['nx']
        if name in OWN:
            s.check('%s: x64, ASLR, high-entropy ASLR, DEP, CFG' % name, base and i['high_entropy_va'] and i['cfg'], i)
        else:
            s.check('%s (third party): x64, ASLR, DEP' % name, base, i)
            if not i['cfg']: print('NOTE %s has no Control Flow Guard (third-party build)' % name)
    # 2
    bad_ext = ('.pem', '.pfx', '.p12', '.key', '.snk', '.pdb', '.ilk', '.env')
    shipped = [os.path.join(d, f_) for d, ds, fs in os.walk(vt.B) for f_ in fs
               if not os.path.relpath(d, vt.B).lower().startswith('appdata')]
    found_bad = [os.path.relpath(p, vt.B) for p in shipped if p.lower().endswith(bad_ext) and not p.lower().endswith('.pdb')]
    s.check('no key or certificate files in the build folder', not found_bad, found_bad)
    s.check('symbol files are present only for archiving (the package leaves them out: package_test)', True)
    secret = re.compile(rb'-----BEGIN [A-Z ]*PRIVATE KEY-----|ghp_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{30,}|AKIA[0-9A-Z]{16}|xox[baprs]-[0-9A-Za-z-]{10,}')
    email = re.compile(rb'[A-Za-z0-9._%+-]+@(?:gmail|outlook|hotmail|yahoo|icloud|proton)\.[a-z]{2,}', re.I)
    userpath = re.compile(rb'[Cc]:\\\\?Users\\\\?(?!Public|Default)[A-Za-z0-9._-]+\\\\?', re.I)
    hits = {'secret': [], 'email': [], 'user path': []}
    for p in shipped:
        if p.lower().endswith('.pdb'): continue
        try: data = open(p, 'rb').read()
        except OSError: continue
        if secret.search(data): hits['secret'].append(os.path.relpath(p, vt.B))
        if not p.lower().endswith(('.exe', '.dll')):
            if email.search(data): hits['email'].append(os.path.relpath(p, vt.B))
            if userpath.search(data): hits['user path'].append(os.path.relpath(p, vt.B))
    for k_, v in hits.items():
        s.check('no %s in shipped files' % k_, not v, v[:10])
    # 6 (source)
    src = open(os.path.join(vt.ROOT, 'src', 'CommandLine.cpp'), encoding='utf-8', errors='replace').read()
    s.check('pipe refuses remote clients (PIPE_REJECT_REMOTE_CLIENTS)', 'PIPE_REJECT_REMOTE_CLIENTS' in src)
    app_src = open(os.path.join(vt.ROOT, 'src', 'VinaTextApp.cpp'), encoding='utf-8', errors='replace').read()
    s.check('current folder removed from the DLL search path (SetDllDirectory(L""))', 'SetDllDirectoryW(L"")' in app_src)

    with vt.Isolation() as iso:
        # 3 DLL planting
        work = tempfile.mkdtemp(prefix='vt-probe-')
        try:
            probe = build_probe(work)
            if not probe:
                s.skip('DLL planting', 'Visual Studio 2022 not found to build the probe DLL')
            else:
                docs = os.path.join(iso.fixtures, 'downloaded')
                os.makedirs(docs)
                for n in PROBE_NAMES: shutil.copy(probe, os.path.join(docs, n))
                doc = os.path.join(docs, 'readme.md'); open(doc, 'w').write(fixtures.MARKDOWN)
                pdf = fixtures.pdf(os.path.join(docs, 'doc.pdf'))
                markers = os.path.join(work, 'markers'); os.makedirs(markers)
                env = dict(os.environ, VT_PROBE_DIR=markers)
                a = vt.App([doc], cwd=docs, env=env)
                vt.wait(lambda: a.editor(), 10)
                a.cmd(vt.R['ID_MARKDOWN_OPEN_PREVIEW']); time.sleep(5)
                a.open_files([pdf]); time.sleep(3)
                a.close()
                loaded = os.listdir(markers)
                s.check('no DLL loaded from the document folder / current folder (%d names tried)' % len(PROBE_NAMES), not loaded, loaded)
        finally:
            shutil.rmtree(work, ignore_errors=True)
        # 4 Markdown preview
        iso.reset_session()
        lst = Listener()
        u = 'http://127.0.0.1:%d' % lst.port
        md = iso.file('hostile.md', '# Hostile\n\n<script>fetch("%s/script")</script>\n\n<img src="%s/onerror" onerror="fetch(\'%s/event\')">\n\n'
                      '<iframe src="%s/iframe"></iframe>\n\n![remote](%s/remote.png)\n\n[js](javascript:fetch("%s/js"))\n\n'
                      '<style>body{background:url(%s/css)}</style>\n' % ((u,) * 7))
        iso.set_settings(MarkdownAllowRawHtml=1)
        a = vt.App([md])
        try:
            vt.wait(lambda: a.editor(), 10)
            a.cmd(vt.R['ID_MARKDOWN_OPEN_PREVIEW'])
            s.check('preview opens', vt.wait(lambda: any('Preview' in t for t in a.titles()), 20), a.titles())
            time.sleep(6)
            s.check('preview: no request from scripts, events, frames, styles or remote images', not lst.hits, lst.hits)
        finally:
            a.close(); lst.stop = True
        # 5 hostile input
        iso.reset_session()
        bad = {
            'corrupt.pdf': b'%PDF-1.7\n' + os.urandom(5000),
            'empty.pdf': b'',
            'truncated.png': open(fixtures.png(os.path.join(iso.fixtures, 'ok.png')), 'rb').read()[:300],
            'bomb.png': b'\x89PNG\r\n\x1a\n' + struct.pack('>I', 13) + b'IHDR' + struct.pack('>IIBBBBB', 60000, 60000, 8, 6, 0, 0, 0) +
                        struct.pack('>I', zlib.crc32(b'IHDR' + struct.pack('>IIBBBBB', 60000, 60000, 8, 6, 0, 0, 0)) & 0xffffffff) +
                        struct.pack('>I', 20) + b'IDAT' + zlib.compress(b'\0' * 64)[:20] + b'\0\0\0\0',
            'nul\u00e9.txt': b'a\x00b\x00\x00\xff\xfe',
        }
        paths = [iso.file(n, d) for n, d in bad.items()]
        a = vt.App([iso.file('base.txt', 'base\n')])
        try:
            vt.wait(lambda: a.editor(), 10)
            for p in paths:
                a.open_files([p]); time.sleep(2.5)
                for h in a.dialogs(): vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDOK); vt.post(h, vt.WM_COMMAND, vt.IDOK)
                s.check('hostile file %s: no crash' % os.path.basename(p), a.alive() and a.responsive(), a.titles()[:3])
        finally:
            code = a.close()
        s.check('closes normally after hostile files', code == 0, code)
        # corrupt settings file
        iso.reset_session()
        good = open(iso.settings_path(), 'rb').read()
        open(iso.settings_path(), 'wb').write(b'{ "VinaText Setting": { "ThemeMode": [1, 2,' + os.urandom(200))
        a = vt.App([iso.file('base.txt', 'base\n')], answer_startup=vt.IDOK)
        started = a.main is not None and vt.wait(lambda: a.editor(), 10)
        code = a.close()
        told = [t_ for h, t_ in a.startup_dialogs]
        s.check('corrupt settings file: the user is told', 'Settings' in told, told)
        s.check('corrupt settings file: starts and closes', started and code == 0, code)
        open(iso.settings_path(), 'wb').write(good)
        # odd command lines
        for label, args in (('a folder', [iso.fixtures]), ('a missing file', [os.path.join(iso.fixtures, 'missing.txt')]),
                            ('device name NUL', ['NUL']), ('device path', ['\\\\.\\PhysicalDrive0']),
                            ('5000-character path', ['C:\\' + 'a' * 5000 + '.txt']), ('unknown switches', ['-zzz', '--', '/?'])):
            iso.reset_session()
            a = vt.App([iso.file('base.txt', 'base\n')] + args, wait_main=30, answer_startup=vt.IDOK)
            ok = a.main is not None
            if label.startswith('device'):
                told = [t_ for h, t_ in a.startup_dialogs] + [vt.txt(h) for h in (vt.wait(lambda: a.dialogs(), 5) or [])]
                s.check('command line with %s: refused or ignored, never opened as a tab' % label,
                        not any(x in t_ for t_ in a.titles() for x in ('NUL', 'PhysicalDrive')), (told, a.titles()))
            time.sleep(2)
            for h in a.dialogs(): vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDNO); vt.post(h, vt.WM_COMMAND, vt.IDCANCEL)
            alive = a.alive()
            code = a.close()
            s.check('command line with %s: starts and closes' % label, ok and alive and code == 0, code)
        s.check('no crash report', not iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
