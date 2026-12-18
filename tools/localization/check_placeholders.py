"""Only the placeholders and plural forms of every language file (fast; validate_languages.py checks them too).

  python tools/localization/check_placeholders.py [language ...]
"""
import os, sys
from locsource import LANGUAGES, PACKS, load_pack
from validate_languages import check_placeholders

if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8'); bad = 0
    english = load_pack(os.path.join(PACKS[0], 'en-US.json'))['strings']
    for tag in sys.argv[1:] or LANGUAGES:
        S = load_pack(os.path.join(PACKS[0], tag + '.json'))['strings']
        out = [x for k, v in S.items() if k in english for x in check_placeholders(k, english[k], v, tag)]; bad += len(out)
        print(tag, sum('{' in v for v in S.values()), 'texts with placeholders,', len(out), 'errors')
        for x in out: print('  ERROR', x)
    sys.exit(1 if bad else 0)
