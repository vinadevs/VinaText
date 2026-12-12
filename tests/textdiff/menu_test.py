"""menu_test.py: the Terminal menu of the menu bar and the Compare submenu of the tab context menu (Debug build).

Reads the menu bar of the test instance (GetMenu) and the tab context menu through test step 21 (built for the active
tab without being shown). Window messages go to the test instance only.
"""
import os, re, sys, time, tempfile, shutil
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'markdown'))
import app_test as T
from app_test import u, H, C, txt, send, check, results

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
CID = {m.group(1): int(m.group(2)) for m in re.finditer(r'#define\s+ID_COMPARE_(\w+)\s+(\d+)', open(os.path.join(ROOT, 'src', 'Resource.h'), encoding='utf-8', errors='replace').read())}
OUT = os.path.join(tempfile.gettempdir(), 'VinaText.Test.TabMenu.txt')
WM_COMMAND, WM_MDIACTIVATE, WM_MDIGETACTIVE = 0x111, 0x222, 0x229


def menu_items(h):
    out = []
    for i in range(u.GetMenuItemCount(H(h))):
        b = C.create_unicode_buffer(200); u.GetMenuStringW(H(h), i, b, 200, 0x400)
        out.append((b.value, u.GetSubMenu(H(h), i)))
    return out


def tab_menu(app, frame):
    send(app.mdi(), WM_MDIACTIVATE, frame); time.sleep(.4)
    send(app.main, T.THEME, 21)
    items = [l.split('\t', 1) for l in open(OUT, encoding='utf-8').read().splitlines()]
    os.remove(OUT)
    return [(int(i), t) for i, t in items]


def main():
    d = tempfile.mkdtemp(prefix='vt-menu-')
    a, b = os.path.join(d, 'a.txt'), os.path.join(d, 'b&c.txt')
    open(a, 'w').write('one\ntwo\n'); open(b, 'w').write('one\nthree\n')
    app = T.App([a, b])
    try:
        # ---- menu bar
        bar = menu_items(u.GetMenu(H(app.main)))
        names = [n.replace('&', '') for n, s in bar]
        check('Terminal is a top-level menu, before Tools', 'Terminal' in names and names.index('Terminal') == names.index('Tools') - 1, str(names))
        term = dict((n.replace('&', ''), s) for n, s in bar).get('Terminal')
        items = [n.split('\t')[0].replace('&', '') for n, s in menu_items(term)] if term else []
        check('Terminal menu has the terminal commands', 'New PowerShell Tab' in items and 'Open WSL Window' in items and len(items) == 7 and not any(i.startswith('Command Prompt with') for i in items), str(items))
        tools = dict((n.replace('&', ''), s) for n, s in bar).get('Tools')
        titems = [n.replace('&', '') for n, s in menu_items(tools)] if tools else []
        check('Tools no longer has Terminal', 'Terminal' not in titems and 'Run' in titems, str(titems))
        mn = [n for n, s in bar]
        keys = [n[n.index('&') + 1].lower() for n in mn if '&' in n]
        check('menu bar mnemonics unique', len(keys) == len(set(keys)), str(mn))
        # ---- Compare menu: grouped, every command still there
        cmp_menu = dict((n.replace('&', ''), s) for n, s in bar).get('Compare')
        ctop = menu_items(cmp_menu) if cmp_menu else []
        cnames = [n for n, s in ctop if n]
        check('Compare menu is short', 0 < len(cnames) <= 12, '%d entries: %s' % (len(cnames), cnames))
        ck = [n[n.index('&') + 1].lower() for n in cnames if '&' in n]
        check('Compare menu mnemonics unique', len(ck) == len(set(ck)) and len(ck) == len(cnames), str(cnames))
        ids = set()
        def collect(h):
            for i in range(u.GetMenuItemCount(H(h))):
                sub = u.GetSubMenu(H(h), i)
                if sub: collect(sub)
                else: ids.add(u.GetMenuItemID(H(h), i))
        if cmp_menu: collect(cmp_menu)
        want = {v for k, v in CID.items() if k not in ('COPY', 'COPY_LINE', 'FIND_NEXT', 'FIND_PREVIOUS', 'CANCEL', 'SELECT_ALL', 'OPTIONS', 'OPEN_ORIGINAL', 'OPEN_MODIFIED')}   # those: the viewer's own menus
        check('every Compare command is in the menu', want <= ids, str(sorted(k for k, v in CID.items() if v in want - ids)))
        for n, s in ctop:
            if s:
                sn = [x for x, y in menu_items(s) if x]
                sk = [x[x.index('&') + 1].lower() for x in sn if '&' in x]
                check('Compare > %s: mnemonics unique' % n.replace('&', ''), len(sk) == len(set(sk)), str(sn))
        # ---- tab menu
        fr = {txt(f): f for f in app.frames() if txt(f)}
        m = tab_menu(app, fr['a.txt'])
        top = [t for i, t in m if ' > ' not in t]
        sub = [t.split(' > ', 1)[1] for i, t in m if t.startswith('Co&mpare > ')]
        check('tab menu: one Compare group', 'Co&mpare' in top and not any('ompare' in t for t in top if t != 'Co&mpare'), str(top))
        check('Compare group items', [s.replace('&', '') for s in sub if s] == ['With Saved Version', 'With File...', 'Select for Compare'], str(sub))
        tk = [t[t.index('&') + 1].lower() for t in top if '&' in t and not t.startswith('Open Mar')]
        check('tab menu mnemonics unique', len(tk) == len(set(tk)), str(top))
        send(app.main, WM_COMMAND, CID['SELECT_FOR_COMPARE'])   # a.txt
        m = tab_menu(app, fr['b&c.txt'])
        sub = [t.split(' > ', 1)[1] for i, t in m if t.startswith('Co&mpare > ')]
        check('With Selected shows the selected name', 'With Selecte&d (a.txt)' in sub, str(sub))
        send(app.main, WM_COMMAND, CID['SELECT_FOR_COMPARE'])   # b&c.txt
        m = tab_menu(app, fr['a.txt'])
        sub = [t.split(' > ', 1)[1] for i, t in m if t.startswith('Co&mpare > ')]
        check('a name with & is shown, not taken as a mnemonic', 'With Selecte&d (b&&c.txt)' in sub, str(sub))
        send(app.main, WM_COMMAND, CID['WITH_SELECTED']); time.sleep(1.5)
        act = send(app.mdi(), WM_MDIGETACTIVE)
        check('the command from the group opens the comparison', '↔' in txt(act), txt(act))
        m = tab_menu(app, act)
        check('no Compare group on a comparison tab', not any('ompare' in t for i, t in m), str([t for i, t in m]))
    finally:
        app.close(); shutil.rmtree(d, ignore_errors=True)
    failed = [r for r in results if not r[1]]
    print('\n%d passed, %d failed' % (len(results) - len(failed), len(failed)))
    sys.exit(1 if failed else 0)


if __name__ == '__main__':
    main()
