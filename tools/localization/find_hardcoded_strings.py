"""Finds texts in the code that look like a user interface text and do not go through Loc::.

  python tools/localization/find_hardcoded_strings.py [--update]

Compares with hardcoded_allowlist.txt: texts that a person looked at and that are not for translation (font names, file
formats, window class names, machine-readable text). Exit code 1 when there is a new one: use Loc::T, or add it with
--update after you looked at it. Log texts are English on purpose and are not listed.
"""
import os, re, sys
from locsource import ROOT, all_texts, code_files, literals, read

LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'hardcoded_allowlist.txt')
LOC = re.compile(r'(?:Loc::(?:T|F|W|U)\(|Loc::Item\{|\bT\(|\bF\()\s*"[\w.\-]+",\s*$')
QUIET = re.compile(r'Log::|LOG_|TRACE|ASSERT|RegisterWindowMessage|OutputDebugString|GetProcAddress|LoadLibrary|GetModuleHandle|RegOpenKey|RegSetValue|RegQueryValue|MSG_DEF')
TABLES = ('src/SettingsSchema.cpp', 'src/SettingsCenterDlg.cpp', 'src/AppThemeCore.cpp')   # texts extract_strings.py takes from the tables
SKIP = ('src/crash/',)                                  # the technical report for developers: English on purpose


def looks_like_text(t):
    s = re.sub(r'%[-\d.]*[a-zA-Z]+', '', t).strip()
    if re.search(r'\([a-z][a-z \-]{2,}\)', s): return True
    if not re.search('[A-Za-z]{3}', s) or re.search(r'[\\<>=;]|://|\.(dll|exe|json|log|dat)\b', s): return False
    return ' ' in s or bool(re.match('[A-Z][a-z]{2,}$', s))


def found():
    known = set(all_texts()[0].strings.values()); out = {}
    for f in code_files():
        name = os.path.relpath(f, ROOT).replace('\\', '/'); src = read(f)
        if name.startswith(SKIP): continue
        for s, e, text, wide in literals(src):
            if not wide or not looks_like_text(text): continue
            if LOC.search(src[max(0, s - 160):s]) or (name in TABLES and (text in known or '|' in text)): continue
            if QUIET.search(src[max(src.rfind(';', 0, s), src.rfind('{\n', 0, s)) + 1:s]): continue
            out.setdefault((name, text.replace('\r', '').replace('\n', '\\n').replace('\t', '\\t')), src.count('\n', 0, s) + 1)
    return out


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8'); now = found()
    if '--update' in sys.argv:
        with open(LIST, 'w', encoding='utf-8', newline='\n') as f:
            f.write('# file | text: looked at, not for translation. See find_hardcoded_strings.py\n' + ''.join('%s | %s\n' % k for k in sorted(now)))
    allowed = {tuple(l.rstrip('\n').split(' | ', 1)) for l in open(LIST, encoding='utf-8') if ' | ' in l and l[0] != '#'} if os.path.exists(LIST) else set()
    new = sorted(k for k in now if k not in allowed)
    for k in new: print('%s:%d: %s' % (k[0], now[k], k[1]))
    print(len(now), 'texts outside Loc::,', len(new), 'new')
    sys.exit(1 if new else 0)
