"""Writes a pseudo-translation over one language file to find texts that are not localized and layouts that are too narrow.

  python tools/localization/pseudo.py de-DE <folder>      every text as "[!Þšéüðö téxt~~~!]", about 35 % longer
The file goes to <folder>, never to the language files of the repository. Copy it over a language of a test build.
"""
import os, re, sys
from locsource import LANGUAGES, NATIVE, PLACEHOLDER, PLURAL_FORMS, all_texts
import json

MAP = str.maketrans('AaEeIiOoUuSsCcNnDyZz', 'ÅåÉéÎîÖöÛûŠšÇçÑñÐýŽž')


def pseudo(text, forms):
    def word(s): return s.translate(MAP)
    out, pos = '', 0
    body, tab, shortcut = text.partition('\t')
    for m in re.finditer(PLACEHOLDER.pattern + r'|<[^>]+>|https?://\S+|\*?\.\w+\b|%\w+%', body):
        out += word(body[pos:m.start()]); hit = m.group(0); pos = m.end()
        if hit.startswith('{') and '|' in hit:
            name, words = hit[1:-1].split('|', 1); words = words.split('|')
            hit = '{%s|%s}' % (name, '|'.join(word(words[min(i, len(words) - 1)]) for i in range(forms)))
        out += hit
    out += word(body[pos:])
    lines = out.split('\n')
    lines[0] = '[' + lines[0]; lines[-1] += '~' * max(1, len(body) * 35 // 100) + ']'
    return '\n'.join(lines) + tab + shortcut


def main():
    tag, folder = sys.argv[1], sys.argv[2]
    if tag not in LANGUAGES[1:]: sys.exit('not a translated language: ' + tag)
    texts = all_texts()[0].strings
    data = {'schemaVersion': 1, 'locale': tag, 'nativeName': NATIVE[tag], 'notes': 'pseudo-translation', 'strings': {k: pseudo(v, PLURAL_FORMS[tag]) for k, v in texts.items()}}
    os.makedirs(folder, exist_ok=True)
    json.dump(data, open(os.path.join(folder, tag + '.json'), 'w', encoding='utf-8', newline='\n'), ensure_ascii=False, indent=1)


if __name__ == '__main__': main()
