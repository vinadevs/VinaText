"""Menu audit: parses the menus/accelerators of src/VinaText.rc and the MFC message maps.

usage: python tools/menus/audit_menus.py [--rc FILE] [--json OUT] [--check]
--check exits 1 on: menu commands without a handler, duplicate mnemonics, bad separators,
        duplicate entries in one menu, menu shortcuts that differ from the accelerator table.
"""
import collections
import glob
import io
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = os.path.join(ROOT, 'src')
# commands MFC handles without an entry in our message maps
FRAMEWORK = {'ID_APP_EXIT', 'ID_FILE_SEND_MAIL', 'ID_WINDOW_NEW', 'ID_VIEW_STATUS_BAR', 'ID_EDIT_UNDO', 'ID_EDIT_REDO'}
# filled at run time (EncodingCatalog::FillCharacterSetMenu)
PLACEHOLDERS = {'ID_ENCODING_RELOAD_CHARSET', 'ID_ENCODING_CONVERT_CHARSET'}
VK = {'VK_TAB': 'Tab', 'VK_NUMPAD1': 'Numpad1', 'VK_NUMPAD2': 'Numpad2'}


def read(path):
    data = open(path, 'rb').read()
    for enc in ('utf-8-sig', 'cp1252'):
        try:
            return data.decode(enc)
        except UnicodeDecodeError:
            pass


def parse_rc(path):
    menus, accel, name, stack, mode, pending = collections.OrderedDict(), [], None, [], None, None
    for line in read(path).splitlines():
        s = line.strip()
        m = re.match(r'(\w+)\s+(MENU|ACCELERATORS)\b', s)
        if m:
            name, mode, pending = m.group(1), m.group(2), []
            if mode == 'MENU':
                menus[name] = pending
            stack = []
            continue
        if not mode:
            continue
        if s == 'BEGIN':
            stack.append(pending)
        elif s == 'END':
            stack.pop()
            if not stack:
                mode = None
        elif mode == 'ACCELERATORS':
            p = [x.strip() for x in s.split(',')]
            if len(p) > 1:
                key = p[0].strip('"')
                key = VK.get(key, key.replace('VK_', ''))
                mods = [x.capitalize() for x in ('CONTROL', 'SHIFT', 'ALT') if x in [f.strip() for f in p[2:]]]
                accel.append(('+'.join(['Ctrl' if x == 'Control' else x for x in mods] + [key]), p[1]))
        elif s.startswith('MENUITEM SEPARATOR'):
            stack[-1].append({'sep': True})
        else:
            m = re.match(r'(POPUP|MENUITEM)\s+"((?:[^"]|"")*)"(?:,\s*(\w+))?', s)
            if m:
                text, _, key = m.group(2).partition('\\t')
                item = {'text': text, 'key': key}
                if m.group(1) == 'POPUP':
                    item['items'] = pending = []
                else:
                    item['id'] = m.group(3)
                stack[-1].append(item)
    return menus, accel


def walk(items, path=()):
    for it in items:
        if it.get('sep'):
            continue
        if 'items' in it:
            yield from walk(it['items'], path + (it['text'],))
        else:
            yield path, it


def handlers():
    h, u, ranges = collections.defaultdict(list), collections.defaultdict(list), []
    for f in glob.glob(os.path.join(SRC, '*.cpp')) + glob.glob(os.path.join(SRC, 'PromptStudio', 'UI', '*.cpp')):
        b = os.path.basename(f)
        for n, line in enumerate(read(f).splitlines(), 1):
            if line.strip().startswith('//'):
                continue
            m = re.search(r'\bON_(COMMAND|COMMAND_EX|UPDATE_COMMAND_UI)\s*\(\s*(\w+)\s*,\s*&?([\w:]+)', line)
            if m:
                (u if 'UPDATE' in m.group(1) else h)[m.group(2)].append('%s:%d %s' % (b, n, m.group(3)))
            m = re.search(r'\bON_(COMMAND|UPDATE_COMMAND_UI)_RANGE\s*\(\s*(\w+)\s*,\s*(\w+)\s*,\s*&?([\w:]+)', line)
            if m:
                ranges.append((m.group(1), m.group(2), m.group(3), '%s:%d %s' % (b, n, m.group(4))))
    ids = {}
    for m in re.finditer(r'#define\s+(\w+)\s+(\d+|0x[0-9A-Fa-f]+)\b', read(os.path.join(SRC, 'resource.h'))):
        ids[m.group(1)] = int(m.group(2), 0)
    for kind, a, b, where in ranges:
        if a in ids and b in ids:
            for k, v in ids.items():
                if ids[a] <= v <= ids[b] and k.startswith('ID_'):
                    (h if kind == 'COMMAND' else u)[k].append(where)
    return h, u, ids


def normkey(k):
    p = [x.strip() for x in k.split('+') if x.strip()]
    return tuple(sorted(x.lower() for x in p))


def check(menus, accel, h):
    errors = []
    by_id = collections.defaultdict(set)
    for k, i in accel:
        by_id[i].add(normkey(k))

    def level(items, where):
        seen, mn, prev = {}, {}, True
        for i, it in enumerate(items):
            if it.get('sep'):
                if prev or i == len(items) - 1:
                    errors.append('%s: leading/trailing/double separator' % where)
                prev = True
                continue
            prev = False
            m = re.search(r'&([^&])', it['text'].replace('&&', ''))
            if m:
                c = m.group(1).lower()
                if c in mn:
                    errors.append('%s: mnemonic %r used by "%s" and "%s"' % (where, c, mn[c], it['text']))
                mn[c] = it['text']
            elif where.startswith('IDR_MAINFRAME') and sum(1 for x in items if not x.get('sep')) <= 20:
                errors.append('%s: no mnemonic: %s' % (where, it['text']))
            if 'items' in it:
                level(it['items'], where + ' > ' + it['text'])
            else:
                if it['id'] in seen:
                    errors.append('%s: %s listed twice' % (where, it['id']))
                seen[it['id']] = 1
    for name, items in menus.items():
        level(items, name)
        for path, it in walk(items):
            if it['id'] not in h and it['id'] not in FRAMEWORK | PLACEHOLDERS:
                errors.append('%s: no handler: %s (%s)' % (name, it['id'], it['text']))
            if name == 'IDR_MAINFRAME' and it['id'] in by_id and normkey(it['key']) not in by_id[it['id']]:
                errors.append('%s: %s shows %r, accelerator is %s' % (name, it['id'], it['key'], sorted(by_id[it['id']])))
    keys = collections.defaultdict(list)
    for k, i in accel:
        keys[normkey(k)].append(i)
    for k, v in keys.items():
        if len(set(v)) > 1:
            errors.append('accelerator conflict %s: %s' % ('+'.join(k), v))
    return errors


if __name__ == '__main__':
    sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8')
    rc = sys.argv[sys.argv.index('--rc') + 1] if '--rc' in sys.argv else os.path.join(SRC, 'VinaText.rc')
    menus, accel = parse_rc(rc)
    h, u, ids = handlers()
    if '--json' in sys.argv:
        json.dump({'menus': menus, 'accel': accel, 'handlers': h, 'updates': u}, open(sys.argv[sys.argv.index('--json') + 1], 'w'), indent=1)
    for name, items in menus.items():
        print(name, sum(1 for _ in walk(items)), 'commands')
    if '--check' in sys.argv:
        errors = check(menus, accel, h)
        print('\n'.join(errors) or 'menu check: OK')
        sys.exit(1 if errors else 0)
