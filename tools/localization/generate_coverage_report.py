"""Writes the translation coverage of every language, per area, as Markdown.

  python tools/localization/generate_coverage_report.py [file.md]
"""
import collections, os, sys
from locsource import LANGUAGES, NATIVE, PACKS, load_pack
from validate_languages import validate

AREAS = {'menu': 'Menus', 'dialog': 'Dialogs', 'string': 'Hints of commands', 'message': 'Messages', 'setting': 'Settings', 'settings': 'Settings Center', 'theme': 'Themes', 'reporter': 'Crash Reporter',
         'prompt': 'Prompt Studio', 'compare': 'Text Compare', 'archive': 'Archive Viewer', 'office': 'Office viewer', 'pdf': 'PDF viewer', 'image': 'Image viewer', 'markdown': 'Markdown', 'terminal': 'Terminal',
         'explorer': 'File Explorer', 'media': 'Audio and video', 'common': 'Shared words', 'editor': 'Editor', 'syntax': 'Syntax highlighting', 'search': 'Search and replace', 'minimap': 'Minimap'}


def report():
    packs = {t: load_pack(os.path.join(PACKS[0], t + '.json')) for t in LANGUAGES}; english = packs['en-US']['strings']
    area = lambda k: AREAS.get(k.split('.')[0], 'Other')
    total = collections.Counter(area(k) for k in english); tags = LANGUAGES[1:]
    out = ['# Translation coverage', '', 'Written by `tools/localization/generate_coverage_report.py`. %d texts, %d words in English.' % (len(english), sum(len(v.split()) for v in english.values())), '',
           'Coverage counts the texts that are there. "Same" are the texts equal to English: names, formats and words both languages share. It says nothing about the quality of a translation; no language has been reviewed by a native speaker yet.', '',
           '| Language | Tag | Texts | Coverage | Same | Errors | Warnings |', '|---|---|---:|---:|---:|---:|---:|']
    for t in LANGUAGES:
        s = packs[t]['strings']; e, w = validate(os.path.join(PACKS[0], t + '.json'), english); have = sum(1 for k in english if s.get(k, '').strip() or not english[k].strip())
        out.append('| %s | %s | %d | %.1f%% | %s | %d | %d |' % (NATIVE[t], t, have, 100 * have / len(english), '-' if t == 'en-US' else sum(s.get(k) == v for k, v in english.items()), len(e), len(w)))
    out += ['', '## By area', '', '| Area | Texts | ' + ' | '.join(tags) + ' |', '|---|---:|' + '---:|' * len(tags)]
    for a, n in total.most_common():
        out.append('| %s | %d | ' % (a, n) + ' | '.join('%d%%' % (100 * sum(1 for k in english if area(k) == a and packs[t]['strings'].get(k)) // n) for t in tags) + ' |')
    return '\n'.join(out) + '\n'


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8'); text = report()
    if len(sys.argv) > 1: open(sys.argv[1], 'w', encoding='utf-8', newline='\n').write(text)
    else: print(text)
