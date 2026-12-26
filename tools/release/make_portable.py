"""make_portable.py: builds the portable package of a release from the Release build.

  dist/<version>/VinaText-Portable-<version>/       the folder (the installer packs this folder: installer/VinaTextInstaller.iss)
  dist/<version>/VinaText-Portable-<version>.zip    the download (the website links github.com/.../releases/download/v<version>/<this>)

Each release has its own folder in dist/, which also gets the setup program, SHA256SUMS.txt and the release text
(tools/release/release.py).

Only what a user needs is copied: the programs and DLLs (with the Visual C++ and MFC runtime), Packages, license and
the icon. Never copied: symbol and build files (*.pdb, *.ilk, *.exp, *.lib, *.iobj, *.ipdb), AppData (settings,
sessions, crash reports and logs of the build machine), key or certificate files.
Build Release first (MSBuild VinaText.sln -p:Configuration=Release -p:Platform=x64).

usage: python tools/release/make_portable.py [--version X.Y]
"""
import os, sys, re, shutil, zipfile, hashlib

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
BIN = os.path.join(ROOT, 'bin', 'x64', 'Release')
DIST = os.path.join(ROOT, 'dist')
EXCLUDE_EXT = ('.pdb', '.ilk', '.exp', '.lib', '.iobj', '.ipdb', '.pem', '.pfx', '.p12', '.key', '.bak', '.log', '.tmp', '.dmp')
EXCLUDE_DIRS = ('appdata',)
TOP_FILES = ('VinaText.exe', 'VinaTextCrashReporter.exe', 'crashpad_handler.exe', 'VinaTextEditor.dll', 'VinaTextLexer.dll',
             'VinaTextArchive.dll', 'pdfium.dll', 'msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll', 'mfc140u.dll')
TOP_DIRS = ('Packages', 'license')


def version():
    rc = open(os.path.join(ROOT, 'src', 'VinaText.rc'), 'rb').read()
    text = rc.decode('utf-16') if rc[:2] in (b'\xff\xfe', b'\xfe\xff') else rc.decode('utf-8', 'replace')
    return re.search(r'VALUE "ProductVersion", "([\d.]+)"', text).group(1)


def dist_dir(ver):
    """the folder of one release: dist/<version>"""
    return os.path.join(DIST, ver)


def build(ver=None):
    ver = ver or version()
    name = 'VinaText-Portable-%s' % ver
    out = os.path.join(dist_dir(ver), name)
    if os.path.exists(out): shutil.rmtree(out)
    os.makedirs(out)
    missing = [f for f in TOP_FILES + TOP_DIRS if not os.path.exists(os.path.join(BIN, f))]
    if missing: raise SystemExit('the Release build is incomplete: %s' % missing)
    for f in TOP_FILES:
        shutil.copy2(os.path.join(BIN, f), out)
    for d in TOP_DIRS:
        for base, dirs, files in os.walk(os.path.join(BIN, d)):
            dirs[:] = [x for x in dirs if x.lower() not in EXCLUDE_DIRS]
            rel = os.path.relpath(base, BIN)
            os.makedirs(os.path.join(out, rel), exist_ok=True)
            for f in files:
                if f.lower().endswith(EXCLUDE_EXT): continue
                shutil.copy2(os.path.join(base, f), os.path.join(out, rel, f))
    shutil.copy2(os.path.join(ROOT, 'res', 'app.ico'), os.path.join(out, 'VinaText.ico'))
    zpath = os.path.join(dist_dir(ver), name + '.zip')
    if os.path.exists(zpath): os.remove(zpath)
    with zipfile.ZipFile(zpath, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for base, dirs, files in os.walk(out):
            for f in sorted(files):
                p = os.path.join(base, f)
                z.write(p, os.path.join(name, os.path.relpath(p, out)))
    digest = hashlib.sha256(open(zpath, 'rb').read()).hexdigest()
    open(zpath + '.sha256', 'w').write('%s  %s\n' % (digest, os.path.basename(zpath)))
    return out, zpath, digest


if __name__ == '__main__':
    v = sys.argv[sys.argv.index('--version') + 1] if '--version' in sys.argv else None
    folder, z, digest = build(v)
    print('folder :', folder)
    print('zip    :', z, '(%.1f MB)' % (os.path.getsize(z) / 1048576))
    print('sha256 :', digest)
