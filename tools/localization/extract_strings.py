"""Collects every text of VinaText with its key.

  python tools/localization/extract_strings.py            writes Packages/localization/en-US.json and the resource tables
                                                          src/ResourceStrings.inc, src/CrashReporter/ReporterStrings.inc
  python tools/localization/extract_strings.py --check    changes nothing; exit code 1 when one of them is out of date
"""
import json, os, sys
from locsource import ROOT, PACKS, all_texts, load_pack, write_pack

NOTES = 'Built from the source code by tools/localization/extract_strings.py: do not edit. The English texts are in the code.'


def literal(text):
    out, hexed = '', False
    for c in text:
        n = ord(c); e = {'\n': '\\n', '\t': '\\t', '\r': '\\r', '\\': '\\\\', '"': '\\"'}.get(c)
        if e is None:
            if 32 <= n < 127: e = '" L"' + c if hexed and c in '0123456789abcdefABCDEF' else c
            else: e = '\\x%04X' % n
        hexed = e.startswith('\\x'); out += e
    return 'L"' + out + '"'


def table_text(table):
    lines = ['// Written by tools/localization/extract_strings.py from the .rc file: do not edit.']
    lines += ["{ '%s', %s, %d, \"%s\", %s }," % (k, r, i, key, literal(text)) for k, r, i, key, text in table]
    return '\n'.join(lines) + '\n'


def main():
    check = '--check' in sys.argv; texts, main_table, reporter_table = all_texts()
    for e in texts.errors: print('ERROR', e)
    stale = []
    for path, table in (('src/ResourceStrings.inc', main_table), ('src/CrashReporter/ReporterStrings.inc', reporter_table)):
        full = os.path.join(ROOT, path); new = table_text(table)
        old = open(full, encoding='utf-8').read() if os.path.exists(full) else ''
        if old != new:
            stale.append(path)
            if not check: open(full, 'w', encoding='utf-8', newline='\n').write(new)
    old = {}
    try: old = load_pack(os.path.join(PACKS[0], 'en-US.json'))['strings']
    except (OSError, ValueError, KeyError): pass
    if old != texts.strings: stale.append('en-US.json')
    if not check: write_pack('en-US', texts.strings, NOTES)
    print('%d keys, %d different texts, %d words' % (len(texts.strings), len(set(texts.strings.values())), sum(len(v.split()) for v in set(texts.strings.values()))))
    if check and stale: print('OUT OF DATE (run extract_strings.py):', ', '.join(stale))
    return 1 if texts.errors or (check and stale) else 0


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8')
    sys.exit(main())
