"""Checks every language file; exit code 1 when one has an error. No Windows and no build needed.

  python tools/localization/validate_languages.py [file.json ...]      default: all nine languages in both build folders

Errors: not UTF-8 or not JSON, unknown members, wrong locale or name, a key twice, unknown or missing keys, empty texts,
texts that are too long, control characters, broken Unicode, placeholders that differ from English, a wrong number of
plural forms, a lost shortcut, a lost line end or space around the text, the same access key twice in one menu or dialog.
Warnings (for a person to decide): the same access key twice in a menu that is built in code (it may be several menus),
the text is the same as in English, the text is much longer than the English one.
"""
import os, re, sys, unicodedata
from locsource import LANGUAGES, NATIVE, PACKS, PLURAL_FORMS, ROOT, load_pack, placeholders
import mnemonics

MAX_FILE, MAX_TEXT, MAX_KEY = 4 * 1024 * 1024, 4000, 120
KEY = re.compile(r'^[A-Za-z0-9_.\-]+$')


def check_placeholders(key, english, text, tag):
    out = []; a, ap = placeholders(english); b, bp = placeholders(text)
    if a != b: out.append('%s: placeholders %s, in English %s' % (key, sorted(b), sorted(a)))
    known = a | {n for n, f in ap}
    for name, forms in bp:
        if name not in known: out.append('%s: {%s|...} is not a placeholder of the English text' % (key, name))
        if len(forms) != PLURAL_FORMS[tag] and len(set(forms)) > 1: out.append('%s: %d plural forms, %s has %d' % (key, len(forms), tag, PLURAL_FORMS[tag]))
        if len(forms) == 1 and PLURAL_FORMS[tag] > 1: out.append('%s: only one plural form' % key)
    rest = re.sub(r'\{\w+(\|[^|{}]*)*\}', '', text); erest = re.sub(r'\{\w+(\|[^|{}]*)*\}', '', english)
    if rest.count('{') != erest.count('{') or rest.count('}') != erest.count('}'): out.append('%s: a brace without a placeholder' % key)
    return out


def validate(path, english):
    """(errors, warnings)"""
    E, W = [], []; tag = os.path.splitext(os.path.basename(path))[0]
    if os.path.getsize(path) > MAX_FILE: return ['the file is larger than %d bytes' % MAX_FILE], W
    try: data = load_pack(path)
    except (ValueError, UnicodeDecodeError) as e: return [str(e)], W
    if not isinstance(data, dict): return ['not an object'], W
    for k in set(data) - {'schemaVersion', 'locale', 'nativeName', 'notes', 'strings'}: E.append('unknown member ' + k)
    if data.get('schemaVersion') != 1: E.append('schemaVersion is not 1')
    if tag not in LANGUAGES: return E + ['%s is not a language of VinaText' % tag], W
    if data.get('locale') != tag: E.append('locale %r in the file %s' % (data.get('locale'), tag))
    if data.get('nativeName') != NATIVE[tag]: E.append('nativeName is %r, not %r' % (data.get('nativeName'), NATIVE[tag]))
    S = data.get('strings')
    if not isinstance(S, dict): return E + ['no strings'], W
    for k in sorted(set(english) - set(S)): E.append(k + ': missing')
    for k in sorted(set(S) - set(english)): E.append(k + ': unknown key')
    for k, v in S.items():
        if not KEY.match(k) or len(k) > MAX_KEY: E.append('%r: not a valid key' % k[:80]); continue
        if not isinstance(v, str): E.append(k + ': not a text'); continue
        if k not in english: continue
        e = english[k]
        if not v.strip() and e.strip(): E.append(k + ': empty'); continue
        if len(v) > MAX_TEXT: E.append(k + ': longer than %d characters' % MAX_TEXT)
        if any((unicodedata.category(c) in ('Cc', 'Cs', 'Co', 'Cn') and c not in '\r\n\t') or c == '\ufffd' for c in v): E.append(k + ': control character or broken Unicode')
        if unicodedata.normalize('NFC', v) != v: E.append(k + ': Unicode is not composed (NFC)')
        E += check_placeholders(k, e, v, tag)
        if ('\t' in e) != ('\t' in v): E.append(k + ': the tab (shortcut) differs')
        if e.count('\n') != v.count('\n') and k.startswith(('menu.', 'string.')): E.append(k + ': line ends differ')
        if e[:1].isspace() != v[:1].isspace() and tag not in mnemonics.CJK: E.append(k + ': space at the beginning differs')
        if e[-1:].isspace() != v[-1:].isspace() and tag not in mnemonics.CJK: E.append(k + ': space at the end differs')
        if e.rstrip().endswith('...') != v.rstrip().endswith('...') and mnemonics.letter(e): E.append(k + ': "..." at the end differs')
        if mnemonics.letter(e) and not mnemonics.letter(v): E.append(k + ': no access key (&)')
        if tag != 'en-US':
            if v == e and re.search('[A-Za-z]{4} [A-Za-z]{3}', e): W.append(k + ': the same as in English: ' + e[:60])
            if len(v) > 2 * len(e) + 12: W.append(k + ': much longer than English (%d, %d)' % (len(v), len(e)))
    if not E:
        here = {(g, c) for g, c, ks in mnemonics.conflicts(english, english)}
        for group, letter, keys in mnemonics.conflicts(S, english):
            (W if group.startswith('menus of') or tag == 'en-US' else E).append('access key %s twice in "%s": %s' % (letter, group, ', '.join(keys)))
    return E, W


def main():
    english = load_pack(os.path.join(PACKS[0], 'en-US.json'))['strings']; bad = 0
    files = [a for a in sys.argv[1:] if not a.startswith('-')]
    if not files:
        for folder in PACKS:
            have = {f for f in os.listdir(folder)} if os.path.isdir(folder) else set()
            for extra in sorted(have - {t + '.json' for t in LANGUAGES}): print('ERROR unexpected file', os.path.join(folder, extra)); bad += 1
            files += [os.path.join(folder, t + '.json') for t in LANGUAGES]
        for t in LANGUAGES:
            a, b = (os.path.join(f, t + '.json') for f in PACKS)
            if os.path.exists(a) and os.path.exists(b) and open(a, 'rb').read() != open(b, 'rb').read(): print('ERROR %s differs between the Release and the Debug folder' % t); bad += 1
    for f in files:
        if not os.path.exists(f): print('ERROR', f, 'is missing'); bad += 1; continue
        e, w = validate(f, english); bad += len(e)
        print('%-70s %d errors, %d warnings' % (os.path.relpath(f, ROOT) if os.path.splitdrive(os.path.abspath(f))[0] == os.path.splitdrive(ROOT)[0] else f, len(e), len(w)))
        for x in e: print('  ERROR', x)
        if '--warnings' in sys.argv:
            for x in w: print('  warning', x)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8'); sys.exit(main())
