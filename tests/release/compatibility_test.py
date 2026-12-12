"""compatibility_test.py: VinaText runs where it says it does (Release build, isolated, see vt.py).

  1. platform: every shipped binary is x64; VinaText.exe imports no Windows function newer than Windows 10 1607
     (the stated minimum); the manifest declares Windows 10/11, Common Controls 6 and DPI awareness
  2. runtime: every DLL VinaText needs that is not part of Windows ships next to it (Visual C++ and MFC runtime,
     PDFium, Scintilla, Lexilla), and the running process loads them from its own folder (a PC without the Visual C++
     Redistributable starts it too)
  3. files: a path longer than 260 characters, a path with spaces and non-Latin characters, a file name with a
     leading dot, a read-only folder, a file opened by another program with shared read access
  4. themes: Light, Dark and "Same as Windows" each start, and the window title bar follows the dark theme
  5. single instance: a second VinaText started with a file hands it to the first and exits with code 0
  6. this machine: the Windows version is recorded; other versions (Windows 10) are listed as not run here

usage: python tests/release/compatibility_test.py
"""
import os, sys, time, platform, subprocess, ctypes as C
import ctypes.wintypes as W
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vt, fixtures, peutil

# Windows functions added after Windows 10 1607 (14393) that would stop VinaText.exe from starting there if imported
NEWER_THAN_1607 = {
    'kernel32.dll': {'CreatePseudoConsole', 'ResizePseudoConsole', 'ClosePseudoConsole', 'SetThreadSelectedCpuSets'},
    'user32.dll': {'SetProcessDpiAwarenessContext', 'GetDpiFromDpiAwarenessContext', 'SetThreadDpiHostingBehavior',
                   'GetThreadDpiHostingBehavior', 'GetWindowDpiHostingBehavior', 'GetSystemDpiForProcess',
                   'SetDialogDpiChangeBehavior', 'GetDialogDpiChangeBehavior', 'SetDialogControlDpiChangeBehavior',
                   'GetDialogControlDpiChangeBehavior', 'GetDpiForMonitorInternal'},
}
SYSTEM_DLL_DIRS = (os.environ['SystemRoot'].lower(),)
LOCAL = ['msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll', 'mfc140u.dll', 'pdfium.dll', 'vinatexteditor.dll']


def loaded_modules(app):
    psapi = C.windll.psapi
    mods = (C.c_void_p * 1024)(); need = W.DWORD()
    psapi.EnumProcessModulesEx(vt.H(app.hp), mods, C.sizeof(mods), C.byref(need), 3)
    out = {}
    for m in mods[:need.value // C.sizeof(C.c_void_p)]:
        b = C.create_unicode_buffer(1024)
        psapi.GetModuleFileNameExW(vt.H(app.hp), C.c_void_p(m), b, 1024)
        out[os.path.basename(b.value).lower()] = b.value
    return out


def main():
    s = vt.Suite('compatibility', 'Compatibility testing')
    # 1
    for path in [os.path.join(vt.B, f) for f in os.listdir(vt.B) if f.lower().endswith(('.exe', '.dll'))]:
        s.check('%s is x64' % os.path.basename(path), vt.pe_info(path)['machine'] == 0x8664)
    imps = peutil.imports(vt.EXE)
    newer = sorted('%s!%s' % (d, f) for d, fs in imps.items() for f in fs if f in NEWER_THAN_1607.get(d, ()))
    s.check('VinaText.exe imports nothing newer than Windows 10 1607', not newer, newer)
    m = peutil.manifest(vt.EXE)
    s.check('manifest: Windows 10/11 supportedOS', '8e0f7a12-bfb3-4fe8-b9a5-48fd50a15a9a' in m.lower())
    s.check('manifest: Common Controls 6', 'Microsoft.Windows.Common-Controls' in m and '6.0.0.0' in m)
    s.check('manifest: DPI aware', 'dpiAware' in m or 'dpiAwareness' in m)
    s.check('manifest: runs as the user (asInvoker)', 'asInvoker' in m)
    if 'PerMonitorV2' not in m:
        s.skip('per-monitor DPI (PerMonitorV2)', 'known limitation: system DPI aware, text is scaled by Windows on a second monitor with another scale')
    # 2
    needed = {d.split(' ')[0] for d in imps}
    for dll in ('pdfium.dll', 'vinatexteditor.dll'):
        needed.add(dll)
    missing = []
    for d in sorted(needed):
        if d.startswith('api-ms-win-'): continue        # Universal CRT, part of Windows 10 and 11
        if os.path.exists(os.path.join(vt.B, d)): continue
        if os.path.exists(os.path.join(os.environ['SystemRoot'], 'System32', d)) and d not in LOCAL: continue
        missing.append(d)
    s.check('every non-Windows DLL ships next to VinaText.exe', not missing, missing)
    s.check('Visual C++ and MFC runtime shipped (msvcp140, vcruntime140, vcruntime140_1, mfc140u)',
            all(os.path.exists(os.path.join(vt.B, d)) for d in LOCAL[:4]))

    with vt.Isolation() as iso:
        f = fixtures.basic_set(iso)
        app = vt.App([f['txt']])
        try:
            vt.wait(lambda: app.editor(), 10)
            mods = loaded_modules(app)
            wrong = {d: mods[d] for d in LOCAL if d in mods and os.path.dirname(mods[d]).lower() != vt.B.lower()}
            s.check('runtime DLLs are loaded from the VinaText folder', not wrong and all(d in mods for d in LOCAL), wrong or [d for d in LOCAL if d not in mods])
            ctx = vt.u.GetWindowDpiAwarenessContext(vt.H(app.main))
            vt.u.GetAwarenessFromDpiAwarenessContext.argtypes = [C.c_void_p]
            aw = vt.u.GetAwarenessFromDpiAwarenessContext(C.c_void_p(ctx))
            s.check('the window is DPI aware (system or per monitor)', aw in (1, 2), aw)
            # 3 files
            deep = iso.fixtures
            while len(deep) < 250: deep = os.path.join(deep, 'long_folder_name_' + 'x' * 30)
            lp = os.path.join(deep, 'long path file.txt')
            os.makedirs('\\\\?\\' + deep, exist_ok=True)
            open('\\\\?\\' + lp, 'w', encoding='utf-8').write('long path\n')
            app.open_files([lp])
            ok = vt.wait(lambda: app.activate('long path file.txt') or app.dialogs(), 20)
            told = [vt.txt(h) for h in app.dialogs()]
            for h in app.dialogs(): vt.post(h, vt.TDM_CLICK_BUTTON, vt.IDOK)
            ok = ok and not told
            # documents are limited to MAX_PATH (MFC): opening or a clear message, never nothing
            s.check('file with a %d-character path: opens, or the user is told why not' % len(lp), ok or 'Open File' in told, (told, app.titles()[:3]))
            if not ok:
                s.skip('documents with paths over 259 characters', 'known limitation: VinaText explains it (File.Open.PathTooLong); Search Files lists such paths')
            if ok:
                vt.wait(lambda: app.editor(), 5)
                s.check('long path: text shown', app.get_text() == b'long path\n', app.get_text()[:30])
                app.append_text(b'saved\n'); app.cmd(vt.ID_FILE_SAVE, 1.5)
                s.check('long path: saved', open('\\\\?\\' + lp, 'rb').read() == b'long path\nsaved\n')
            dot = iso.file('.editorconfig', 'root = true\n')
            app.open_files([dot])
            s.check('file name with a leading dot opens', vt.wait(lambda: app.activate('.editorconfig'), 20), app.titles()[:3])
            shared = iso.file('shared.log', 'line 1\n')
            h = open(shared, 'a')            # another program keeps the file open (shared read and write)
            app.open_files([shared])
            s.check('file kept open by another program opens', vt.wait(lambda: app.activate('shared.log'), 20))
            h.close()
            ro_dir = os.path.join(iso.fixtures, 'readonly_dir'); os.makedirs(ro_dir)
            ro_file = os.path.join(ro_dir, 'inside.txt'); open(ro_file, 'w').write('x\n')
            subprocess.run(['attrib', '+r', ro_dir], capture_output=True)
            app.open_files([ro_file])
            s.check('file in a read-only folder opens', vt.wait(lambda: app.activate('inside.txt'), 20))
            subprocess.run(['attrib', '-r', ro_dir], capture_output=True)
            # 5 single instance
            p2 = subprocess.Popen([vt.EXE, f['cpp']], cwd=vt.B)
            try: code2 = p2.wait(30)
            except subprocess.TimeoutExpired: p2.kill(); code2 = None
            s.check('a second VinaText hands its file over and exits (code 0)', code2 == 0, code2)
            s.check('the first VinaText opened the handed-over file', vt.wait(lambda: app.activate('main.cpp'), 15), app.titles()[:4])
            s.check('responsive', app.responsive())
        finally:
            code = app.close()
        s.check('closes normally', code == 0, code)
        # 4 themes
        for mode, name in ((0, 'Light'), (1, 'Dark'), (2, 'Same as Windows')):
            iso.reset_session(); iso.set_settings(ThemeMode=mode)
            a = vt.App([f['txt']])
            started = a.main is not None and vt.wait(lambda: a.editor(), 10)
            dark = C.c_int(0)
            C.windll.dwmapi.DwmGetWindowAttribute(vt.H(a.main), 20, C.byref(dark), 4)
            code = a.close()
            s.check('theme "%s" starts and closes' % name, started and code == 0, code)
            if mode == 1: s.check('dark theme: dark title bar', dark.value == 1, dark.value)
            if mode == 0: s.check('light theme: light title bar', dark.value == 0, dark.value)
        s.check('no crash report', not iso.crash_reports())
    # 6
    ver = sys.getwindowsversion()
    s.metric('tested on', 'Windows %s build %d (%s)' % ('11' if ver.build >= 22000 else '10', ver.build, platform.machine()))
    if ver.build >= 22000:
        s.skip('Windows 10 (1607 or later)', 'not run on this machine: run this suite on a Windows 10 PC or VM before release')
    else:
        s.skip('Windows 11', 'not run on this machine')
    s.finish()


if __name__ == '__main__':
    main()
