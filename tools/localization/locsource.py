"""Reads every localizable text of the source code: shared by the tools of this folder. See doc/dev/localization.md."""
import glob, json, os, re

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
PACKS = [os.path.join(ROOT, 'bin', 'x64', c, 'Packages', 'localization') for c in ('Release', 'Debug')]
LANGUAGES = ['en-US', 'vi-VN', 'zh-CN', 'ja-JP', 'ko-KR', 'es-ES', 'fr-FR', 'de-DE', 'ru-RU']
NATIVE = {'en-US': 'English', 'vi-VN': 'Tiếng Việt', 'zh-CN': '简体中文', 'ja-JP': '日本語', 'ko-KR': '한국어',
          'es-ES': 'Español', 'fr-FR': 'Français', 'de-DE': 'Deutsch', 'ru-RU': 'Русский'}
PLURAL_FORMS = {'en-US': 2, 'vi-VN': 1, 'zh-CN': 1, 'ja-JP': 1, 'ko-KR': 1, 'es-ES': 2, 'fr-FR': 2, 'de-DE': 2, 'ru-RU': 3}

TOKEN = re.compile(r'''(?P<lc>//[^\n]*)|(?P<bc>/\*.*?\*/)|(?P<raw>(?:L|u8|u|U)?R"(?P<d>[^()\\ ]{0,16})\(.*?\)(?P=d)")|(?P<str>(?:L|u8|u|U)?"(?:[^"\\\n]|\\.)*")|(?P<chr>L?'(?:[^'\\\n]|\\.)+')''', re.S)
SIMPLE = {'n': '\n', 't': '\t', 'r': '\r', '\\': '\\', '"': '"', "'": "'", '0': '\0', 'a': '\a', 'b': '\b', 'f': '\f', 'v': '\v', '?': '?'}


def unescape(s):
    out, i = [], 0
    while i < len(s):
        if s[i] != '\\': out.append(s[i]); i += 1; continue
        n = s[i + 1]
        if n == 'x':
            j = i + 2
            while j < len(s) and s[j] in '0123456789abcdefABCDEF': j += 1
            out.append(chr(int(s[i + 2:j], 16))); i = j
        elif n == 'u' and re.match('[0-9a-fA-F]{4}', s[i + 2:i + 6]): out.append(chr(int(s[i + 2:i + 6], 16))); i += 6
        else: out.append(SIMPLE.get(n, n)); i += 2
    return ''.join(out)


def literals(src):
    """[(start, end, text, wide)]: string literals of C++ code, comments left out, adjacent literals joined"""
    res = []
    for m in TOKEN.finditer(src):
        r = m.group('str')
        if not r: continue
        q = r.index('"'); s, e = m.span(); text = unescape(r[q + 1:-1]); wide = r[:q] == 'L'
        b = re.search(r'(?:_T|TEXT|_TEXT)\(\s*$', src[max(0, s - 12):s])
        if b:
            a = re.match(r'\s*\)', src[e:e + 8]); s = max(0, s - 12) + b.start(); wide = True
            if a: e += a.end()
        if res and res[-1][3] == wide and re.fullmatch(r'\s*', src[res[-1][1]:s]): res[-1] = (res[-1][0], e, res[-1][2] + text, wide)
        else: res.append((s, e, text, wide))
    return res


def read(path):
    raw = open(path, 'rb').read()
    for enc in ('utf-8-sig', 'cp1252'):
        try: return raw.decode(enc).replace('\r\n', '\n')
        except UnicodeDecodeError: pass


def code_files():
    out = []
    for p in ('src/*.cpp', 'src/*.h', 'src/PromptStudio/*/*.cpp', 'src/PromptStudio/*/*.h', 'src/CrashReporter/*.cpp', 'src/CrashReporter/*.h', 'src/crash/*'):
        out += glob.glob(os.path.join(ROOT, p))
    return sorted(f for f in out if os.path.isfile(f) and not os.path.basename(f).startswith('Localization.'))


def slug(text):
    """the same as Loc::Slug"""
    s, gap = '', False
    for c in text:
        if len(s) >= 60: break
        c = c.lower() if 'A' <= c <= 'Z' else c
        if 'a' <= c <= 'z' or '0' <= c <= '9':
            if gap and s: s += '_'
            s += c; gap = False
        else: gap = True
    return s + ('_dots' if len(text) > 3 and text.endswith('...') else '')


class Texts:
    """key -> English text, with the places it is used in"""
    def __init__(self): self.strings, self.where, self.errors = {}, {}, []
    def add(self, key, text, where):
        if key in self.strings and self.strings[key] != text: self.errors.append('%s: the key %s has two English texts: %r and %r' % (where, key, self.strings[key], text))
        self.strings.setdefault(key, text); self.where.setdefault(key, []).append(where)


USE = re.compile(r'(?:Loc::(?:T|F|W|U)\(|Loc::Item\{)\s*"([\w.\-]+)",\s*')


def from_code(t):
    for f in code_files():
        src = read(f); name = os.path.relpath(f, ROOT).replace('\\', '/')
        if 'Loc::' not in src: continue
        at = {s: text for s, e, text, w in literals(src) if w}
        for m in USE.finditer(src):
            where = '%s:%d' % (name, src.count('\n', 0, m.start()) + 1)
            if m.end() not in at: t.errors.append(where + ': the English text of %s is not a literal' % m.group(1)); continue
            t.add(m.group(1), at[m.end()], where)


def braces(src, start):
    """the rows { ... } of an initializer list that starts at src[start] == '{': lists of wide and narrow literals"""
    depth, rows, i, begin = 0, [], start, 0
    spans = {m.start(): m.end() for m in TOKEN.finditer(src, start)}
    while i < len(src):
        if i in spans: i = spans[i]; continue
        if src[i] == '{':
            depth += 1
            if depth == 2: begin = i
        elif src[i] == '}':
            depth -= 1
            if depth == 1: rows.append((begin, [x[2] for x in literals(src[begin:i])]))
            if depth == 0: return rows
        i += 1
    return rows


def from_tables(t):
    f = 'src/SettingsSchema.cpp'; src = read(os.path.join(ROOT, f))
    line = lambda i: '%s:%d' % (f, src.count('\n', 0, i) + 1)
    i = src.index('{', re.search(r'std::vector<Def>\s+\w+\s*=\s*', src).end() - 1)
    for at, row in braces(src, i):
        if len(row) < 7: continue
        sid, _, cat, section, name, desc = row[:6]
        if 'Runtime' in src[at:src.index('\n', at)]: continue        # never shown
        t.add('setting.%s.name' % sid, name, line(at))
        if desc: t.add('setting.%s.description' % sid, desc, line(at))
        t.add('settings.section.' + slug(section), section, line(at))
        for choice in row[7].split('|'):
            if '=' in choice:
                v, label = choice.split('=', 1); t.add('setting.%s.choice.%s' % (sid, slug(v)), label, line(at))
    i = src.index('{', re.search(r'std::vector<Category>\s+\w+\s*=\s*', src).end() - 1)
    for at, row in braces(src, i):
        t.add('settings.category.%s.name' % slug(row[0]), row[0], line(at)); t.add('settings.category.%s.description' % slug(row[0]), row[1], line(at))
    f = 'src/SettingsCenterDlg.cpp'; src = read(os.path.join(ROOT, f))
    i = src.index('{', re.search(r'std::vector<ActionDef>\s+actions\s*=\s*', src).end() - 1)
    for at, row in braces(src, i):
        base = 'settings.action.%s.' % slug(row[2]); t.add('settings.section.' + slug(row[1]), row[1], line(at))
        for part, text in (('name', row[2]), ('description', row[3]), ('button', row[4])):
            if text: t.add(base + part, text, line(at))
    f = 'src/AppThemeCore.cpp'; src = read(os.path.join(ROOT, f))
    i = src.index('{', re.search(r'std::vector<RoleInfo>\s+roles\s*=\s*', src).end() - 1)
    for at, row in braces(src, i):
        key, group, name, desc = row[:4]
        t.add('theme.role.%s.name' % key, name, line(at)); t.add('theme.group.' + slug(group), group, line(at))
        if desc: t.add('theme.role.%s.description' % key, desc, line(at))


def from_messages(t):
    f = 'src/MessageCatalog.inc'; src = read(os.path.join(ROOT, f))
    for m in re.finditer(r'^MSG_DEF\(', src, re.M):
        end = src.index('PARAMS(', m.end()); row = [x[2] for x in literals(src[m.end():end])]
        mid, buttons, default, title, instruction, description = row
        where = '%s:%d' % (f, src.count('\n', 0, m.start()) + 1)
        for b in (buttons or 'IDOK=OK').split('|'): t.add('message.button.' + slug(b.split('=', 1)[1]), b.split('=', 1)[1], where)
        t.add('message.title.' + slug(title), title, where)
        if instruction: t.add('message.%s.instruction' % mid, instruction, where)
        if description: t.add('message.%s.description' % mid, description, where)


# ------------------------------------------------------------------------------------------------- resource files
MENUS = {'IDR_MAINFRAME': 'main', 'IDR_TREEFILECTRL_POPUP': 'explorer', 'IDR_MDI_TAB_POPUP': 'tab', 'IDR_EDITOR_POPUP': 'editor',
         'IDR_TEXT_RESULT_WINDOW_CONTEXT_MENU': 'search_results', 'IDR_PATH_RESULT_WINDOW_CONTEXT_MENU': 'path_results', 'IDR_BOOKMARK_WINDOW_CONTEXT_MENU': 'bookmarks'}
NOT_TEXT = re.compile(r'^(VinaText|%s|UTF-8|\W*|A1|Color|\d+|[\d%: x]+)$')
RC_STRING = r'"((?:[^"]|"")*)"'


def rc_text(s): return unescape(s.replace('""', '"'))


def from_rc(t, path, prefix=''):
    """the entries of the resource table: (kind, resource, index, key, English)"""
    f = os.path.relpath(path, ROOT).replace('\\', '/'); src = read(path); table, used = [], {}
    src = re.sub(r'#ifdef APSTUDIO_INVOKED.*?#endif', lambda m: '\n' * m.group(0).count('\n'), src, flags=re.S)

    def unique(key, text):
        base, n = key, 2
        while used.get(key, text) != text: key = '%s_%d' % (base, n); n += 1
        used[key] = text; return key

    def emit(kind, res, index, key, text, at):
        key = unique(key, text); t.add(key, text, '%s:%d' % (f, src.count('\n', 0, at) + 1)); table.append((kind, res, index, key, text))

    for m in re.finditer(r'^(\w+)\s+(MENU|DIALOGEX)\b[^\n]*\n', src, re.M):
        res, kind = m.group(1), m.group(2)
        begin = re.compile(r'^BEGIN\s*$', re.M).search(src, m.end()); end = re.compile(r'^END\s*$', re.M).search(src, begin.end())
        if kind == 'MENU':
            menu, index = MENUS.get(res, slug(res)), 0
            # statements can continue on the next line
            for s in re.finditer(r'^\s*(POPUP|MENUITEM)\s+(?:SEPARATOR|' + RC_STRING + r'(?:\s*,\s*(\w+))?)', src[begin.end():end.start()], re.M):
                if s.group(2) is None: continue
                text = rc_text(s.group(2))
                if not text: continue
                ident = re.sub(r'^ID_', '', s.group(3)).lower() if s.group(3) else 'popup_' + slug(text.split('\t')[0].replace('&', ''))
                if not NOT_TEXT.match(text): emit('m', res, index, '%smenu.%s.%s' % (prefix, menu, ident), text, begin.end() + s.start())
                index += 1
        else:
            name = re.sub(r'^IDD_(DIALOG_|DLG_)?', '', res).lower(); base = '%sdialog.%s.' % (prefix, name)
            c = re.search(r'^CAPTION\s+' + RC_STRING, src[m.end():begin.start()], re.M)
            if c and not NOT_TEXT.match(rc_text(c.group(1))): emit('d', res, -1, base + 'caption', rc_text(c.group(1)), m.end() + c.start())
            index = 0
            body = src[begin.end():end.start()]
            for s in re.finditer(r'^\s+(LTEXT|RTEXT|CTEXT|PUSHBUTTON|DEFPUSHBUTTON|GROUPBOX|AUTOCHECKBOX|AUTORADIOBUTTON|CONTROL|ICON|EDITTEXT|COMBOBOX|LISTBOX|SCROLLBAR)\s+(?:' + RC_STRING + r'\s*,\s*)?(\w+)', body, re.M):
                text = rc_text(s.group(2)) if s.group(2) is not None and s.group(1) != 'ICON' else ''
                if text and not NOT_TEXT.match(text) and not (s.group(1) == 'CONTROL' and re.match(r'\s*,\s*"(Scintilla|Sys\w+|Rich\w+|MfcEdit\w*)"', body[s.end():])):
                    ident = s.group(3).lower()
                    ident = 'label_' + slug(text)[:30].strip('_') if ident in ('idc_static', '65535') else re.sub(r'^idc?_', '', ident)
                    emit('d', res, index, base + ident, text, begin.end() + s.start())
                index += 1
    for m in re.finditer(r'^STRINGTABLE\s*\nBEGIN\n(.*?)^END', src, re.M | re.S):
        for s in re.finditer(r'^\s+(\w+)\s+' + RC_STRING, m.group(1), re.M):
            text = rc_text(s.group(2))
            if NOT_TEXT.match(text) or text.startswith('\nVinaText') or s.group(1).startswith(('ID_INDICATOR', 'IDS_')): continue
            emit('s', s.group(1), 0, '%sstring.%s' % (prefix, re.sub(r'^(ID|AFX_IDS)_', '', s.group(1)).lower()), text, m.start(1) + s.start())
    return table


def all_texts():
    """(Texts, resource table of VinaText, resource table of the crash reporter)"""
    t = Texts(); from_code(t); from_tables(t); from_messages(t)
    main = from_rc(t, os.path.join(ROOT, 'src', 'VinaText.rc'))
    reporter = from_rc(t, os.path.join(ROOT, 'src', 'CrashReporter', 'VinaTextCrashReporter.rc'), 'reporter.')
    return t, main, reporter


# ------------------------------------------------------------------------------------------------- language files
def no_duplicates(pairs):
    d = {}
    for k, v in pairs:
        if k in d: raise ValueError('the key %s is there twice' % k)
        d[k] = v
    return d


def load_pack(path):
    with open(path, 'rb') as f: raw = f.read()
    return json.loads(raw.decode('utf-8-sig'), object_pairs_hook=no_duplicates)


def write_pack(tag, strings, notes):
    data = {'schemaVersion': 1, 'locale': tag, 'nativeName': NATIVE[tag], 'notes': notes, 'strings': {k: strings[k] for k in sorted(strings)}}
    text = json.dumps(data, ensure_ascii=False, indent=1) + '\n'
    for folder in PACKS:
        os.makedirs(folder, exist_ok=True)
        with open(os.path.join(folder, tag + '.json'), 'w', encoding='utf-8', newline='\n') as f: f.write(text)


PLACEHOLDER = re.compile(r'\{(\w+)((?:\|[^|{}]*)*)\}')


def placeholders(text):
    """({names shown}, [(name, [forms])])"""
    shown, plural = set(), []
    for m in PLACEHOLDER.finditer(text):
        if m.group(2): plural.append((m.group(1), m.group(2)[1:].split('|')))
        else: shown.add(m.group(1))
    return shown, plural
