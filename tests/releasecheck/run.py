"""Builds and runs the unit tests of the release check core (needs Visual Studio 2022).
usage: python tests/releasecheck/run.py [--debug] [--asan]

Compiles src/ReleaseCheckCore.cpp (no MFC) with tests/releasecheck/release_check_test.cpp. The request tests use the
mock GitHub server below, on 127.0.0.1: no live GitHub, nothing leaves this computer. The server also records every
request, and this script checks what VinaText sends: one GET of the release metadata, the User-Agent, no cookie, no
credentials, no identifier."""
import glob
import os
import socket
import subprocess
import sys
import tempfile
import threading
import time

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.abspath(os.path.join(here, '..', '..'))
sys.path.insert(0, here)
import mockgithub  # noqa: E402


def main():
    found = glob.glob('C:/Program Files*/Microsoft Visual Studio/2022/*/VC/Auxiliary/Build/vcvars64.bat')
    if not found:
        sys.exit('Visual Studio 2022 was not found')
    debug, asan = '--debug' in sys.argv, '--asan' in sys.argv
    flags = ('/Od /MTd /RTC1' if debug else '/O2 /MT /DNDEBUG') + (' /fsanitize=address /Zi' if asan else '')
    flags += ' /nologo /utf-8 /DUNICODE /D_UNICODE /EHsc /W4 /WX /std:c++17'
    sources = [os.path.join(root, 'src', 'ReleaseCheckCore.cpp'), os.path.join(here, 'release_check_test.cpp')]
    server = mockgithub.start()
    try:
        with tempfile.TemporaryDirectory() as out:
            bat = os.path.join(out, 'b.bat')
            with open(bat, 'w') as f:
                f.write('@call "%s" >nul 2>&1\n@cd /d "%s"\n' % (found[0], out))
                f.write('@cl %s /I"%s" /I"%s" %s /Fe:t.exe >cl.txt || (type cl.txt & exit /b 1)\n'
                        % (flags, os.path.join(root, 'src'), os.path.join(root, 'include'), ' '.join('"%s"' % s for s in sources)))
            if subprocess.call(['cmd', '/c', bat]) != 0:
                sys.exit('build failed')
            # run in the Visual Studio environment: an AddressSanitizer build needs its runtime DLL on PATH
            run = os.path.join(out, 'r.bat')
            with open(run, 'w') as f:
                f.write('@call "%s" >nul 2>&1\n@"%s" %d\n' % (found[0], os.path.join(out, 't.exe'), server.port))
            started = time.time()
            code = subprocess.call(['cmd', '/c', run])
            print('unit tests: %.1f s%s' % (time.time() - started, '' if code == 0 else ', exit code %d (0x%08X)' % (code, code & 0xFFFFFFFF)))
    finally:
        server.stop()
    # what was sent
    reqs = server.requests
    bad = [r for r in reqs if r['method'] != 'GET' or r['headers'].get('user-agent') != 'VinaText/2.2 (release check)'
           or 'cookie' in r['headers'] or 'authorization' in r['headers'] or r['headers'].get('x-github-api-version') != '2022-11-28'
           or 'application/vnd.github+json' not in r['headers'].get('accept', '') or r['body']]
    extra = sorted(set(k for r in reqs for k in r['headers']) - {'user-agent', 'accept', 'x-github-api-version', 'host', 'connection', 'cache-control', 'pragma', 'accept-encoding'})
    print('%s requests sent: GET, User-Agent "VinaText/2.2 (release check)", Accept, X-GitHub-Api-Version; no cookie, credentials or body (%d requests)'
          % ('ok  ' if not bad else 'FAIL', len(reqs)))
    print('%s no other header (identifier, referer...) %s' % ('ok  ' if not extra else 'FAIL', extra or ''))
    if not reqs:
        print('FAIL no request reached the mock server (the tests did not run)')
    if bad or extra or not reqs:
        code = code or 1
    sys.exit(code)


if __name__ == '__main__':
    main()
