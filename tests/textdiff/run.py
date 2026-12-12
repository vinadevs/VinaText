"""Builds and runs the Text Compare engine tests (needs Visual Studio 2022).
usage: python tests/textdiff/run.py [--release]
  --release  an optimized build (for the timing numbers); the default is a checked debug build"""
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
release = '--release' in sys.argv
flags = ('/O2 /MT /DNDEBUG' if release else '/Od /MTd /RTC1') + ' /nologo /EHsc /W4 /wd4127 /utf-8 /std:c++14 /DUNICODE /D_UNICODE'
src = os.path.join(root, 'src')
with tempfile.TemporaryDirectory() as out:
    bat = os.path.join(out, 'b.bat')
    with open(bat, 'w') as f:
        f.write('@call "%s" >nul 2>&1\n@cd /d "%s"\n@cl %s /I"%s" "%s" "%s" /Fe:t.exe user32.lib || exit /b 1\n'
                % (found[0], out, flags, src, os.path.join(here, 'textdiff_test.cpp'), os.path.join(src, 'TextDiff.cpp')))
    code = subprocess.call(['cmd', '/c', bat])
    if code:
        sys.exit(code)
    sys.exit(subprocess.call([os.path.join(out, 't.exe')]))
