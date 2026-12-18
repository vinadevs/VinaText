"""monkey_test.py: random clicks, keys, commands, undo and tab closing in Prompt Studio; VinaText has to keep responding.

It found the freeze of "add a section, undo". Window messages to VinaText's own windows only (no simulated input). Every
run is given by its seed. When VinaText stops responding, the last steps are printed and a memory dump is written to
%TEMP%\\vinatext-release-tests (test data only).
usage: python tests/promptstudio/monkey_test.py [seconds for each seed] [seed ...]      (default 60, seeds 1 to 4)
"""
import ctypes as C
import msvcrt
import os
import random
import sys
import time

ARGS = sys.argv[1:]
sys.argv = sys.argv[:1]
from app_test import (H, ID_EDIT_REDO, ID_EDIT_UNDO, ID_FILE_CLOSE, IDCANCEL, IDNO, Q, QL, R, TDM_CLICK_BUTTON, W, WM_COMMAND, Tab, cls, k, kids,
                      post, send, txt, u, vt, wait)

COMMANDS = ['ADD_SECTION', 'DUPLICATE', 'REMOVE', 'RENAME', 'TOGGLE', 'MOVE_UP', 'MOVE_DOWN', 'NEXT_ISSUE', 'REFRESH', 'TOGGLE_PREVIEW', 'FORMAT_JSON',
            'FORMAT_MARKDOWN', 'FORMAT_TEXT', 'ADD_TEXT', 'EXPORT', 'SAVE_TEMPLATE', 'INSERT_VARIABLE']
KEYS = [9, 9, 13, 27, 38, 40, 37, 39, 36, 35, 33, 34, 46, 8, 113, 65, 32, 119]


class ThreadInfo(C.Structure):
    _fields_ = [('cb', W.DWORD), ('flags', W.DWORD), ('active', H), ('focus', H), ('capture', H), ('menu', H), ('move', H), ('caret', H), ('rc', W.RECT)]


def focus(app):
    i = ThreadInfo(); i.cb = C.sizeof(i)
    u.GetGUIThreadInfo(u.GetWindowThreadProcessId(H(app.main), None), C.byref(i))
    return i.focus


def dump(app, seed):
    os.makedirs(vt.ARTIFACTS, exist_ok=True)
    path = os.path.join(vt.ARTIFACTS, 'prompt-freeze-%d.dmp' % seed)
    with open(path, 'wb') as f:
        C.windll.dbghelp.MiniDumpWriteDump(H(k.OpenProcess(0x1F0FFF, False, app.p.pid)), app.p.pid, H(msvcrt.get_osfhandle(f.fileno())), 0x1024, None, None, None)
    return path


def run(s, iso, seconds, seed):
    rnd, log = random.Random(seed), []
    iso.reset_session()
    app = vt.App([iso.file('notes.txt', 'alpha beta\n' * 30)])
    context = iso.file('context.py', 'x = 1\n' * 200)
    app.post_cmd(R['ID_PROMPT_LIBRARY'])
    d = wait(app.dialogs, 10)[0]
    wait(lambda: (send(d, QL, 1) or 0) > 4, 10)
    send(d, QL, 3, rnd.randrange(4, 28)); send(d, QL, 4, 0)
    post(d, WM_COMMAND, 1); time.sleep(1)
    end, n, problem = time.time() + seconds, 0, None
    while time.time() < end and not problem:
        n += 1
        tab = Tab(app, 2)
        if not tab.view: app.post_cmd(R['ID_PROMPT_NEW']); time.sleep(.4); tab = Tab(app, 5)
        if not tab.view: problem = 'no prompt tab'; break
        a = rnd.randrange(12)
        if a < 4:
            c = rnd.choice([h for h in kids(tab.view) if vt.visible(h)])
            r = W.RECT(); u.GetClientRect(H(c), C.byref(r))
            x, y = rnd.randrange(max(1, r.right)), rnd.randrange(max(1, r.bottom))
            log.append(('click', cls(c)[:20], u.GetDlgCtrlID(H(c)), x, y))
            post(c, 0x201, 1, y << 16 | x)
            if a == 0:
                for i in range(4): post(c, 0x200, 1, (y + i * 12) << 16 | x)
            post(c, 0x202, 0, y << 16 | x)
        elif a < 8:
            h, key = focus(app), rnd.choice(KEYS)
            log.append(('key', key, cls(h)[:20] if h else None))
            if h and (h == tab.view or u.IsChild(H(tab.view), H(h))): post(h, 0x100, key, 1); post(h, 0x101, key, 1)
        elif a == 8: c = rnd.choice(COMMANDS); log.append(c); send(tab.view, Q, 9, R['ID_PROMPT_' + c], 10000)
        elif a == 9: c = rnd.choice([ID_EDIT_UNDO, ID_EDIT_REDO]); log.append('undo' if c == ID_EDIT_UNDO else 'redo'); app.post_cmd(c)
        elif a == 10 and rnd.random() < .2: log.append('context file'); tab.add_file(context)
        elif a == 11 and rnd.random() < .3: log.append('close'); app.post_cmd(ID_FILE_CLOSE)
        time.sleep(rnd.choice([0, .01, .05]))
        if n % 7 == 0: post(app.main, 0x1F)                          # WM_CANCELMODE: closes a menu
        if not app.responsive(5000): problem = 'no answer for 5 s' if app.alive() else 'ended, exit code %s' % app.p.poll(); break
        for d in app.dialogs():
            b = IDNO if txt(d) == 'Save Changes' else IDCANCEL
            log.append(('answer', txt(d), b))
            time.sleep(.25); post(d, TDM_CLICK_BUTTON, b); post(d, WM_COMMAND, b); time.sleep(.15)
    if problem and app.alive(): problem += ', ' + dump(app, seed)
    s.check('seed %d: VinaText answers after %d random steps' % (seed, n), not problem, (problem, log[-15:]) if problem else '')
    if not problem:
        post(app.main, 0x1F)
        quiet = time.time()                                          # a dialog of the last steps can still open (a file dialog
        while time.time() - quiet < 3:                               # is slow, and does not know the No that close() answers)
            for d in app.dialogs():
                b = IDNO if txt(d) == 'Save Changes' else IDCANCEL
                post(d, TDM_CLICK_BUTTON, b); post(d, WM_COMMAND, b); quiet = time.time()
            time.sleep(.2)
        s.check('seed %d: closes normally' % seed, app.close() == 0, app.exit_code)


def main():
    s = vt.Suite('prompt_monkey', 'prompt')
    seconds, seeds = int(ARGS[0]) if ARGS else 60, [int(a) for a in ARGS[1:]] or [1, 2, 3, 4]
    with vt.Isolation(settings=dict(ThemeMode=0)) as iso:
        for seed in seeds: run(s, iso, seconds, seed)
        s.check('no crash report', not iso.crash_reports(), iso.crash_reports())
    s.finish()


if __name__ == '__main__':
    main()
