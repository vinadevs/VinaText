"""Builds and runs the terminal engine tests (needs Visual Studio 2022 and Windows 10 1809 or later).
usage: python tests/terminal/run.py [--unit] [--release]
  --unit     only the unit tests and the parser benchmark (no pseudoconsole sessions)
  --release  an optimized build (for the benchmark numbers); the default is a checked debug build
The engine sources are copied to a temporary folder with a small stdafx.h (the application's stdafx.h needs MFC).
The integration tests start vtfixture.exe and cmd.exe in pseudoconsoles: nothing opens on the screen, nothing is
typed into other windows, the clipboard is not used."""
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
release = '--release' in sys.argv
flags = ('/O2 /MT /DNDEBUG' if release else '/Od /MTd /RTC1') + ' /nologo /EHsc /W4 /wd4127 /utf-8 /std:c++14 /DUNICODE /D_UNICODE'
sources = ('TerminalEngine.cpp', 'TerminalEngine.h', 'TerminalScreen.cpp', 'TerminalSession.cpp', 'TerminalSession.h')
with tempfile.TemporaryDirectory() as out:
    for name in sources:
        shutil.copy(os.path.join(root, 'src', name), out)
    with open(os.path.join(out, 'stdafx.h'), 'w') as f:
        f.write('#pragma once\n#include <windows.h>\n')
    bat = os.path.join(out, 'b.bat')
    with open(bat, 'w') as f:
        f.write('@call "%s" >nul 2>&1\n@cd /d "%s"\n'
                '@cl %s "%s" /Fe:vtfixture.exe || exit /b 1\n'
                '@cl %s /I"%s" "%s" TerminalEngine.cpp TerminalScreen.cpp TerminalSession.cpp /Fe:t.exe user32.lib shell32.lib || exit /b 1\n'
                % (found[0], out, flags, os.path.join(here, 'vtfixture.cpp'), flags, out, os.path.join(here, 'terminal_test.cpp')))
    code = subprocess.call(['cmd', '/c', bat])
    if code:
        sys.exit(code)
    args = [os.path.join(out, 't.exe')] + (['--unit'] if '--unit' in sys.argv else [])
    sys.exit(subprocess.call(args))
