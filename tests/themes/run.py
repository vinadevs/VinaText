"""Builds and runs the unit tests of the application themes (needs Visual Studio 2022).
usage: python tests/themes/run.py [folder of the built-in theme files]
The folder defaults to bin/x64/Debug/Packages/themes. AppThemeCore.cpp is built on its own: it is copied to a
temporary folder with a small stdafx.h (the application's stdafx.h needs MFC)."""
import glob
import os
import shutil
import subprocess
import sys
import tempfile

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, '..', '..'))
themes = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(root, 'bin', 'x64', 'Debug', 'Packages', 'themes'))
found = glob.glob('C:/Program Files*/Microsoft Visual Studio/2022/*/VC/Auxiliary/Build/vcvars64.bat')
if not found:
    sys.exit('Visual Studio 2022 was not found')
with tempfile.TemporaryDirectory() as out:
    for name in ('AppThemeCore.cpp', 'AppTheme.h', 'Localization.cpp', 'Localization.h'):
        shutil.copy(os.path.join(root, 'src', name), out)
    with open(os.path.join(out, 'stdafx.h'), 'w') as f:
        f.write('#pragma once\n#include <windows.h>\n')
    exe = os.path.join(out, 't.exe')
    bat = os.path.join(out, 'b.bat')
    lines = ['@call "%s" >nul 2>&1' % found[0], '@cd /d "%s"' % out,
             '@cl /nologo /EHsc /W4 /wd4127 /utf-8 /std:c++14 /MTd /Od /RTC1 /DUNICODE /D_UNICODE /DAPPTHEME_STANDALONE '
             '/I"%s" /I"%s" "%s" AppThemeCore.cpp Localization.cpp /Fe:t.exe'
             % (out, os.path.join(root, 'include'), os.path.join(here, 'theme_test.cpp'))]
    with open(bat, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    code = subprocess.call(['cmd', '/c', bat])
    sys.exit(code or subprocess.call([exe, themes]))
