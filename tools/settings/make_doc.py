"""Writes the settings inventory of doc/dev/settings_center.md from src/SettingsSchema.cpp."""
import os
import re

root = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
src = open(os.path.join(root, 'src', 'SettingsSchema.cpp'), encoding='utf-8').read()
app = open(os.path.join(root, 'src', 'AppSettings.cpp'), encoding='utf-8', errors='ignore').read()
S = r'L"((?:[^"\\]|\\.)*)"'
row = re.compile(r'\{ "(\w+)", Type::(\w+), ' + ', '.join([S] * 6) + r', ([^,]+), ([^,]+), ' + S + r', ([^,]+), ([^,]+), "(\w*)" \}')
rows = row.findall(src)
out = ['| Setting | Identifier | Variable | Type | Default | Range or choices | Category > Section | Takes effect |', '|---|---|---|---|---|---|---|---|']
for r in rows:
    id, ty, d, cat, sec, name, desc, kw, mn, mx, ch, fl, sc, pa = r
    var = re.search(r'\{ "%s", \w+\(s\.(\w+)' % id, app)
    rng = ', '.join(c.split('=', 1)[1] for c in ch.split('|')) if ch and len(ch) < 400 else ('64 languages' if ch else ('%s to %s' % (mn, mx) if ty in ('Int', 'Double') else ('found at run time' if 'Dynamic' in fl else '')))
    where = '(state, not shown)' if 'Runtime' in fl else '(no effect in this version, not shown)' if 'Hidden' in fl else cat + ' > ' + sec
    eff = 'after a restart' if 'Restart' in fl else '' if where[0] == '(' else 'at once'
    out.append('| ' + ' | '.join(x.replace('|', '/').replace('\\\\', '\\') for x in (name, '`%s`' % id, '`%s`' % (var.group(1) if var else '?'), ty, d or '(empty)', rng, where, eff)) + ' |')
p = os.path.join(root, 'doc', 'dev', 'settings_center.md')
s = open(p, encoding='utf-8').read()
a, b = '<!-- inventory -->', '<!-- /inventory -->'
s = s[:s.index(a) + len(a)] + '\n' + '\n'.join(out) + '\n' + s[s.index(b):]
open(p, 'w', encoding='utf-8', newline='\n').write(s)
print(len(rows), 'settings')
