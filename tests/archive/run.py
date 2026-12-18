"""Builds and runs the archive viewer engine tests (needs Visual Studio 2022).
usage: python tests/archive/run.py [--debug] [--large] [--fuzz N] [--asan]
  --debug   a checked debug build (/RTC1); the default is an optimized build (the timing numbers are real)
  --large   also an archive with 200,000 entries and one of 200 MB
  --fuzz N  N damaged copies of each format (default 40; 0: none)
  --asan    with AddressSanitizer (VinaText's own code; the DLL is not instrumented)
Writes the fixtures (make_fixtures.py) to a temporary folder, compiles src/Archive*.cpp and src/VirtualFile.cpp and runs
them against lib/Release/x64/archive/VinaTextArchive.dll in their own process, whose memory is limited to 4 GB."""
import ctypes
import glob
import os
import subprocess
import sys
import tempfile
from ctypes import wintypes

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, '..', '..'))


def limited(args, megabytes):
    """runs args in a job with a memory limit: a test that goes wrong cannot take the whole computer"""
    class Basic(ctypes.Structure):
        _fields_ = [('PerProcessUserTimeLimit', ctypes.c_int64), ('PerJobUserTimeLimit', ctypes.c_int64), ('LimitFlags', wintypes.DWORD),
                    ('MinimumWorkingSetSize', ctypes.c_size_t), ('MaximumWorkingSetSize', ctypes.c_size_t), ('ActiveProcessLimit', wintypes.DWORD),
                    ('Affinity', ctypes.c_size_t), ('PriorityClass', wintypes.DWORD), ('SchedulingClass', wintypes.DWORD)]
    class Extended(ctypes.Structure):
        _fields_ = [('Basic', Basic), ('Io', ctypes.c_uint64 * 6), ('ProcessMemoryLimit', ctypes.c_size_t), ('JobMemoryLimit', ctypes.c_size_t),
                    ('PeakProcessMemoryUsed', ctypes.c_size_t), ('PeakJobMemoryUsed', ctypes.c_size_t)]
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    k.CreateJobObjectW.restype = wintypes.HANDLE
    k.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
    k.SetInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
    job = k.CreateJobObjectW(None, None)
    info = Extended()
    info.Basic.LimitFlags = 0x100 | 0x2000   # process memory, kill on close
    info.ProcessMemoryLimit = megabytes << 20
    if not k.SetInformationJobObject(job, 9, ctypes.byref(info), ctypes.sizeof(info)):
        sys.exit('the memory limit could not be set')
    p = subprocess.Popen(args)
    k.AssignProcessToJobObject(job, int(p._handle))
    return p.wait()


def main():
    found = glob.glob('C:/Program Files*/Microsoft Visual Studio/2022/*/VC/Auxiliary/Build/vcvars64.bat')
    if not found:
        sys.exit('Visual Studio 2022 was not found')
    debug, asan = '--debug' in sys.argv, '--asan' in sys.argv
    large = ['--large'] if '--large' in sys.argv else []
    fuzz = sys.argv[sys.argv.index('--fuzz') + 1] if '--fuzz' in sys.argv else '40'
    flags = ('/Od /MTd /RTC1' if debug else '/O2 /MT /DNDEBUG') + (' /fsanitize=address /Zi' if asan else '')
    flags += ' /nologo /utf-8 /DUNICODE /D_UNICODE /EHsc /W4 /WX /std:c++14'
    src = os.path.join(root, 'src')
    sources = ['ArchiveCore.cpp', 'ArchiveReader.cpp', 'VirtualFile.cpp', 'Localization.cpp']
    with tempfile.TemporaryDirectory() as out:
        fixtures = os.path.join(out, 'fixtures')
        if subprocess.call([sys.executable, os.path.join(here, 'make_fixtures.py'), fixtures] + large):
            sys.exit('the fixtures could not be written')
        bat = os.path.join(out, 'b.bat')
        with open(bat, 'w') as f:
            f.write('@call "%s" >nul 2>&1\n@cd /d "%s"\n' % (found[0], out))
            f.write('@cl %s /I"%s" "%s" %s /Fe:t.exe || exit /b 1\n' % (flags, src, os.path.join(here, 'archive_test.cpp'), ' '.join('"%s"' % os.path.join(src, s) for s in sources)))
            if asan:
                f.write('@copy /y "%VCToolsInstallDir%bin\\Hostx64\\x64\\clang_rt.asan_dynamic-x86_64.dll" . >nul\n')
        if subprocess.call(['cmd', '/c', bat]):
            sys.exit(1)
        args = [os.path.join(out, 't.exe'), fixtures, os.path.join(root, 'lib', 'Release', 'x64', 'archive')] + large + (['--fuzz', fuzz] if fuzz != '0' else [])
        # AddressSanitizer reserves terabytes of address space: no limit with it
        sys.exit(subprocess.call(args) if asan else limited(args, 4096))


if __name__ == '__main__':
    main()
