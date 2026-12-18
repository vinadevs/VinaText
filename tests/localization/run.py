"""Builds and runs the unit tests of the localization system, and checks every language file (needs Visual Studio 2022).
usage: python tests/localization/run.py [--asan]"""
import glob
import os
import subprocess
import sys
import tempfile

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, '..', '..'))
tools = os.path.join(root, 'tools', 'localization')
packs = os.path.join(root, 'bin', 'x64', 'Release', 'Packages', 'localization')
code = 0
for script in (['extract_strings.py', '--check'], ['validate_languages.py'], ['check_placeholders.py'], ['find_hardcoded_strings.py']):
    print('--', ' '.join(script), flush=True)
    code |= subprocess.call([sys.executable, os.path.join(tools, script[0])] + script[1:])
found = glob.glob('C:/Program Files*/Microsoft Visual Studio/2022/*/VC/Auxiliary/Build/vcvars64.bat')
if not found:
    sys.exit('Visual Studio 2022 was not found')
print('-- localization_test.cpp', flush=True)
with tempfile.TemporaryDirectory() as out:
    exe, bat, work = os.path.join(out, 't.exe'), os.path.join(out, 'b.bat'), os.path.join(out, 'work')
    os.mkdir(work)
    with open(bat, 'w') as f:
        f.write('@call "%s" >nul 2>&1\n@cd /d "%s"\n@cl /nologo /EHsc /W4 /WX /utf-8 /std:c++14 /MT /O2 %s /DUNICODE /D_UNICODE /I"%s" "%s" "%s" /Fe:t.exe psapi.lib >b.log || (type b.log & exit /b 1)\n%s'
                % (found[0], out, '/fsanitize=address /Zi' if '--asan' in sys.argv else '', os.path.join(root, 'src'), os.path.join(here, 'localization_test.cpp'),
                   os.path.join(root, 'src', 'Localization.cpp'), '@"%s" "%s" "%s"\n' % (exe, packs, work)))
    code |= subprocess.call(['cmd', '/c', bat])
sys.exit(1 if code else 0)
