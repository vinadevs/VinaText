"""release.py: prepares a VinaText release, from the version number to the files to upload.

  python tools/release/release.py --set-version 2.1    step 0, once per release: writes the version everywhere
  python tools/release/release.py                      steps 1-6: check, build, test, package, installer, notes
  python tools/release/release.py --check              step 1 only (nothing is built or changed)

Steps:
  0. --set-version X.Y[.Z]: VinaText.rc and VinaTextCrashReporter.rc (FILEVERSION, PRODUCTVERSION and the strings),
     installer/VinaTextInstaller.iss, the download links and version of webpage/index.html and a new
     doc/dev/release_notes_X.Y.md from the template below (when there is none). Other mentions of the old version are
     listed for review: they are often prose ("2.0 brings ...") that needs new words, not a new number.
  1. check: the version is the same in the programs, the installer, the website links and the release notes; the
     release notes have no TODO left; Inno Setup 6 is installed; VinaText is not running
  2. build: MSBuild VinaText.sln Release|x64 (--no-build skips it)
  3. test: tests/release/run_all.py, every category (--tests quick: smoke, regression, package; --tests none: skip,
     for a dry run of the packaging only: such a release is not signed off)
  4. package: tools/release/make_portable.py -> dist/X.Y/VinaText-Portable-X.Y.zip
  5. installer: Inno Setup -> dist/X.Y/VinaText-Setup-x64-X.Y.exe; optional signing with --sign "<signtool arguments>"
     (for example --sign "/a /fd SHA256 /tr http://timestamp.digicert.com /td SHA256"): signs VinaText.exe and the
     other programs before packaging, and the setup program
  6. notes: dist/X.Y/SHA256SUMS.txt and dist/X.Y/release-notes-X.Y.md (the release notes with the downloads and checksums:
     the text of the GitHub release)

Nothing is published. At the end the commands to tag and publish are printed; run them yourself after reading the
test report. The website download links expect exactly: tag vX.Y, VinaText-Setup-x64-X.Y.exe,
VinaText-Portable-X.Y.zip and SHA256SUMS.txt.
"""
import os, re, sys, glob, json, shutil, hashlib, datetime, subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
import make_portable

DIST = make_portable.DIST
RC_FILES = [os.path.join(ROOT, 'src', 'VinaText.rc'), os.path.join(ROOT, 'src', 'CrashReporter', 'VinaTextCrashReporter.rc')]
ISS = os.path.join(ROOT, 'installer', 'VinaTextInstaller.iss')
WEB = os.path.join(ROOT, 'webpage', 'index.html')
MSBUILD = r'C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe'
NOTES_TEMPLATE = """# VinaText {v} release notes

VinaText is a file editor and viewer for Windows: text and code, PDFs, images, audio and video, Markdown and folders in
one tabbed workspace. It requires 64-bit Windows 10 (version 1607 or later) or Windows 11.

## New

- TODO

## Improved

- TODO

## Fixed

- TODO

## Licenses

VinaText is free and open source under the MIT License. The third-party components it includes, and their
licenses, are listed in [license/THIRD-PARTY-NOTICES.md](../../license/THIRD-PARTY-NOTICES.md).
"""


# ---- text files keep their encoding, BOM and line endings -----------------------------------------------------

def read(p):
    b = open(p, 'rb').read()
    if b[:2] in (b'\xff\xfe', b'\xfe\xff'): return b.decode('utf-16'), 'utf-16'
    if b.startswith(b'\xef\xbb\xbf'): return b[3:].decode('utf-8'), 'utf-8-sig'
    return b.decode('utf-8'), 'utf-8'


def write(p, text, enc):
    if enc == 'utf-8-sig': open(p, 'wb').write(b'\xef\xbb\xbf' + text.encode('utf-8'))
    else: open(p, 'wb').write(text.encode(enc))


def sha256(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''): h.update(chunk)
    return h.hexdigest()


def step(title): print('\n== %s' % title, flush=True)


def fail(msg): raise SystemExit('release stopped: ' + msg)


# ---- version ------------------------------------------------------------------------------------------------

def parse(v):
    if not re.fullmatch(r'\d+\.\d+(\.\d+)?', v): fail('a version is X.Y or X.Y.Z, not "%s"' % v)
    parts = [int(x) for x in v.split('.')] + [0, 0]
    return v, '%d.%d.%d.0' % tuple(parts[:3]), '%d,%d,%d,0' % tuple(parts[:3])


def versions():
    """every place that states the release version: {place: version}"""
    out = {}
    for p in RC_FILES:
        t, _ = read(p)
        m = re.search(r'VALUE "ProductVersion", "([\d.]+)"', t); out[os.path.relpath(p, ROOT) + ' ProductVersion'] = m and m.group(1)
        m = re.search(r'PRODUCTVERSION (\d+),(\d+),(\d+),\d+', t)
        out[os.path.relpath(p, ROOT) + ' PRODUCTVERSION'] = m and '.'.join(m.groups()).removesuffix('.0')
    t, _ = read(ISS)
    m = re.search(r'#define MyAppVersion "([\d.]+)"', t); out['installer MyAppVersion'] = m and m.group(1)
    t, _ = read(WEB)
    for kind, rx in (('zip', r'releases/download/v([\d.]+)/VinaText-Portable-([\d.]+)\.zip'),
                     ('setup', r'releases/download/v([\d.]+)/VinaText-Setup-x64-([\d.]+)\.exe'),
                     ('checksums', r'releases/download/v([\d.]+)/SHA256SUMS\.txt')):
        found = set(re.findall(rx, t))
        vs = {x for f in found for x in (f if isinstance(f, tuple) else (f,))}
        out['website %s link' % kind] = vs.pop() if len(vs) == 1 else (sorted(vs) or None)
    m = re.search(r'"softwareVersion":"([\d.]+)"', t); out['website softwareVersion'] = m and m.group(1)
    return out


def set_version(new):
    v, file_ver, comma = parse(new)
    old = make_portable.version()
    step('set the version %s -> %s' % (old, v))
    for p in RC_FILES:
        t, enc = read(p)
        t = re.sub(r'(FILEVERSION |PRODUCTVERSION )\d+,\d+,\d+,\d+', lambda m: m.group(1) + comma, t)
        t = re.sub(r'(VALUE "FileVersion", ")[\d.]+(")', lambda m: m.group(1) + file_ver + m.group(2), t)
        t = re.sub(r'(VALUE "ProductVersion", ")[\d.]+(")', lambda m: m.group(1) + v + m.group(2), t)
        write(p, t, enc); print('  ', os.path.relpath(p, ROOT))
    t, enc = read(ISS)
    t = re.sub(r'(#define MyAppVersion ")[\d.]+(")', lambda m: m.group(1) + v + m.group(2), t)
    write(ISS, t, enc); print('  ', os.path.relpath(ISS, ROOT))
    t, enc = read(WEB)
    t = re.sub(r'releases/download/v[\d.]+/', 'releases/download/v%s/' % v, t)
    t = re.sub(r'VinaText-(Portable|Setup-x64)-[\d.]+\.(zip|exe)', lambda m: 'VinaText-%s-%s.%s' % (m.group(1), v, m.group(2)), t)
    t = re.sub(r'"softwareVersion":"[\d.]+"', '"softwareVersion":"%s"' % v, t)
    write(WEB, t, enc); print('  ', os.path.relpath(WEB, ROOT), '(download links, softwareVersion)')
    notes = os.path.join(ROOT, 'doc', 'dev', 'release_notes_%s.md' % v)
    if not os.path.exists(notes):
        open(notes, 'w', encoding='utf-8', newline='\n').write(NOTES_TEMPLATE.format(v=v)); print('   new', os.path.relpath(notes, ROOT))
    # mentions left for a person (prose, ...)
    rx = re.compile(r'(?<![\d.])%s(?![\d])' % re.escape(old))
    print('\nmentions of %s to review (not changed):' % old)
    for p in (WEB, os.path.join(ROOT, 'README.md'), os.path.join(ROOT, 'webpage', 'README.md')):
        t, _ = read(p)
        for i, line in enumerate(t.splitlines(), 1):
            if rx.search(line): print('   %s:%d  %s' % (os.path.relpath(p, ROOT), i, line.strip()[:120]))


def iscc():
    for p in (os.path.join(os.environ.get('LOCALAPPDATA', ''), 'Programs', 'Inno Setup 6', 'ISCC.exe'),
              r'C:\Program Files (x86)\Inno Setup 6\ISCC.exe', r'C:\Program Files\Inno Setup 6\ISCC.exe'):
        if os.path.exists(p): return p
    return shutil.which('iscc')


def check():
    step('1. check')
    ver = make_portable.version()
    problems = []
    for place, v in versions().items():
        ok = v == ver
        print('   %-4s %-52s %s' % ('ok' if ok else 'DIFF', place, v))
        if not ok: problems.append('%s is %s, not %s' % (place, v, ver))
    notes = os.path.join(ROOT, 'doc', 'dev', 'release_notes_%s.md' % ver)
    if not os.path.exists(notes): problems.append('no release notes: doc/dev/release_notes_%s.md' % ver)
    elif 'TODO' in open(notes, encoding='utf-8-sig').read(): problems.append('the release notes still have TODO')
    readme = open(os.path.join(ROOT, 'README.md'), encoding='utf-8-sig').read()
    # the README stays general (no "what is new in X.Y"): it links the releases page, where every version has its notes
    if 'github.com/vinadevs/VinaText/releases' not in readme: problems.append('README.md does not link the releases page')
    if not iscc(): problems.append('Inno Setup 6 is not installed (winget install JRSoftware.InnoSetup)')
    if not os.path.exists(MSBUILD): problems.append('Visual Studio 2022 MSBuild not found: ' + MSBUILD)
    r = subprocess.run(['tasklist', '/FI', 'IMAGENAME eq VinaText.exe', '/NH'], capture_output=True, text=True)
    if 'VinaText.exe' in r.stdout: problems.append('VinaText is running: close it (the build and the tests need the files)')
    st = subprocess.run(['git', 'status', '--porcelain'], cwd=ROOT, capture_output=True, text=True).stdout.strip()
    if st: print('   note: the working tree has %d uncommitted changes: commit the release before tagging it' % len(st.splitlines()))
    if problems: fail('\n  - ' + '\n  - '.join(problems))
    print('   version %s: consistent' % ver)
    return ver


def build():
    step('2. build Release|x64')
    r = subprocess.run([MSBUILD, os.path.join(ROOT, 'VinaText.sln'), '-p:Configuration=Release', '-p:Platform=x64', '-m', '-v:m', '-nologo'], cwd=ROOT)
    if r.returncode: fail('the build failed')


def sign(files, args):
    signtool = shutil.which('signtool') or next(iter(sorted(glob.glob(r'C:\Program Files (x86)\Windows Kits\10\bin\*\x64\signtool.exe'), reverse=True)), None)
    if not signtool: fail('signtool.exe not found (Windows SDK)')
    r = subprocess.run([signtool, 'sign'] + args.split() + list(files))
    if r.returncode: fail('signing failed')


def tests(mode):
    step('3. tests (%s)' % mode)
    if mode == 'none':
        print('   skipped: this build is not signed off'); return None
    cmd = [sys.executable, os.path.join(ROOT, 'tests', 'release', 'run_all.py')]
    if mode == 'quick': cmd += ['--only', 'smoke,regression,package']
    r = subprocess.run(cmd, cwd=ROOT)
    reports = sorted(glob.glob(os.path.join(ROOT, 'tests', 'release', 'reports', '*-*', 'report.md')), key=os.path.getmtime)
    if r.returncode: fail('tests failed: read %s' % (reports[-1] if reports else 'the output above'))
    return reports[-1] if reports else None


def installer(ver, folder, sign_args):
    step('5. installer')
    if sign_args: sign([os.path.join(folder, f) for f in ('VinaText.exe', 'VinaTextCrashReporter.exe')], sign_args)
    out = os.path.join(make_portable.dist_dir(ver), 'VinaText-Setup-x64-%s.exe' % ver)
    if os.path.exists(out): os.remove(out)
    r = subprocess.run([iscc(), '/Q', '/DMyAppVersion=' + ver, '/DSourceDir=' + folder, '/O' + make_portable.dist_dir(ver), ISS])
    if r.returncode or not os.path.exists(out): fail('the installer did not compile')
    if sign_args: sign([out], sign_args)
    print('  ', out, '(%.1f MB)' % (os.path.getsize(out) / 1048576))
    return out


def notes(ver, assets, report):
    step('6. checksums and release text')
    sums = os.path.join(make_portable.dist_dir(ver), 'SHA256SUMS.txt')
    lines = ['%s  %s' % (sha256(a), os.path.basename(a)) for a in assets]
    open(sums, 'w', newline='\n').write('\n'.join(lines) + '\n')
    for a in assets:                                # one checksum file per asset is replaced by SHA256SUMS.txt
        if os.path.exists(a + '.sha256'): os.remove(a + '.sha256')
    body = open(os.path.join(ROOT, 'doc', 'dev', 'release_notes_%s.md' % ver), encoding='utf-8-sig').read()
    body = re.sub(r'^# .*\n+', '', body, count=1)
    body = body.replace('](../../license/', '](https://github.com/vinadevs/VinaText/blob/v%s/license/' % ver)
    body = re.sub(r'\]\(([a-z_]+\.md)\)', lambda m: '](https://github.com/vinadevs/VinaText/blob/v%s/doc/dev/%s)' % (ver, m.group(1)), body)
    dl = ['## Downloads', '',
          '| File | For | SHA-256 |', '|---|---|---|']
    for a in assets:
        n = os.path.basename(a)
        kind = 'Installer: for you only (no administrator) or for everyone' if n.endswith('.exe') else 'Portable: extract the whole archive to a writable folder, run VinaText.exe'
        dl.append('| `%s` (%.1f MB) | %s | `%s` |' % (n, os.path.getsize(a) / 1048576, kind, sha256(a)))
    dl += ['', 'Check a download in PowerShell: `Get-FileHash <file>` (the checksums are also in `SHA256SUMS.txt`).', '']
    text = '\n'.join(dl) + '\n' + body
    out = os.path.join(make_portable.dist_dir(ver), 'release-notes-%s.md' % ver)
    open(out, 'w', encoding='utf-8', newline='\n').write(text)
    print('  ', sums); print('  ', out)
    return sums, out


def main():
    a = sys.argv[1:]
    if '--set-version' in a:
        set_version(a[a.index('--set-version') + 1]); return
    ver = check()
    if '--check' in a: return
    if '--no-build' not in a: build()
    mode = a[a.index('--tests') + 1] if '--tests' in a else 'full'
    if mode not in ('full', 'quick', 'none'): fail('--tests full|quick|none')
    sign_args = a[a.index('--sign') + 1] if '--sign' in a else None
    if sign_args: sign([os.path.join(make_portable.BIN, f) for f in ('VinaText.exe', 'VinaTextCrashReporter.exe')], sign_args)
    report = tests(mode)
    step('4. portable package')
    folder, zpath, _ = make_portable.build(ver)
    print('  ', zpath, '(%.1f MB)' % (os.path.getsize(zpath) / 1048576))
    setup = installer(ver, folder, None)
    if sign_args: sign([setup], sign_args)
    sums, text = notes(ver, [setup, zpath], report)
    step('done: VinaText %s' % ver)
    print('   test report : %s' % (report or 'NOT RUN (--tests none): do not publish this build'))
    print('   upload      : %s, %s, %s' % (os.path.basename(setup), os.path.basename(zpath), os.path.basename(sums)))
    print('   release text: %s' % text)
    print('\nto publish, after reading the report and the UAT sign-off (nothing has been published):')
    print('   git tag -a v%s -m "VinaText %s" && git push origin v%s' % (ver, ver, ver))
    print('   gh release create v%s "%s" "%s" "%s" --title "VinaText %s" --notes-file "%s"' % (ver, setup, zpath, sums, ver, text))
    print('   then publish webpage/ to the website host')


if __name__ == '__main__':
    main()
