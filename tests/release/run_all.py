"""run_all.py: the release test suite of VinaText. Runs every test category against the Release build and writes the
report and the sign-off sheet.

  python tests/release/run_all.py                    every category (about 30 minutes)
  python tests/release/run_all.py --only smoke,gui   some categories (names below)
  python tests/release/run_all.py --list             the categories and their tests

Before: build Release (MSBuild VinaText.sln -p:Configuration=Release -p:Platform=x64), close VinaText (the tests refuse
to start while it runs). Every app test runs with its own application data and registry key, and puts the user's
back afterwards (vt.py Isolation; the older suites do the same).

Output (tests/release/reports/<version>-<date>/):
  report.md     every category, every test, every check that failed or was skipped, metrics; the sign-off sheet
  results.json  the same as data
  logs/         the full output of every test
A category passes when all of its tests pass. Skipped checks are listed: each is a known limitation or a step that
needs another machine (Windows 10, Inno Setup). User acceptance needs a person: UAT_checklist.md (signed in the report).
"""
import os, sys, json, time, subprocess, platform, datetime, shutil

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..'))
sys.path.insert(0, HERE)
PY = sys.executable
REL_PACKAGES = os.path.join(ROOT, 'bin', 'x64', 'Release', 'Packages', 'themes')

# category key, title, [(test name, command, timeout in seconds)]
CATEGORIES = [
    ('unit', 'Unit testing', [
        ('settings', ['tests/settings/run.py'], 600),
        ('themes', ['tests/themes/run.py', REL_PACKAGES], 600),
        ('minimap', ['tests/minimap/run.py'], 600),
        ('markdown renderer', ['tests/markdown/run.py', '--release'], 900),
        ('text compare engine', ['tests/textdiff/run.py', '--release'], 900),
        ('terminal engine', ['tests/terminal/run.py', '--unit', '--release'], 900),
        ('crash reporting core', ['tests/crash/run.py', 'unit'], 900),
        ('office viewer engine (formats, security, limits)', ['tests/office/run.py'], 1200),
        ('archive viewer engine (formats, passwords, damaged and hostile files)', ['tests/archive/run.py', '--large', '--fuzz', '40'], 1800),
        ('languages (files, placeholders, plural forms, damaged files)', ['tests/localization/run.py'], 600),
        ('prompt studio engine (240 templates, variables, exports, damaged files)', ['tests/promptstudio/run.py'], 900),
        ('release check core (versions, release data, URLs, limits, timeouts, mock GitHub server)', ['tests/releasecheck/run.py'], 600),
    ]),
    ('integration', 'Integration testing', [
        ('watcher, session, single instance', ['tests/release/integration_test.py'], 900),
        ('search files and text', ['tests/search/search_test.py'], 1200),
        ('text compare in the app', ['tests/textdiff/release_smoke.py'], 900),
        ('office viewer in the app (read-only, errors, leaks)', ['tests/office/app_test.py'], 1500),
        ('archive viewer in the app (read-only, preview, passwords, privacy, leaks)', ['tests/archive/app_test.py'], 1500),
        ('prompt studio in the app (library, forms, context, export, designer, privacy, leaks)', ['tests/promptstudio/app_test.py', '--all'], 1800),
        ('languages in the app (menu in nine languages, open documents, damaged files, leaks)', ['tests/localization/app_test.py'], 900),
        ('prompt studio, random use (no freeze)', ['tests/promptstudio/monkey_test.py'], 900),
        ('release check in the app (mock GitHub server, no browser)', ['tests/release/release_check_test.py'], 600),
    ]),
    ('functional', 'Functional testing', [('functional', ['tests/release/functional_test.py'], 1200),
        ('Tools menu', ['tests/release/tools_menu_test.py'], 400),
        ('undo and redo in every document type', ['tests/release/undo_test.py'], 600),
        ('Document menu text commands (lines, case, sort, convert, comments, selections)', ['tests/release/editor_commands_test.py'], 600),
        ('encodings and line endings (convert, reload, saved byte for byte)', ['tests/release/encoding_test.py'], 300),
        ('View menu (panels, margins, symbols, folding, zoom, split, full screen)', ['tests/release/view_test.py'], 300),
        ('document tabs, tab groups and Workspace commands', ['tests/release/tabs_test.py'], 400),
        ('File Explorer shortcut menu commands', ['tests/release/explorer_commands_test.py'], 400),
        ('Image, PDF and Media viewer commands', ['tests/release/viewers_test.py'], 400)]),
    ('regression', 'Regression testing', [
        ('fixed bugs', ['tests/release/regression_test.py'], 900),
        ('icon of the preview tab', ['tests/release/preview_icon_test.py'], 300),
        ('File Explorer tree follows the disk (outside changes, Refresh, folders not held, no freeze)', ['tests/release/explorer_tree_test.py'], 300),
        ('messages (spelling, catalog)', ['@messages'], 600),
    ]),
    ('gui', 'GUI automation testing', [('menus and dialogs, both themes', ['tests/release/gui_test.py'], 3600)]),
    ('uat', 'User Acceptance Testing (UAT)', [('acceptance checklist (a person)', ['@uat'], 10)]),
    ('smoke', 'Smoke testing', [('smoke', ['tests/release/smoke_test.py'], 600)]),
    ('stress', 'Stress testing', [('stress', ['tests/release/stress_test.py'], 1800)]),
    ('performance', 'Performance testing', [('performance', ['tests/release/perf_test.py'], 1200),
        ('release check cost and 40 checks in a row (mock GitHub server)', ['tests/release/release_check_perf_test.py'], 900)]),
    ('leak', 'Memory and resource leak testing', [('leaks', ['tests/release/leak_test.py'], 1800)]),
    ('security', 'Security testing', [('security', ['tests/release/security_test.py'], 1200)]),
    ('compatibility', 'Compatibility testing', [('compatibility', ['tests/release/compatibility_test.py'], 900)]),
    ('crash', 'Crash recovery testing', [
        ('crash reports of the app', ['tests/crash/vinatext_crash_test.py'], 1800),
        ('repeated crashes', ['tests/crash/stress_test.py'], 1800),
        ('unsaved work after a crash', ['tests/session/session_snapshot_test.py'], 900),
        ('crash probe (every crash kind)', ['tests/crash/run.py', 'probe'], 900),
    ]),
    ('package', 'Installer and portable package testing', [('portable zip and installer', ['tests/release/package_test.py', '--rebuild'], 1800)]),
]


def spellcheck_exe(work):
    """builds tools/messages/spellcheck.cpp (the local Windows spell checker) into work"""
    exe = os.path.join(work, 'spellcheck.exe')
    if os.path.exists(exe): return exe
    vcvars = r'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'
    bat = os.path.join(work, 'build_spellcheck.bat')
    open(bat, 'w').write('@call "%s" >nul\r\ncd /d "%s"\r\ncl /nologo /EHsc /O2 /Fe:spellcheck.exe "%s" ole32.lib >nul\r\n'
                         % (vcvars, work, os.path.join(ROOT, 'tools', 'messages', 'spellcheck.cpp')))
    subprocess.run(['cmd', '/c', bat], capture_output=True)
    return exe if os.path.exists(exe) else None


def uat_result():
    """the person's sign-off: tests/release/reports/UAT-<version>.md with every box ticked and a name"""
    import vt
    p = os.path.join(HERE, 'reports', 'UAT-%s.md' % vt.app_version())
    if not os.path.exists(p):
        return 'pending', 'not signed: copy UAT_checklist.md to %s, go through it and sign' % os.path.relpath(p, ROOT)
    t = open(p, encoding='utf-8-sig').read()
    open_boxes = t.count('- [ ]')
    signed = any(l.lower().startswith('signed by:') and l.split(':', 1)[1].strip() for l in t.splitlines())
    if open_boxes or not signed:
        return 'fail', '%d scenarios not ticked%s' % (open_boxes, '' if signed else ', not signed')
    return 'pass', 'signed (%s)' % os.path.relpath(p, ROOT)


def run_test(cmd, timeout, logs, name, work):
    json_out = os.path.join(work, '%s.json' % name.replace(' ', '_').replace(',', '').replace('(', '').replace(')', ''))
    env = dict(os.environ, VT_RESULTS=json_out, PYTHONIOENCODING='utf-8')
    if cmd[0] == '@uat':
        st, detail = uat_result()
        return {'status': st, 'detail': detail, 'seconds': 0, 'items': []}
    if cmd[0] == '@messages':
        exe = spellcheck_exe(work)
        if not exe: return {'status': 'fail', 'detail': 'spellcheck.exe could not be built', 'seconds': 0, 'items': []}
        cmd = ['tools/messages/check_messages.py', '.', exe, '--strict']
    t0 = time.time()
    log = os.path.join(logs, name.replace(' ', '_').replace(',', '').replace('(', '').replace(')', '') + '.log')
    try:
        r = subprocess.run([PY] + cmd, cwd=ROOT, env=env, capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=timeout)
        out, code = r.stdout + r.stderr, r.returncode
    except subprocess.TimeoutExpired as e:
        out, code = (e.stdout or '') + '\nTIMEOUT after %d s' % timeout if isinstance(e.stdout, str) else 'TIMEOUT after %d s' % timeout, -1
    open(log, 'w', encoding='utf-8').write(out)
    items = []
    if os.path.exists(json_out):
        items = json.load(open(json_out, encoding='utf-8')).get('items', [])
    lines = [l for l in out.strip().splitlines() if l.strip()]
    summary = lines[-1] if lines else ''
    if code != 0 and not any(i['status'] == 'fail' for i in items):
        fails = [l for l in lines if l.startswith('FAIL') or 'Error' in l or 'TIMEOUT' in l][:5]
        items.append({'name': 'exit code %d' % code, 'status': 'fail', 'detail': ' | '.join(fails) or summary})
    metrics = json.load(open(json_out, encoding='utf-8')).get('metrics', {}) if os.path.exists(json_out) else {}
    return {'status': 'pass' if code == 0 else 'fail', 'detail': summary, 'seconds': round(time.time() - t0),
            'items': items, 'metrics': metrics, 'log': os.path.relpath(log, ROOT)}


def main():
    if '--list' in sys.argv:
        for key, title, tests in CATEGORIES:
            print('%-14s %s' % (key, title))
            for n, c, t in tests: print('               - %s: %s' % (n, ' '.join(c)))
        return
    import vt
    if vt.vinatext_running():
        raise SystemExit('VinaText is running: close it first (the release tests never close it for you)')
    only = set(sys.argv[sys.argv.index('--only') + 1].split(',')) if '--only' in sys.argv else None
    ver = vt.app_version()
    stamp = datetime.datetime.now().strftime('%Y%m%d-%H%M')
    out = os.path.join(HERE, 'reports', '%s-%s' % (ver, stamp))
    logs = os.path.join(out, 'logs'); os.makedirs(logs)
    work = os.path.join(out, 'work'); os.makedirs(work)
    results, t0 = [], time.time()
    for key, title, tests in CATEGORIES:
        if only and key not in only: continue
        cat = {'key': key, 'title': title, 'tests': []}
        for name, cmd, timeout in tests:
            print('[%s] %s ...' % (title, name), flush=True)
            r = run_test(cmd, timeout, logs, name, work)
            r['name'] = name
            cat['tests'].append(r)
            print('    %s  %s' % (r['status'].upper(), r['detail']), flush=True)
        sts = [t['status'] for t in cat['tests']]
        cat['status'] = 'fail' if 'fail' in sts else 'pending' if 'pending' in sts else 'pass'
        results.append(cat)
    shutil.rmtree(work, ignore_errors=True)
    v = vt.version_of(vt.EXE); exe_ver = v.get('FileVersion') if isinstance(v, dict) else v
    w = sys.getwindowsversion()
    env_info = {'version': ver, 'file version': exe_ver, 'windows': 'Windows %s build %d' % ('11' if w.build >= 22000 else '10', w.build),
                'machine': platform.machine(), 'python': platform.python_version(), 'date': datetime.datetime.now().isoformat(timespec='minutes'),
                'minutes': round((time.time() - t0) / 60, 1), 'partial run': bool(only)}
    json.dump({'environment': env_info, 'categories': results}, open(os.path.join(out, 'results.json'), 'w', encoding='utf-8'), indent=1)
    write_report(out, env_info, results)
    auto_ok = all(c['status'] == 'pass' for c in results if c['key'] != 'uat')
    print('\nreport: %s' % os.path.join(out, 'report.md'))
    print('automated categories: %s' % ('ALL PASSED' if auto_ok else 'FAILURES'))
    sys.exit(0 if auto_ok else 1)


def write_report(out, env, results):
    L = ['# VinaText %s release test report' % env['version'], '',
         '%s, %s %s, Python %s, %.1f minutes%s' % (env['date'], env['windows'], env['machine'], env['python'], env['minutes'],
                                                   ' (partial run)' if env['partial run'] else ''),
         'VinaText.exe file version %s.' % env['file version'], '', '## Summary', '',
         '| Category | Result | Tests | Checks passed / failed / skipped |', '|---|---|---|---|']
    import re
    for c in results:
        p = f = sk = 0
        for t in c['tests']:
            its = t['items']
            if its:
                p += sum(i['status'] == 'pass' for i in its); f += sum(i['status'] == 'fail' for i in its); sk += sum(i['status'] == 'skip' for i in its)
            else:   # the older suites print "<n> passed, <m> failed" or "<n> checks, <m> failed" instead of writing JSON
                m = re.search(r'(\d+) (?:passed|checks)[, ]+(\d+) fail', t['detail'])
                if m: p += int(m.group(1)); f += int(m.group(2))
                elif t['status'] == 'fail': f += 1
        L.append('| %s | **%s** | %d | %d / %d / %d |' % (c['title'], c['status'].upper(), len(c['tests']), p, f, sk))
    L += ['', '## Details', '']
    for c in results:
        L += ['### %s: %s' % (c['title'], c['status'].upper()), '']
        for t in c['tests']:
            L.append('- **%s**: %s (%s s). %s%s' % (t['name'], t['status'].upper(), t.get('seconds', 0), t['detail'],
                                                  ' Log: `%s`' % t['log'].replace('\\', '/') if t.get('log') else ''))
            for i in t['items']:
                if i['status'] != 'pass':
                    L.append('  - %s: %s%s' % (i['status'].upper(), i['name'], ' (%s)' % i['detail'] if i['detail'] else ''))
            for k, m in (t.get('metrics') or {}).items():
                L.append('  - metric: %s = %s %s' % (k, m['value'], m['unit']))
        L.append('')
    auto_ok = all(c['status'] == 'pass' for c in results if c['key'] != 'uat')
    uat = next((c for c in results if c['key'] == 'uat'), None)
    L += ['## Sign-off', '',
          '- Automated categories: **%s**' % ('all passed' if auto_ok else 'NOT passed: do not release'),
          '- User acceptance: **%s**' % (uat['status'].upper() if uat else 'not run'),
          '- Skipped checks above: each is a known limitation (documented) or needs another machine; review them before release.',
          '- Release assets: tag `v%s`, `VinaText-Portable-%s.zip` (the website download link).' % (env['version'], env['version']),
          '', 'Release approved by: ____________________  Date: __________', '']
    open(os.path.join(out, 'report.md'), 'w', encoding='utf-8').write('\n'.join(L))


if __name__ == '__main__':
    main()
