"""tools_menu_test.py: every command of the Tools menu (Release build, isolated, see vt.py).

Hash and Generate: the values are compared with Python's own (text that is not English, several selections, a NUL byte) and
the Output panel opens with the result. Run: real batch files in a folder with difficult characters. Extensions: a program
that writes down the arguments and the folder it was started with.
"Run Active File as Administrator" is not run: Windows would ask the person at the PC. Console windows opened here are
ended by their command line, which holds the folder of this run.
"""
import ctypes as C
import hashlib
import json
import os
import re
import subprocess
import sys
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import vt  # noqa: E402
from vt import H, R, kids, post, send, u, wait  # noqa: E402

TDM_CLICK_BUTTON, IDOK, IDCANCEL, IDYES, IDNO = 0x466, 1, 2, 6, 7
SETSEL, ADDSEL, SETMULTI = 2160, 2573, 2563
DUMP = '''import json, os, sys
open(sys.argv[1] + '.tmp', 'w', encoding='utf-8').write(json.dumps({'args': sys.argv[2:], 'cwd': os.getcwd()}))
os.replace(sys.argv[1] + '.tmp', sys.argv[1])
'''


def read(p):
    try: return open(p, encoding='utf-8', errors='replace').read()
    except OSError: return ''


def end_consoles(folder):
    """ends the cmd.exe windows whose command line holds the folder of this test"""
    key = os.path.basename(os.path.dirname(folder))
    subprocess.run(['powershell', '-NoProfile', '-Command',
                    "Get-CimInstance Win32_Process -Filter \"Name='cmd.exe'\" | Where-Object { $_.CommandLine -like '*%s*' } | ForEach-Object { Stop-Process -Id $_.ProcessId -Force }" % key],
                   capture_output=True)


def main():
    s = vt.Suite('tools_menu', 'functional')
    with vt.Isolation() as iso:
        d = iso.fixtures
        log = os.path.join(iso.work, 'logs', 'vinatext.log')
        out = lambda n: os.path.join(d, n)
        doc = iso.file('notes.txt', 'x\n')
        dump = iso.file('dump.py', DUMP)
        tricky = 'my & (tools)/'
        ps1 = iso.file('script one.ps1', 'Set-Content -LiteralPath "$PSScriptRoot\\ps1.txt" -Value $args[0]\n')
        run = '"%s" "%s" "%s" ' % (sys.executable, dump, '%s')
        ext = [('path', run % out('e0.json') + '$(VAR_FILE_PATH) $(VAR_FILE_NAME) $(VAR_FILE_EXT) $(VAR_FILE_DIR) $(VAR_EDIT_LINE_NUMBER)', {}),
               ('selected', run % out('e1.json') + '$(VAR_EDIT_SELECTED_TEXT) "--x=$(VAR_EDIT_SELECTED_TEXT)" last', {}),
               ('console', run % out('e2.json') + '$(VAR_EDIT_SELECTED_TEXT) last', {'keepConsole': True}),
               ('all text', run % out('e3.json') + '$(VAR_EDIT_ALL_TEXT)', {}),
               ('script', '"%s" "from VinaText"' % ps1, {}),
               ('python script', '"%s" "%s" one' % (dump, out('e5.json')), {}),
               ('folder', run % out('e6.json') + 'x', {'startIn': '$(VAR_FILE_DIR)'}),
               ('not there', 'no-such-program-vt.exe $(VAR_EDIT_ALL_TEXT)', {}),
               ('save', run % out('e8.json') + 'x', {'saveFirst': True}),
               ('batch file', '"%s" $(VAR_EDIT_SELECTED_TEXT)' % iso.file('ext.bat', '@echo off\r\necho ran>"%~dp0batch.txt"\r\n', newline=''), {})]
        store = os.path.join(vt.AD, 'user-extensions.json')
        json.dump({'version': 1, 'extensions': [dict(name=n, command=c, **o) for n, c, o in ext]}, open(store, 'w', encoding='utf-8'))
        app = vt.App([doc])
        wait(lambda: app.editor(), 10)

        def lines(tag): return re.findall(re.escape(tag) + r'[: ]+(.*?)(?: \{tid \d+\})?$', read(log), re.M)
        def result(cmd, tag):
            n = len(lines(tag)); app.post_cmd(R[cmd])
            return lines(tag)[-1].strip() if wait(lambda: len(lines(tag)) > n, 6) else None
        def dialog(t=8):
            r = wait(app.dialogs, t); return r[0] if r else None
        def answer(button):
            h = dialog()
            if not h: return False
            post(h, TDM_CLICK_BUTTON, button); return bool(wait(lambda: not u.IsWindow(H(h)), 8))
        def output_visible(): return any(vt.visible(h) for h in kids(app.main) if vt.txt(h) == 'Output')
        def got(n, t=12):
            p = out(n); wait(lambda: os.path.exists(p), t)
            return json.loads(read(p)) if os.path.exists(p) else None
        def type_all(data): app.set_text(data); app.sci(SETSEL, 0, len(data)); time.sleep(.1)

        try:
            # ---- Hash and Generate
            if output_visible(): print('note: the Output panel is open already')
            for name, data in (('English text', b'hello world'), ('Vietnamese, symbols', 'Xin chào Việt Nam ☃ é'.encode()), ('two lines', b'a\r\nb'), ('a NUL byte', b'ab\0cd')):
                type_all(data if b'\0' not in data else b'')
                if b'\0' in data:
                    app.append_text(data); app.sci(SETSEL, 0, len(data))
                for cmd, tag, want in (('MD5', 'MD5', hashlib.md5(data).hexdigest()), ('SHA1', 'SHA-1', hashlib.sha1(data).hexdigest()),
                                       ('SHA256', 'SHA-256', hashlib.sha256(data).hexdigest()), ('CRC', 'CRC32', '%08x' % zlib.crc32(data))):
                    r = result('ID_TOOL_CREATE_' + cmd, tag)
                    s.check('%s of %s' % (tag, name), r == want, (r, want))
            s.check('the Output panel opens with the result', wait(output_visible, 5))
            app.sci(SETMULTI, 1); app.set_text(b'one two'); app.sci(SETSEL, 0, 3); app.sci(ADDSEL, 7, 4)
            r = result('ID_TOOL_CREATE_MD5', 'MD5')
            if r is None: answer(IDOK)
            s.check('MD5 of two selections', r == hashlib.md5(b'onetwo').hexdigest(), r)
            app.sci(SETSEL, 0, 0)
            for cmd in ('MD5', 'SHA1', 'SHA256', 'CRC'):
                app.post_cmd(R['ID_TOOL_CREATE_' + cmd]); s.check('%s without a selection: a message' % cmd, answer(IDOK))
            before = app.get_text()
            g = [result('ID_TOOL_CREATE_GUID', 'GUID') for _ in range(2)]
            s.check('GUID: valid, another one each time', g[0] != g[1] and all(re.fullmatch(r'[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}', x or '') for x in g), g)
            t = result('ID_TOOL_CREATE_TIMEDATE', 'ate and time')
            s.check('Date and Time: the time of now', bool(t) and time.strftime('%H:%M') in t or bool(t) and time.strftime('%Y') in t, t)
            s.check('Date and Time does not say "Inserted" (nothing is inserted)', 'Inserted date and time' not in read(log) and app.get_text() == before)

            # ---- Run Active File
            bat = iso.file(tricky + 'run me.bat', '@echo off\r\ncd>"%~dp0where.txt"\r\n', newline='')
            app.set_text(b'x\n'); app.cmd(0xE103, .3)
            app.open_files([bat]); wait(lambda: app.activate('run me.bat'), 10)
            where = out(tricky + 'where.txt')
            app.post_cmd(R['ID_RUN_ACTIVE_FILE'])
            s.check('Run Active File: a path with a space, & and ( )', wait(lambda: os.path.exists(where), 10))
            time.sleep(.3); w = read(where).strip()
            s.check('Run Active File: starts in the folder of the file', w.lower() == os.path.dirname(os.path.abspath(bat)).lower(), w)
            end_consoles(d)
            app.set_text(b'@echo off\r\necho new>"%~dp0new.txt"\r\n'); new = out(tricky + 'new.txt')
            app.post_cmd(R['ID_RUN_ACTIVE_FILE'])
            asked = answer(IDCANCEL); time.sleep(1)
            s.check('Run Active File, unsaved changes: asks; Cancel runs nothing', asked and not os.path.exists(new) and 'new' not in read(bat))
            end_consoles(d)
            app.post_cmd(R['ID_RUN_ACTIVE_FILE'])
            asked = answer(IDYES)
            s.check('Run Active File, unsaved changes: Save and Run runs the new text', asked and wait(lambda: os.path.exists(new), 10) and 'new' in read(bat))
            end_consoles(d)

            # ---- Run Selected Text
            app.activate('notes.txt')
            type_all(b'echo 1>one.txt\r\n\r\necho 2>two.txt\r\n')
            app.post_cmd(R['ID_RUN_SELECTED_TEXT'])
            s.check('Run Selected Text: every line is a command, in the folder of the file', wait(lambda: os.path.exists(out('one.txt')) and os.path.exists(out('two.txt')), 8), os.listdir(d))
            type_all(('echo ok>"%s"' % out('three.txt')).encode())
            app.post_cmd(R['ID_RUN_SELECTED_TEXT'])
            s.check('Run Selected Text: a command of the console (echo)', wait(lambda: os.path.exists(out('three.txt')), 8))
            type_all(('"%s" "%s" "%s" a' % (sys.executable, dump, out('r.json'))).encode())
            app.post_cmd(R['ID_RUN_SELECTED_TEXT']); r = got('r.json')
            s.check('Run Selected Text: a program with quoted arguments', bool(r) and r['args'] == ['a'], r)
            s.check('no commands of the user in the log', 'three.txt' not in read(log))
            end_consoles(d)

            # ---- Extensions
            E = lambda i: R['USER_EXTENSION_ID_%d' % (i + 1)]
            sel = 'say "hi" & echo $(VAR_FILE_NAME) \\'
            type_all(sel.encode()); app.cmd(0xE103, .3)
            app.post_cmd(E(0)); r = got('e0.json')
            s.check('extension: file variables', bool(r) and r['args'] == [doc, 'notes.txt', 'txt', d, '1'], r)
            app.post_cmd(E(1)); r = got('e1.json')
            s.check('extension: selected text with quotes, a backslash at its end and a variable name in it', bool(r) and r['args'] == [sel, '--x=' + sel, 'last'], r)
            app.post_cmd(E(2)); r = got('e2.json')
            s.check('extension in a console: the same argument, nothing of it is run', bool(r) and r['args'] == [sel, 'last'], r)
            end_consoles(d)
            type_all(('a" & echo bad>"%s" & rem "' % out('bad.txt')).encode()); app.post_cmd(E(9))
            ran = wait(lambda: os.path.exists(out('batch.txt')), 8); time.sleep(.5)
            s.check('extension: a batch file; commands in the selected text are not run', ran and not os.path.exists(out('bad.txt')))
            app.post_cmd(E(4)); s.check('extension: a PowerShell script', wait(lambda: 'from VinaText' in read(out('ps1.txt')), 15))
            if app.dialogs(): answer(IDOK)
            app.post_cmd(E(5)); r = got('e5.json', 6)
            if app.dialogs(): answer(IDOK)
            s.check('extension: a Python script as the program', bool(r) and r['args'] == ['one'], r)
            app.post_cmd(E(6)); r = got('e6.json')
            s.check('extension: Start in with a variable', bool(r) and r['cwd'].lower() == d.lower(), r)
            type_all(b'SECRET ' * 8000)
            for i, what in ((3, 'all text too long for a command'), (7, 'a program that does not exist')):
                app.post_cmd(E(i)); h = dialog()
                if not h: print('log:', read(log)[-900:])
                s.check('extension: %s: a message of a normal size' % what, bool(h) and (lambda q: q[3] - q[1])(rect(h)) < 700, rect(h) if h else None)
                if h: answer(IDOK)
            s.check('the text of the document is not in the log', 'SECRET' not in read(log))
            app.set_text(b'saved by the extension\n'); app.post_cmd(E(8)); r = got('e8.json')
            s.check('extension: saves first', bool(r) and 'saved by the extension' in read(doc), read(doc)[:40])
            app.cmd(0xE100, 1)
            type_all(b'unsaved words'); os.remove(out('e1.json')); app.post_cmd(E(1)); r = got('e1.json', 6)
            if r is None and app.dialogs(): answer(IDOK)
            s.check('extension: selected text of a document that was never saved', bool(r) and r['args'][0] == 'unsaved words', r)
            app.post_cmd(E(0)); s.check('extension: a file variable without a file: a message', answer(IDOK))
            app.set_text(b'')

            # ---- Manage Extensions
            def manage():
                app.post_cmd(R['ID_EXTENSION_CONFIGURATION']); return dialog()
            def item(h, i): return u.GetDlgItem(H(h), R[i])
            h = manage()
            s.check('Manage Extensions lists the extensions', bool(h) and send(item(h, 'IDC_EXT_LIST'), 0x1004) == len(ext))
            post(h, 0x111, R['IDC_EXT_REMOVE']); time.sleep(.5); post(h, 0x111, IDCANCEL); wait(lambda: not app.dialogs(), 8)
            s.check('Cancel keeps them', len(json.loads(read(store))['extensions']) == len(ext))
            h = manage(); post(h, 0x111, R['IDC_EXT_DOWN']); time.sleep(.5); post(h, 0x111, IDOK); wait(lambda: not app.dialogs(), 8)
            s.check('Move Down and Save', [x['name'] for x in json.loads(read(store))['extensions']][:2] == ['selected', 'path'])
        finally:
            end_consoles(d)
            for h in app.dialogs(): print('open dialog:', vt.txt(h)); post(h, TDM_CLICK_BUTTON, IDCANCEL); post(h, 0x111, IDCANCEL)
            s.check('VinaText closes', app.close() == 0)

        # a damaged file is not lost when new extensions are saved
        iso.reset_session()
        open(store, 'w', encoding='utf-8').write('{ "extensions": [ {"name": "mine", "command": "mine.exe" ')
        app = vt.App([doc])
        try:
            app.post_cmd(R['ID_EXTENSION_CONFIGURATION'])
            h = wait(app.dialogs, 10)[0]
            post(h, 0x111, IDOK); wait(lambda: not app.dialogs(), 8)
            rest = [n for n in os.listdir(vt.AD) if n.startswith('user-extensions') and 'mine.exe' in read(os.path.join(vt.AD, n))]
            s.check('a damaged extensions file is kept as a copy', bool(rest), os.listdir(vt.AD))
        finally:
            s.check('VinaText closes again', app.close() == 0)
    return s.finish()


def rect(h):
    r = (C.c_long * 4)(); u.GetWindowRect(H(h), r); return tuple(r)


if __name__ == '__main__':
    sys.exit(main())
