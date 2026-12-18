"""Builds VinaTextArchive.dll (the decoder-only 7-Zip library of the archive viewer) and copies it to lib/Release/x64/archive.

usage: python tools/archive/build_archive_dll.py <empty work folder> [--source <git URL or local clone>] [--no-copy]

Steps: clone the pinned 7-Zip revision, check the commit, apply 7zip-26.06-vinatext.patch, add the folder bundle/ as
CPP/7zip/Bundles/VinaTextArchive, run nmake (Visual Studio 2022, x64). See README.md in this folder.
"""
import argparse
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
URL = 'https://github.com/ip7z/7zip.git'
TAG = '26.06'
COMMIT = 'd3296e39e1f1f92c7b41c0c3848e65640428d42d'
VCVARS = r'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'


def run(*a, **kw):
    print('>', ' '.join(a))
    subprocess.run(a, check=True, **kw)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('work')
    p.add_argument('--source', default=URL)
    p.add_argument('--no-copy', action='store_true')
    a = p.parse_args()
    work = os.path.abspath(a.work)
    if os.path.isdir(work) and os.listdir(work): sys.exit('the work folder is not empty: ' + work)
    os.makedirs(work, exist_ok=True)
    src = os.path.join(work, '7zip')
    run('git', 'clone', '--quiet', '--no-checkout', '-c', 'core.autocrlf=false', a.source, src)
    run('git', '-C', src, 'checkout', '--quiet', '--detach', COMMIT)
    head = subprocess.run(['git', '-C', src, 'rev-parse', 'HEAD'], check=True, capture_output=True, text=True).stdout.strip()
    if head != COMMIT: sys.exit('unexpected 7-Zip revision ' + head)
    run('git', '-C', src, 'apply', '--ignore-whitespace', os.path.join(HERE, '7zip-26.06-vinatext.patch'))
    bundle = os.path.join(src, 'CPP', '7zip', 'Bundles', 'VinaTextArchive')
    shutil.copytree(os.path.join(HERE, 'bundle'), bundle)
    bat = os.path.join(work, 'build.bat')
    with open(bat, 'w') as f:
        f.write('@echo off\ncall "%s" >nul || exit /b 1\ncd /d "%s"\n'
                'set _CL_=/GS /guard:cf /WX- /wd4324\n'
                'set _LINK_=/guard:cf /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /CETCOMPAT\n'
                'set PLATFORM=x64\nnmake /nologo O=x64\n' % (os.environ.get('VCVARS64', VCVARS), bundle))
    run('cmd', '/c', bat)
    dll = os.path.join(bundle, 'x64', 'VinaTextArchive.dll')
    print('built', dll, os.path.getsize(dll), 'bytes')
    if not a.no_copy:
        out = os.path.join(ROOT, 'lib', 'Release', 'x64', 'archive')
        os.makedirs(out, exist_ok=True)
        shutil.copy2(dll, out)
        print('copied to', out, '- now run: python tests/archive/run.py --fuzz 40')


if __name__ == '__main__':
    main()
