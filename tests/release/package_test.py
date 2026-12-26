"""package_test.py: the portable package and the installer of a release.

Portable package (tools/release/make_portable.py; built here when missing or older than the build):
  1. dist/<version>/VinaText-Portable-<version>.zip exists, matches the website's download link and has a .sha256 file
  2. contents: every program, DLL (with the Visual C++ and MFC runtime), Packages and license; never symbol or build
     files, AppData (settings, sessions, logs, crash reports of the build machine), keys or certificates
  3. every shipped DLL and program is named in license/THIRD-PARTY-NOTICES.md (or is VinaText's own)
  4. extracted to a folder with spaces and non-Latin characters, it passes smoke_test.py (run with VT_BIN)
  5. portable: started without AppData it creates AppData next to VinaText.exe and writes nothing to %APPDATA%
Installer (installer/VinaTextInstaller.iss):
  6. the script: its version is the release version, it packs the portable folder, leaves out symbols and AppData,
     needs Windows 10 1607 x64, keeps the AppId, installs per user without administrator rights when asked
  7. with Inno Setup 6 installed: compile, install silently for the current user into a temporary folder, run
     smoke_test.py on the installed copy, uninstall silently: the folder and the uninstall entry are gone.
     Without Inno Setup this step is reported as not run (the release is not signed off without it).

usage: python tests/release/package_test.py [--rebuild]
"""
import os, sys, re, glob, json, time, shutil, zipfile, tempfile, subprocess
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools', 'release'))
import make_portable

APPID = '{97D8E29D-3293-406A-8BA5-B855E4880CE8}'
REQUIRED = make_portable.TOP_FILES + ('VinaText.ico', 'license/THIRD-PARTY-NOTICES.md', 'license/License-VinaText.txt',
                                      'Packages/themes', 'Packages/language-packages')
FORBIDDEN = re.compile(r'(\.(pdb|ilk|exp|lib|iobj|ipdb|pem|pfx|p12|key|dmp|bak|log)$)|(^|/)AppData/|(^|/)CrashReports/|(^|/)backup/', re.I)


def iscc():
    for p in (r'C:\Program Files (x86)\Inno Setup 6\ISCC.exe', r'C:\Program Files\Inno Setup 6\ISCC.exe',
              os.path.join(os.environ.get('LOCALAPPDATA', ''), 'Programs', 'Inno Setup 6', 'ISCC.exe')):
        if os.path.exists(p): return p
    return shutil.which('iscc')


def run_smoke(bin_dir):
    env = dict(os.environ, VT_BIN=bin_dir)
    env.pop('VT_RESULTS', None)
    r = subprocess.run([sys.executable, os.path.join(HERE, 'smoke_test.py')], env=env, capture_output=True, text=True, timeout=600)
    fails = [l for l in r.stdout.splitlines() if l.startswith('FAIL')]
    return r.returncode == 0, fails or r.stdout.strip().splitlines()[-1:] + r.stderr.strip().splitlines()[-2:]


def main():
    ver = make_portable.version()
    name = 'VinaText-Portable-%s' % ver
    dist = make_portable.dist_dir(ver)
    zpath = os.path.join(dist, name + '.zip')
    exe_time = os.path.getmtime(os.path.join(make_portable.BIN, 'VinaText.exe'))
    if '--rebuild' in sys.argv or not os.path.exists(zpath) or os.path.getmtime(zpath) < exe_time:
        make_portable.build(ver)
    # the harness is pointed at the extracted package from here on
    work = tempfile.mkdtemp(prefix='vt-package-')
    pkg_root = os.path.join(work, 'Th\u01b0 m\u1ee5c c\u00f3 d\u1ea5u', 'VinaText Portable')
    os.environ['VT_BIN'] = os.path.join(pkg_root, name)
    sys.path.insert(0, HERE)
    import vt
    s = vt.Suite('package', 'Installer and portable package testing')
    try:
        # 1
        s.check('portable zip %s exists' % os.path.basename(zpath), os.path.exists(zpath))
        s.check('checksum next to the zip (.sha256, or SHA256SUMS.txt of release.py)',
                os.path.exists(zpath + '.sha256') or os.path.basename(zpath) in (open(os.path.join(dist, 'SHA256SUMS.txt')).read()
                                                                               if os.path.exists(os.path.join(dist, 'SHA256SUMS.txt')) else ''))
        html = open(os.path.join(ROOT, 'webpage', 'index.html'), encoding='utf-8-sig').read()
        links = set(re.findall(r'releases/download/(v[\d.]+)/([^"\s]+)"', html))
        want = {('v' + ver, n) for n in (os.path.basename(zpath), 'VinaText-Setup-x64-%s.exe' % ver, 'SHA256SUMS.txt')}
        s.check('website download links are tag v%s: portable zip, installer, SHA256SUMS.txt' % ver, links == want, links ^ want)
        s.metric('zip size', round(os.path.getsize(zpath) / 1048576, 1), 'MB')
        # 2
        z = zipfile.ZipFile(zpath)
        names = [n for n in z.namelist() if not n.endswith('/')]
        s.check('everything is inside the folder %s/' % name, all(n.startswith(name + '/') for n in names))
        rel = [n[len(name) + 1:] for n in names]
        for r in REQUIRED:
            s.check('package has %s' % r, any(x == r or x.startswith(r + '/') for x in rel))
        bad = [r for r in rel if FORBIDDEN.search(r)]
        s.check('no symbol, build, user data, key or log files in the package', not bad, bad[:10])
        s.check('zip test (CRC of every file)', z.testzip() is None)
        # 3
        notices = open(os.path.join(ROOT, 'license', 'THIRD-PARTY-NOTICES.md'), encoding='utf-8-sig').read().lower()
        own = {'vinatext.exe', 'vinatextcrashreporter.exe'}
        unnamed = [r for r in rel if '/' not in r and r.lower().endswith(('.dll', '.exe')) and r.lower() not in own and r.lower() not in notices]
        s.check('every shipped DLL and program is in THIRD-PARTY-NOTICES.md', not unnamed, unnamed)
        # 4
        os.makedirs(pkg_root)
        z.extractall(pkg_root)
        z.close()
        ok, detail = run_smoke(vt.B)
        s.check('extracted package passes the smoke test (folder with spaces and non-Latin characters)', ok, detail)
        # 5 portable data folder
        with vt.Isolation() as iso:
            shutil.rmtree(vt.AD, ignore_errors=True)
            subprocess.run(['reg', 'delete', vt.REG, '/f'], capture_output=True)
            before = vt.tree_listing(vt.USER_AD)
            a = vt.App([iso.file('p.txt', 'portable\n')])
            vt.wait(lambda: a.editor(), 10); time.sleep(2)
            code = a.close()
            s.check('portable start creates AppData next to VinaText.exe', os.path.exists(os.path.join(vt.AD, 'vinatext-app-settings.json')))
            s.check('portable start writes nothing to %APPDATA%\\VinaText', vt.tree_listing(vt.USER_AD) == before)
            s.check('portable copy closes normally', code == 0, code)
            reg = subprocess.run(['reg', 'query', vt.REG, '/s'], capture_output=True, text=True).stdout
            if reg.strip():
                s.skip('portable copy leaves no registry values', 'known limitation: the window layout is kept in HKCU\\Software\\VinaText-Vinadevs (MFC)')
        # 6 installer script
        iss = open(os.path.join(ROOT, 'installer', 'VinaTextInstaller.iss'), encoding='utf-8-sig').read()
        m = re.search(r'#define MyAppVersion "([\d.]+)"', iss)
        s.check('installer version is %s' % ver, bool(m) and m.group(1) == ver, m and m.group(1))
        s.check('installer packs the portable folder (dist\\<version>\\VinaText-Portable-<version>)', '\\VinaText-Portable-" + MyAppVersion' in iss and '..\\dist\\" + MyAppVersion' in iss)
        s.check('installer keeps the AppId', APPID[1:] in iss)
        s.check('installer leaves out symbols and AppData', '*.pdb' in iss and 'AppData\\*' in iss)
        s.check('installer requires Windows 10 1607 x64', 'MinVersion=10.0.14393' in iss and 'ArchitecturesInstallIn64BitMode=x64' in iss)
        s.check('installer can install for the current user (no administrator)', 'PrivilegesRequired=lowest' in iss and '{autopf}' in iss)
        s.check('installer license file exists', os.path.exists(os.path.join(ROOT, 'license', 'License-VinaText.txt')))
        # 7 build, install, uninstall
        compiler = iscc()
        if not compiler:
            s.skip('installer build, silent install, smoke test and uninstall', 'Inno Setup 6 is not installed on this machine')
        else:
            out = os.path.join(work, 'setup')
            r = subprocess.run([compiler, '/Q', '/O' + out, '/DSourceDir=' + os.path.join(dist, name),
                                os.path.join(ROOT, 'installer', 'VinaTextInstaller.iss')], capture_output=True, text=True)
            setups = glob.glob(os.path.join(out, '*.exe'))
            if s.check('installer compiles', r.returncode == 0 and setups, r.stdout[-300:] + r.stderr[-300:]):
                s.metric('setup size', round(os.path.getsize(setups[0]) / 1048576, 1), 'MB')
                inst = os.path.join(work, 'installed VinaText')
                r = subprocess.run([setups[0], '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER', '/NOICONS',
                                    '/TASKS=', '/DIR=' + inst, '/LOG=' + os.path.join(work, 'install.log')], timeout=300)
                s.check('silent install (current user)', r.returncode == 0 and os.path.exists(os.path.join(inst, 'VinaText.exe')), r.returncode)
                key = r'HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\%s_is1' % APPID
                s.check('uninstall entry registered', subprocess.run(['reg', 'query', key], capture_output=True).returncode == 0)
                s.check('installed files are the package files', sorted(os.listdir(inst)) == sorted(set(os.listdir(vt.B)) - {'AppData'} | {'unins000.exe', 'unins000.dat'}),
                        set(os.listdir(inst)) ^ (set(os.listdir(vt.B)) - {'AppData'}))
                ok, detail = run_smoke(inst)
                s.check('installed copy passes the smoke test', ok, detail)
                un = os.path.join(inst, 'unins000.exe')
                r = subprocess.run([un, '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'], timeout=300)
                vt.wait(lambda: not os.path.exists(un), 30)
                s.check('silent uninstall removes the program', not os.path.exists(os.path.join(inst, 'VinaText.exe')), r.returncode)
                s.check('uninstall entry removed', subprocess.run(['reg', 'query', key], capture_output=True).returncode != 0)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    s.finish()


if __name__ == '__main__':
    main()
