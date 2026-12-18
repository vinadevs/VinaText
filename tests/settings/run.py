"""Builds and runs the unit tests of the settings (needs Visual Studio 2022)."""
import glob
import os
import subprocess
import sys
import tempfile

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, '..', '..'))
found = glob.glob('C:/Program Files*/Microsoft Visual Studio/2022/*/VC/Auxiliary/Build/vcvars64.bat')
if not found:
    sys.exit('Visual Studio 2022 was not found')
with tempfile.TemporaryDirectory() as out:
    exe = os.path.join(out, 't.exe')
    bat = os.path.join(out, 'b.bat')
    lines = ['@call "%s" >nul 2>&1' % found[0], '@cd /d "%s"' % out,
             '@cl /nologo /EHsc /W4 /wd4127 /utf-8 /std:c++14 /MTd /Od /RTC1 /DUNICODE /D_UNICODE /I"%s" "%s" "%s" "%s" /Fe:t.exe'
             % (os.path.join(root, 'include'), os.path.join(here, 'settings_test.cpp'), os.path.join(root, 'src', 'SettingsSchema.cpp'), os.path.join(root, 'src', 'Localization.cpp'))]
    with open(bat, 'w') as f:
        f.write('\n'.join(lines) + '\n')
    code = subprocess.call(['cmd', '/c', bat])
    sys.exit(code or subprocess.call([exe]))
