"""Builds and runs the Office viewer engine tests (needs Visual Studio 2022).
usage: python tests/office/run.py [--debug] [--no-bomb]
  --debug    a checked debug build (/RTC1); the default is an optimized build (the timing numbers are real)
  --no-bomb  skips writing the 300 MB ZIP bomb fixture
Writes the synthetic fixtures (make_fixtures.py) to a temporary folder, compiles src/Office*.cpp with miniz and runs them."""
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
debug = '--debug' in sys.argv
flags = ('/Od /MTd /RTC1' if debug else '/O2 /MT /DNDEBUG') + ' /nologo /utf-8 /DUNICODE /D_UNICODE'
cpp = flags + ' /EHsc /W4 /std:c++14'
inc = os.path.join(root, 'include')
src = os.path.join(root, 'src')
sources = ['OfficeCore.cpp', 'OfficeWord.cpp', 'OfficeExcel.cpp', 'OfficeSlides.cpp', 'OfficeRender.cpp', 'Localization.cpp']
with tempfile.TemporaryDirectory() as out:
    fixtures = os.path.join(out, 'fixtures')
    args = [sys.executable, os.path.join(here, 'make_fixtures.py'), fixtures] + ([] if '--no-bomb' in sys.argv else ['--bomb'])
    if subprocess.call(args):
        sys.exit('the fixtures could not be written')
    bat = os.path.join(out, 'b.bat')
    with open(bat, 'w') as f:
        f.write('@call "%s" >nul 2>&1\n@cd /d "%s"\n' % (found[0], out))
        f.write('@cl %s /c /TC /W3 /I"%s" /I"%s" "%s" || exit /b 1\n' % (flags, src, inc, os.path.join(src, 'OfficeMiniz.c')))
        f.write('@cl %s /I"%s" /I"%s" "%s" %s OfficeMiniz.obj /Fe:t.exe xmllite.lib shlwapi.lib ole32.lib gdi32.lib user32.lib || exit /b 1\n'
                % (cpp, src, inc, os.path.join(here, 'office_test.cpp'), ' '.join('"%s"' % os.path.join(src, s) for s in sources)))
    code = subprocess.call(['cmd', '/c', bat])
    if code:
        sys.exit(code)
    sys.exit(subprocess.call([os.path.join(out, 't.exe'), fixtures]))
