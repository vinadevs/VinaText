"""Builds and runs the Markdown renderer tests (needs Visual Studio 2022).
usage: python tests/markdown/run.py [--release] [--verbose]
  --release  an optimized build (for the timing numbers); the default is a checked debug build
  --verbose  prints the spec examples that do not match
Compiles src/MarkdownRenderer.cpp with MD4C (include/md4c). Code highlighting tests load bin/x64/<cfg>/VinaTextLexer.dll."""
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
inc = os.path.join(root, 'include')
src = os.path.join(root, 'src')
with tempfile.TemporaryDirectory() as out:
    bat = os.path.join(out, 'b.bat')
    with open(bat, 'w') as f:
        f.write('@call "%s" >nul 2>&1\n@cd /d "%s"\n'
                '@cl %s /c /TC /W3 "%s" "%s" || exit /b 1\n'
                '@cl %s /I"%s" /I"%s" "%s" "%s" "%s" md4c.obj entity.obj /Fe:t.exe user32.lib || exit /b 1\n'
                % (found[0], out,
                   flags.replace('/W4 /wd4127 ', '').replace('/std:c++14 ', '').replace('/EHsc ', ''), os.path.join(inc, 'md4c', 'md4c.c'), os.path.join(inc, 'md4c', 'entity.c'),
                   flags, src, inc, os.path.join(here, 'markdown_test.cpp'), os.path.join(src, 'MarkdownRenderer.cpp'), os.path.join(src, 'MarkdownResource.cpp') + '" "' + os.path.join(src, 'Localization.cpp')))
    code = subprocess.call(['cmd', '/c', bat])
    if code:
        sys.exit(code)
    sys.exit(subprocess.call([os.path.join(out, 't.exe'), root] + (['--verbose'] if '--verbose' in sys.argv else [])))
