"""app_test.py: the nine languages in the Release VinaText (isolated, see tests/release/vt.py).

Languages are changed as a person does it: Settings > Language > Apply or OK, by window messages to the test's own
VinaText only. Checks: the whole main menu in every language, open documents and their state, terminals, cancel,
restart, files that are missing or damaged (in a copy of the program), resources and times of many changes.

usage: python tests/localization/app_test.py [--switches N]     N: language changes of the stress part (default 270)
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

from ui import *  # noqa: F401,F403
import gallery
import ui

LIMITS = {'gdi': 40, 'user': 40, 'handles': 150, 'private_mb': 40}
MF_BYPOSITION = 0x400
L = {t: ui.pack(t) for t in ui.TAGS}
KEYS = {}
for key, text in L['en-US'].items():
    if key.startswith('menu.main.'): KEYS.setdefault(text, []).append(key)


def walk(menu, path=()):
    """[(path of positions, command, text)] of a whole menu"""
    out = []
    for i in range(u.GetMenuItemCount(H(menu))):
        b = C.create_unicode_buffer(400); u.GetMenuStringW(H(menu), i, b, 400, MF_BYPOSITION)
        sub = u.GetSubMenu(H(menu), i); iid = u.GetMenuItemID(H(menu), i)
        out.append((path + (i,), iid, b.value))
        if sub: out += walk(sub, path + (i,))
    return out


import ctypes as C  # noqa: E402
u.GetSubMenu.restype = H; u.GetMenu.restype = H


def bar(app): return walk(u.GetMenu(H(app.main)))


def menu_problems(app, english, tag):
    """the main menu compared with the menu in English: every text must be a translation of its English text"""
    now, bad, checked = bar(app), [], 0
    if len(now) != len(english): return ['%d entries, in English %d' % (len(now), len(english))], 0
    for (p, i, e), (p2, i2, t) in zip(english, now):
        if i != i2: bad.append('command %s became %s' % (i, i2)); continue
        if e and not t: bad.append('empty: ' + e); continue
        if e not in KEYS: continue                    # recent files, extensions: texts of the user
        checked += 1
        if t not in {L[tag][k] for k in KEYS[e]}: bad.append('%r is %r' % (e, t))
    return bad, checked


def state(app, ed):
    return (app.get_text(ed), app.sci(2008, ed=ed), app.sci(2009, ed=ed), app.sci(2152, ed=ed), app.sci(vt.SCI_CANUNDO, ed=ed), app.sci(2159, ed=ed))  # position, anchor, first line, undo, modified


def children(pid):
    r = subprocess.run(['powershell', '-NoProfile', '-Command', "(Get-CimInstance Win32_Process -Filter 'ParentProcessId=%d').ProcessId" % pid], capture_output=True, text=True).stdout
    return sorted(int(x) for x in r.split())


def documents(s):
    with vt.Isolation() as iso:
        files = gallery.make_files(iso)
        long_text = iso.file('long.txt', ''.join('line %d\n' % i for i in range(500)))
        app = vt.App([long_text])
        try:
            wait(lambda: app.editor(), 20)
            s.check('VinaText starts in English', bar(app)[0][2].startswith('&File') or any(t == '&File' for p, i, t in bar(app)), bar(app)[0])
            names = [k for k in files if k != 'text']
            for i, k in enumerate(names): app.open_files([files[k]]); app.wait_tabs(i + 2)
            app.post_cmd(R['ID_PROMPT_NEW']); app.wait_tabs(len(names) + 2); app.post_cmd(R['ID_OPEN_NEW_CMD_TAB']); app.wait_tabs(len(names) + 3)
            time.sleep(1.5); frames = set(app.frames()); shells = children(app.p.pid)
            app.activate('long.txt'); ed = app.editor(); app.append_text('thêm văn bản 変更\n'.encode(), ed); app.sci(2160, 900, 950, ed); app.sci(2613, 80, 0, ed)
            before = state(app, ed); s.check('the document is changed and can be undone', before[4] == 1 and before[5] == 1, before[1:])
            s.check('a shell runs in the terminal', len(shells) >= 1, shells)
            english = bar(app); bad, n = menu_problems(app, english, 'en-US'); s.check('the menu in English (%d texts)' % n, not bad and n > 480, bad[:5])
            for tag in ui.TAGS[1:] + ['en-US']:
                t0 = time.perf_counter(); ok = switch(app, tag); took = time.perf_counter() - t0
                s.check('%s: changed while %d documents are open' % (tag, len(frames)), ok and app.responsive() and not app.dialogs(), '%.1f s with the Settings window' % took)
                bad, n = menu_problems(app, english, tag); s.check('%s: every text of the menu is translated (%d)' % (tag, n), not bad and n > 480, bad[:5])
                s.check('%s: the same windows, text, selection, scroll position and undo' % tag, set(app.frames()) == frames and state(app, ed) == before, state(app, ed)[1:])
            s.check('the shell of the terminal still runs', children(app.p.pid) == shells, shells)
            app.sci(vt.SCI_UNDO, ed=ed); s.check('undo after nine changes of the language', app.get_text(ed).endswith(b'line 499\n'), app.get_text(ed)[-30:])
            # Cancel keeps the language; the settings file has the last one that was applied
            switch(app, 'fr-FR'); st = Settings(app); st.language('ko-KR'); st.close(False)
            s.check('Cancel keeps the language', not menu_problems(app, english, 'fr-FR')[0])
        finally: code = app.close()
        s.check('closes normally', code == 0, code)
        saved = open(iso.settings_path(), encoding='utf-8').read(); s.check('the language is in the settings file', '"DisplayLanguage"' in saved and 'fr-FR' in saved)
        iso.reset_session(); app = vt.App([long_text])
        try:
            wait(lambda: app.editor(), 20); top = [t for p, i, t in bar(app) if len(p) == 1 and t]
            s.check('French after a restart', L['fr-FR']['menu.main.popup_file'] in top, top)
        finally: app.close()
        iso.reset_session(); iso.set_settings(DisplayLanguage='..\\..\\x'); app = vt.App([long_text])
        try:
            wait(lambda: app.editor(), 20); s.check('a language that does not exist in the settings file: English', '&File' in [t for p, i, t in bar(app)] and app.responsive())
        finally: app.close()
        logs = ''.join(open(os.path.join(d, f), encoding='utf-8', errors='replace').read() for d, ds, fs in os.walk(os.path.join(iso.work, 'logs')) for f in fs)
        s.check('no key is missing in any language (log)', 'Translation ' not in logs, re.findall(r'Translation [^\n]*', logs)[:5])


def broken_files(s):
    """a copy of the program whose language files are missing or damaged"""
    work = tempfile.mkdtemp(prefix='vt-lang-')
    try:
        copy = os.path.join(work, 'app'); shutil.copytree(os.path.dirname(vt.EXE), copy, ignore=shutil.ignore_patterns('AppData', '*.pdb', '*.ilk', '*.log', '*.zip'))
        exe, folder = os.path.join(copy, 'VinaText.exe'), os.path.join(copy, 'Packages', 'localization'); ru = os.path.join(folder, 'ru-RU.json'); good = open(ru, 'rb').read()
        data_there = os.path.join(copy, os.path.relpath(vt.AD, os.path.dirname(vt.EXE)))    # a portable VinaText keeps its settings next to the program
        def portable(iso): shutil.rmtree(data_there, ignore_errors=True); shutil.copytree(vt.AD, data_there, ignore=shutil.ignore_patterns('backup'))
        half = good.replace(b'"menu.main.popup_file": ', b'"menu.main.popup_filx": ')
        with vt.Isolation(settings={'DisplayLanguage': 'ru-RU'}) as iso:
            f = iso.file('a.txt', 'a\n')
            for name, data, russian in (('the good file', good, True), ('a file that is missing', None, False), ('an empty file', b'', False), ('half a file', good[:len(good) // 2], False), ('a file that is not JSON', b'<html>', False), ('a key that is missing', half, None)):
                if data is None: os.remove(ru)
                else: open(ru, 'wb').write(data)
                portable(iso); app = vt.App([f], exe=exe, answer_startup=1)
                try:
                    ok = bool(wait(lambda: app.editor(), 25)); texts = [t for p, i, t in bar(app) if len(p) == 1] if ok else []; first = next((t for t in texts if t), '')
                    want = L['ru-RU']['menu.main.popup_view'] if russian is not False else '&View'
                    s.check('%s: VinaText starts' % name, ok and want in texts and (russian is None or ('&File' in texts) == (not russian)) and (russian is not None or '&File' in texts), texts[:4])
                finally: code = app.close()
                s.check('%s: closes normally' % name, code == 0, code)
            shutil.rmtree(folder); portable(iso); app = vt.App([f], exe=exe, answer_startup=1)
            try: s.check('no language files at all: English', bool(wait(lambda: app.editor(), 25)) and '&File' in [t for p, i, t in bar(app)])
            finally: app.close()
    finally: shutil.rmtree(work, ignore_errors=True)


def stress(s, count):
    with vt.Isolation() as iso:
        files = gallery.make_files(iso); app = vt.App([files['text']])
        try:
            wait(lambda: app.editor(), 20)
            for i, k in enumerate(k for k in files if k != 'text'): app.open_files([files[k]]); app.wait_tabs(i + 2)
            time.sleep(2); st = Settings(app); times = []
            def change(i):
                st.language(ui.TAGS[i % 9]); t = time.perf_counter(); ok = st.apply(); times.append(time.perf_counter() - t); return ok
            for i in range(1, 19): change(i)
            m0 = app.metrics(); times.clear(); ok = all([change(i) for i in range(1, count + 1)]); m1 = app.metrics()
            s.check('%d changes of the language' % count, ok and app.responsive())
            times.sort(); s.metric('one change, 8 documents and the Settings window open: median', round(1000 * times[len(times) // 2]), 'ms'); s.metric('one change: slowest of %d' % count, round(1000 * times[-1]), 'ms')
            for n, lim in LIMITS.items():
                s.metric('%s before' % n, m0[n]); s.metric('%s after' % n, m1[n]); s.check('%s: growth over %d changes <= %s' % (n, count, lim), m1[n] - m0[n] <= lim, '%s -> %s' % (m0[n], m1[n]))
            st.close(False)
        finally: code = app.close()
        s.check('closes normally after many changes', code == 0, code)
        # the cost of a language at the start, after one warm start each
        for tag in ('en-US', 'ru-RU'):
            iso.set_settings(DisplayLanguage=tag); t = []
            for i in range(6): iso.reset_session(); a = vt.App([files['text']]); t.append(a.t_window); wait(lambda: a.editor(), 10); a.close()
            s.metric('start to the main window, %s: median of 5' % tag, round(1000 * sorted(t[1:])[2]), 'ms')


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    s = vt.Suite('localization', 'Localization testing')
    documents(s); broken_files(s); stress(s, int(sys.argv[sys.argv.index('--switches') + 1]) if '--switches' in sys.argv else 270)
    sys.exit(s.finish())
