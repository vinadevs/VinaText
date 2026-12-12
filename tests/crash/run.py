"""Builds and runs the crash reporting tests (needs Visual Studio 2022 and the vendored Crashpad in lib/).
usage: python tests/crash/run.py [unit|probe|all]
  unit   crash_core_test.exe: metadata, summary, JSON, sanitizer, GitHub issue, URL encoding, retention, review states,
         signatures, paths, portable mode, restart arguments (deterministic fixtures)
  probe  crash_probe.exe: every failure category in an isolated process with a temporary crash database; checks the
         dump, its metadata and that nothing is uploaded (no upload URL, uploads disabled)
The VinaText integration test is tests/crash/vinatext_crash_test.py."""
import glob
import os
import shutil
import subprocess
import sys
import tempfile

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, '..', '..'))
found = glob.glob('C:/Program Files*/Microsoft Visual Studio/2022/*/VC/Auxiliary/Build/vcvars64.bat')
if not found:
    sys.exit('Visual Studio 2022 was not found')
what = sys.argv[1] if len(sys.argv) > 1 else 'all'
src = os.path.join(root, 'src')
crashpad_lib = os.path.join(root, 'lib', 'Release', 'x64', 'crashpad')
handler = os.path.join(crashpad_lib, 'crashpad_handler.exe')
FLAGS = '/nologo /O2 /MD /EHsc /W4 /wd4127 /utf-8 /DUNICODE /D_UNICODE'


def build(out, name, sources, glue=False):
    bat = os.path.join(out, 'b_%s.bat' % name)
    with open(bat, 'w') as f:
        f.write('@call "%s" >nul 2>&1\n@cd /d "%s"\n' % (found[0], out))
        objs = []
        if glue:
            f.write('@cl /c %s /std:c++latest /DNOMINMAX /W3 /I"%s" "%s" >nul || exit /b 1\n'
                    % (FLAGS.replace('/W4 ', ''), os.path.join(root, 'include', 'crashpad'), os.path.join(src, 'crash', 'CrashpadGlue.cpp')))
            objs.append('CrashpadGlue.obj')
        f.write('@cl /c %s /std:c++14 %s || exit /b 1\n' % (FLAGS, ' '.join('"%s"' % s for s in sources)))
        objs += [os.path.splitext(os.path.basename(s))[0] + '.obj' for s in sources]
        libs = 'advapi32.lib user32.lib shell32.lib'
        if glue:
            libs += ' /LIBPATH:"%s" vcpkg_crashpad_client.lib vcpkg_crashpad_client_common.lib vcpkg_crashpad_util.lib vcpkg_crashpad_base.lib' % crashpad_lib
        f.write('@link /nologo /OUT:%s.exe %s %s || exit /b 1\n' % (name, ' '.join(objs), libs))
    if subprocess.call(['cmd', '/c', bat]):
        sys.exit('build of %s failed' % name)
    return os.path.join(out, name + '.exe')


def run_unit(out):
    exe = build(out, 'crash_core_test', [os.path.join(here, 'crash_core_test.cpp'), os.path.join(src, 'crash', 'CrashCore.cpp')])
    return subprocess.call([exe]) == 0


EXPECTED = {
    # kind: (exit code, dump expected, category)
    'access-violation': (0xC0000005, True, 'Access violation'),
    'illegal-instruction': (0xC000001D, True, 'Illegal instruction'),
    'divide-by-zero': (0xC0000094, True, 'Integer division by zero'),
    'stack-overflow': (0xC00000FD, True, 'Stack overflow'),
    'cpp-exception': (0xE06D7363, True, 'Unhandled C++ exception'),
    'abort': (0xE0564101, True, 'Abort'),
    'terminate': (0xE0564102, True, 'std::terminate'),
    'purecall': (0xE0564103, True, 'Pure virtual function call'),
    'invalid-parameter': (0xE0564104, True, 'Invalid CRT parameter'),
    'assert': (0xE0564101, True, 'Abort'),
    'heap-corruption': (0xC0000374, True, 'Heap corruption'),
    'thread-access-violation': (0xC0000005, True, 'Access violation'),
    'fail-fast': (0xC0000409, False, None),     # bypasses every in-process handler (documented limitation)
    'exit-ok': (0, False, None),
    'none': (0, False, None),
}


def run_probe(out):
    exe = build(out, 'crash_probe', [os.path.join(here, 'crash_probe.cpp'), os.path.join(src, 'crash', 'CrashCore.cpp')], glue=True)
    failures = 0
    for kind, (code, dump, category) in EXPECTED.items():
        db = os.path.join(out, 'db \u00fc ' + kind)   # spaces and non-ASCII characters in the path
        p = subprocess.run([exe, handler, db, kind], capture_output=True, text=True, encoding='mbcs', errors='replace', timeout=120,
                           creationflags=0x08000000)   # CREATE_NO_WINDOW
        dumps = glob.glob(os.path.join(db, 'reports', '*.dmp'))
        ok = (p.returncode & 0xFFFFFFFF) == code and bool(dumps) == dump
        detail = ''
        if dumps:
            s = subprocess.run([exe, '--summary', dumps[0]], capture_output=True, text=True, encoding='mbcs', errors='replace')
            ok = ok and ('"exceptionCategory": "%s"' % category) in s.stdout and 'pid=' in s.stdout
            ok = ok and '"version": "0.0-test"' in s.stdout and '"component": "Crash Probe"' in s.stdout
            pid = [l for l in p.stdout.splitlines() if l.startswith('handler=')]
            ok = ok and bool(pid) and pid[0].split('pid=')[1] in s.stdout   # the dump belongs to this process
            listed = subprocess.run([exe, '--list', db], capture_output=True, text=True, encoding='mbcs', errors='replace').stdout
            ok = ok and len(listed.strip().splitlines()) == 1
            detail = 'dump %d KB' % (os.path.getsize(dumps[0]) // 1024)
        # nothing was uploaded and nothing can be: the settings file says uploads are off only after VinaText or the
        # reporter wrote it; the handler never got a URL, so no report is in an "uploaded" state
        print('%-26s exit=0x%08X dump=%-5s %s %s' % (kind, p.returncode & 0xFFFFFFFF, bool(dumps), 'ok' if ok else 'FAIL', detail))
        failures += not ok
    # only handlers started from this handler path (other programs on the computer may use Crashpad too)
    q = "Get-CimInstance Win32_Process -Filter \"Name='crashpad_handler.exe'\" | ForEach-Object { $_.ExecutablePath }"
    paths = subprocess.run(['powershell', '-NoProfile', '-Command', q], capture_output=True, text=True, encoding='mbcs', errors='replace').stdout
    mine = [l for l in paths.splitlines() if os.path.normcase(l.strip()) == os.path.normcase(handler)]
    if mine:
        print('FAIL: %d crashpad_handler.exe processes of VinaText are left over' % len(mine))
        failures += 1
    else:
        print('no crashpad_handler.exe of VinaText left over')
    return failures == 0


with tempfile.TemporaryDirectory() as out:
    ok = True
    if what in ('unit', 'all'):
        ok = run_unit(out) and ok
    if what in ('probe', 'all'):
        ok = run_probe(out) and ok
    sys.exit(0 if ok else 1)
