"""Builds and runs the tests of the Prompt Studio core (needs Visual Studio 2022).
usage: python tests/promptstudio/run.py [--debug] [--asan] [--fuzz N]
  --debug   a checked debug build (/RTC1)
  --asan    with AddressSanitizer
  --fuzz N  N damaged copies of a template and of a document (default 2000)
Compiles src/PromptStudio/{Core,Export,Storage}, which need no MFC, and runs them against the built-in templates in a
process with at most 4 GB of memory."""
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
    fuzz = sys.argv[sys.argv.index('--fuzz') + 1] if '--fuzz' in sys.argv else '2000'
    flags = ('/Od /MTd /RTC1' if debug else '/O2 /MT /DNDEBUG') + (' /fsanitize=address /Zi' if asan else '')
    flags += ' /nologo /MP /utf-8 /DUNICODE /D_UNICODE /EHsc /W4 /WX /std:c++14'
    sources = [s for d in ('Core', 'Export', 'Storage') for s in glob.glob(os.path.join(root, 'src', 'PromptStudio', d, '*.cpp'))] + [os.path.join(root, 'src', 'Localization.cpp')]
    templates = os.path.join(root, 'bin', 'x64', 'Release', 'Packages', 'prompt-templates')
    with tempfile.TemporaryDirectory() as out:
        work = os.path.join(out, 'work')
        os.mkdir(work)
        bat = os.path.join(out, 'b.bat')
        with open(bat, 'w') as f:
            f.write('@call "%s" >nul 2>&1\n@cd /d "%s"\n' % (found[0], out))
            f.write('@cl %s /I"%s" "%s" %s /Fe:t.exe >cl.txt || (type cl.txt & exit /b 1)\n' % (flags, os.path.join(root, 'src', 'PromptStudio'), os.path.join(here, 'prompt_test.cpp'), ' '.join('"%s"' % s for s in sources)))
            if asan:
                f.write('@copy /y "%VCToolsInstallDir%bin\\Hostx64\\x64\\clang_rt.asan_dynamic-x86_64.dll" . >nul\n')
        if subprocess.call(['cmd', '/c', bat]):
            sys.exit(1)
        args = [os.path.join(out, 't.exe'), templates, work, fuzz]
        sys.exit(subprocess.call(args) if asan else limited(args, 4096))


if __name__ == '__main__':
    main()
