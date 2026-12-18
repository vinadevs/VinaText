"""Access keys (the letter after '&'): which texts are seen together, and letters without conflicts. See doc/dev/localization.md."""
import collections, os, re
from locsource import ROOT, MENUS, read, from_rc, Texts, RC_STRING, rc_text

MARK = re.compile(r'&(?!&)(\w)')
CJK = ('zh-CN', 'ja-JP', 'ko-KR')


def letter(text):
    """the access key of a text in upper case, or ''"""
    m = MARK.search(text.replace('&&', '\0')); return m.group(1).upper() if m else ''


def groups(strings):
    """[(name, [keys])]: the items of one open menu, the controls of one dialog"""
    out = []
    for path, prefix in (('src/VinaText.rc', ''), ('src/CrashReporter/VinaTextCrashReporter.rc', 'reporter.')):
        full = os.path.join(ROOT, path); table = from_rc(Texts(), full, prefix); src = read(full)
        keys = {(k, r, i): key for k, r, i, key, text in table}
        for m in re.finditer(r'^(\w+)\s+MENU\b[^\n]*\n', src, re.M):
            begin = re.compile(r'^BEGIN\s*$', re.M).search(src, m.end()); end = re.compile(r'^END\s*$', re.M).search(src, begin.end())
            stack, index, name = [[m.group(1)]], 0, ''
            for s in re.finditer(r'^\s*(?:(POPUP|MENUITEM)\s+(?:SEPARATOR|' + RC_STRING + r'(?:\s*,\s*(\w+))?)|(BEGIN|END)\s*$)', src[begin.end():end.start()], re.M):
                if s.group(4) == 'BEGIN': stack.append([name]); continue
                if s.group(4) == 'END': out.append((stack[-1][0], stack.pop()[1:])); continue
                if s.group(2) is None or not rc_text(s.group(2)): continue
                key = keys.get(('m', m.group(1), index)); index += 1; name = rc_text(s.group(2))
                if key: stack[-1].append(key)
            out.append((stack[-1][0], stack[-1][1:]))
        dialogs = collections.defaultdict(list)
        for k, r, i, key, text in table:
            if k == 'd': dialogs[r].append(key)
        out += list(dialogs.items())
    code = collections.defaultdict(list)
    for k, v in strings.items():
        if letter(v) and not re.match(r'(reporter\.)?(menu|dialog)\.', k): code['menus of ' + k.split('.')[0]].append(k)
    return [(n, [k for k in ks if letter(strings.get(k, ''))]) for n, ks in out + list(code.items())]


def conflicts(strings, english):
    """[(group, letter, [keys])]: the same access key twice in one group"""
    out = []
    for name, keys in groups(english):
        seen = collections.defaultdict(list)
        for k in dict.fromkeys(keys):
            c = letter(strings.get(k, ''))
            if c: seen[c].append(k)
        out += [(name, c, ks) for c, ks in seen.items() if len(ks) > 1]
    return out
