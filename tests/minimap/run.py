"""Builds and runs the unit tests of the minimap geometry (needs Visual Studio 2022).
usage: python tests/minimap/run.py
MinimapLayout.cpp is built on its own: it is copied to a temporary folder with a small stdafx.h (the application's
stdafx.h needs MFC)."""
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
with tempfile.TemporaryDirectory() as out:
    for name in ('MinimapLayout.cpp', 'MinimapLayout.h'):
        shutil.copy(os.path.join(root, 'src', name), out)
    with open(os.path.join(out, 'stdafx.h'), 'w') as f:
        f.write('#pragma once\n#include <windows.h>\n')
    bat = os.path.join(out, 'b.bat')
    with open(bat, 'w') as f:
        f.write('@call "%s" >nul 2>&1\n@cd /d "%s"\n'
                '@cl /nologo /EHsc /W4 /wd4127 /utf-8 /std:c++14 /MTd /Od /RTC1 /DUNICODE /D_UNICODE /I"%s" "%s" MinimapLayout.cpp /Fe:t.exe\n'
                % (found[0], out, out, os.path.join(here, 'minimap_test.cpp')))
    code = subprocess.call(['cmd', '/c', bat])
    sys.exit(code or subprocess.call([os.path.join(out, 't.exe')]))
