"""check_messages.py <repo root> <spellcheck.exe> [--report out.md] [--strict]

Language and consistency checks of the application-owned user-facing strings (local only: the Windows spell checker,
no online service):
  - strings of message calls (Msg::*, Log::*, AfxMessageBox*, MessageBox, CTaskDialog, LOG_OUTPUT_MESSAGE_*) in src/,
    every text of Packages/localization/en-US.json, the message catalog (src/MessageCatalog.inc) and menus, dialogs and string tables of src/VinaText.rc
  - spelling (en-US; tools/messages/project-words.txt for product names, file formats, API names)
  - style rules (repeated punctuation, "can not", tags such as "[Path Error]" in dialogs, all-caps sentences,
    unnecessary trailing ellipses in messages, double spaces)
  - terminology (tools/messages/terminology.txt: discouraged term -> preferred term)
  - catalog: unique identifiers, required fields, parameters used by the texts declared, no direct message boxes
    outside the allowlist (tools/messages/allowlist.txt)
Exit code 1 with --strict when an error-level finding exists."""
import json, os, re, subprocess, sys
from collections import defaultdict

root, speller = sys.argv[1], sys.argv[2]
report = sys.argv[sys.argv.index('--report') + 1] if '--report' in sys.argv else None
strict = '--strict' in sys.argv
src = os.path.join(root, 'src')
here = os.path.dirname(os.path.abspath(__file__))
SKIP_DIRS = {'uchardet', 'pdf', 'x64', 'Debug', 'Release', 'localization'}

def read(p, enc='utf-8'):
    return open(p, 'rb').read().decode(enc, 'replace')

def words_file(name):
    p = os.path.join(here, name)
    return [l.strip() for l in read(p).split('\n') if l.strip() and not l.startswith('#')] if os.path.exists(p) else []

project_words = {w.lower() for w in words_file('project-words.txt')}
terminology = []
for l in words_file('terminology.txt'):
    if '->' in l:
        a, b = [x.strip() for x in l.split('->', 1)]
        terminology.append((re.compile(r'\b' + a + r'\b', re.I), a, b))
allowlist = words_file('allowlist.txt')

MSG_CALL = re.compile(r'(?<![\w])(Msg::\w+|Log::\w+|AfxMessageBoxFormat|AfxMessageBox|::MessageBox|CTaskDialog\s+\w+|LOG_OUTPUT_MESSAGE_\w+|LogStopBenchmark|MSG_DEF|NOTIFY|STATUS_TEXT)\s*\(')
LIT = re.compile(r'L?"((?:[^"\\\n]|\\.)*)"')
DIRECT_BOX = re.compile(r'(?<![\w])(AfxMessageBox|AfxMessageBoxFormat|::MessageBox|MessageBoxW|CTaskDialog)\b')

def call_text(text, start):
    depth, i, in_str = 0, start, False
    while i < len(text):
        c = text[i]
        if in_str:
            if c == '\\': i += 2; continue
            if c == '"': in_str = False
        elif c == '"': in_str = True
        elif c == '(': depth += 1
        elif c == ')':
            depth -= 1
            if depth == 0: return text[start:i + 1]
        i += 1
    return text[start:start + 300]

strings = []      # (file, line, kind, text)
direct = []       # direct message box calls outside the allowlist
for r, dirs, files in os.walk(src):
    dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
    for f in files:
        if not f.endswith(('.cpp', '.h', '.inc')): continue
        p = os.path.join(r, f)
        rel = os.path.relpath(p, root).replace('\\', '/')
        text = read(p)
        code = re.sub(r'//[^\n]*', lambda m: ' ' * len(m.group(0)), text)
        for m in MSG_CALL.finditer(code):
            args = call_text(text, m.end() - 1)
            line = text.count('\n', 0, m.start()) + 1
            for lit in LIT.findall(args):
                strings.append((rel, line, m.group(1).split('(')[0].strip(), lit))
        for m in DIRECT_BOX.finditer(code):
            line = text.count('\n', 0, m.start()) + 1
            where = '%s:%d' % (rel, line)
            if not any(a and (where.startswith(a) or rel == a or rel.startswith(a.rstrip('*'))) for a in allowlist):
                direct.append(where)
rc = read(os.path.join(src, 'VinaText.rc'), 'cp1252')
section = ''
for i, l in enumerate(rc.split('\n'), 1):
    s = l.strip()
    m = re.match(r'^(\w+)\s+(MENU|DIALOGEX|DIALOG|STRINGTABLE)\b', s)
    if m: section = m.group(2)
    if s == 'STRINGTABLE': section = 'STRINGTABLE'
    if s.startswith(('FONT', '#', 'CLASS')) or not section: continue
    for lit in re.findall(r'"((?:[^"]|"")*)"', s):
        if lit in ('Button', 'Static', 'Edit', 'msctls_trackbar32', 'SysTabControl32', 'SysListView32', 'SysTreeView32', 'RICHEDIT50W', 'msctls_progress32', 'MS Shell Dlg', 'Segoe UI', 'MfcButton', 'MfcPropertyGrid', 'MfcEditBrowse', 'MfcLink', 'MfcMenuButton', 'MfcColorButton', 'MfcFontComboBox', 'MfcMaskedEdit', 'MfcVSListBox', 'SysIPAddress32', 'SysDateTimePick32', 'msctls_hotkey32', 'SysLink'): continue
        strings.append(('src/VinaText.rc', i, 'rc-' + section.lower(), lit.replace('""', '"')))

# every text of the windows, with its key (made by tools/localization/extract_strings.py)
pack = os.path.join(root, 'bin', 'x64', 'Release', 'Packages', 'localization', 'en-US.json')
if os.path.exists(pack):
    seen = {t for f, l, k, t in strings}
    for i, l in enumerate(read(pack).split('\n'), 1):
        m = re.match(r'\s*"([\w.-]+)": "((?:[^"\\]|\\.)*)",?\s*$', l)
        if m and '.' in m.group(1) and m.group(2) not in seen: strings.append(('en-US.json', i, 'text', m.group(2)))

findings = []   # (level, rule, file, line, text, detail)
def add(level, rule, f, line, text, detail=''):
    findings.append((level, rule, f, line, text, detail))

def unescape(s):
    return s.replace('\\r\\n', '\n').replace('\\n', '\n').replace('\\t', '\t').replace('\\"', '"').replace('\\\\', '\\')

STYLE = [
    (re.compile(r'!!|\?\?|\?!|!\?'), 'error', 'repeated punctuation'),
    (re.compile(r'\bcan not\b', re.I), 'error', '"can not" (use "cannot" or "unable to")'),
    (re.compile(r'\b(is|are) not exist', re.I), 'error', 'grammar: "is not exist"'),
    (re.compile(r'\bwas already existed\b|\balready existed in\b', re.I), 'error', 'grammar: "already existed"'),
    (re.compile(r'\bcould not found\b|\bcan not found\b|\bcannot found\b', re.I), 'error', 'grammar: "could not found"'),
    (re.compile(r'\bdoes not allow to\b', re.I), 'error', 'grammar: "does not allow to"'),
    (re.compile(r'\bfailed to [a-z]+ing\b', re.I), 'error', 'grammar: "failed to ...ing"'),
    (re.compile(r'\bchilds\b', re.I), 'error', 'grammar: "childs"'),
    (re.compile(r'(?<!\.)  (?! )(?=\S)'), 'warning', 'double space'),
    (re.compile(r'\b[A-Z]{2,}(?: [A-Z]{2,}){3,}\b'), 'warning', 'all-caps sentence'),
]
DIALOG_KINDS = ('AfxMessageBox', 'AfxMessageBoxFormat', '::MessageBox', 'Msg::Show', 'Msg::Ask', 'Msg::Error', 'Msg::Warning', 'Msg::Info', 'MSG_DEF')
for f, line, kind, raw in strings:
    t = unescape(raw)
    for rx, level, rule in STYLE:
        # padding around a text (status bar indicator widths) is not a double space inside a sentence
        if rx.search(t.strip() if rule == 'double space' else t): add(level, 'style', f, line, raw, rule)
    if kind in DIALOG_KINDS and re.match(r'\s*\[[^\]%]+\]', t): add('error', 'style', f, line, raw, 'tag such as "[Error]" at the start of a dialog text')
    if kind in DIALOG_KINDS and re.search(r'!\s*$', t) and len(t) > 3: add('warning', 'style', f, line, raw, 'exclamation mark in a dialog text')
    if kind.startswith(('LOG_', 'Log::', 'Msg::', 'MSG_DEF')) and re.search(r'\.\.\.\s*(\\n)?\s*$', raw): add('warning', 'style', f, line, raw, 'trailing ellipsis in a message')
    for rx, a, b in terminology:
        if any(m.group(0) != b for m in rx.finditer(t)): add('warning', 'terminology', f, line, raw, '"%s" -> "%s"' % (a, b))

# spelling
word_sites = defaultdict(list)
for f, line, kind, raw in strings:
    t = unescape(raw)
    t = re.sub(r'%[-+ #0]*\d*(?:\.\d+)?(?:l|ll|h|I64)?[sdufxXcpgS]', ' ', t)      # printf specifiers
    t = re.sub(r'\{\w+\|([^}]*)\}', r' \1 ', re.sub(r'\{[\w:]+\}', ' ', t))                                             # catalog parameters
    t = re.sub(r'[A-Za-z]:\\\S*|\\\\\S+|\S+\.(?:cpp|h|dll|exe|json|txt|ini|png|jpg|log|dat|rc|py|md)\b', ' ', t)
    t = re.sub(r'&(?=\w)', '', t)                                                  # menu accelerators
    for w in re.findall(r"[A-Za-z][A-Za-z']*[A-Za-z]|[A-Za-z]", t):
        w = w.strip("'")
        if len(w) < 3 or w.lower() in project_words: continue
        if re.search(r'[a-z][A-Z]', w) or (w.isupper() and len(w) <= 6): continue   # identifiers, acronyms
        word_sites[w].append((f, line))
words = sorted(word_sites)
proc = subprocess.run([speller], input='\n'.join(words).encode('utf-8'), capture_output=True)
for l in proc.stdout.decode('utf-8', 'replace').split('\n'):
    if '\t' not in l: continue
    w, sug = l.rstrip('\r').split('\t', 1)
    for f, line in word_sites.get(w, [])[:3]:
        add('error', 'spelling', f, line, w, 'suggestion: ' + sug if sug else '')

# catalog checks
cat = os.path.join(src, 'MessageCatalog.inc')
catalog_ids = []
if os.path.exists(cat):
    text = read(cat)
    for m in re.finditer(r'MSG_DEF\(\s*"([^"]+)"\s*,(.*?)\)\s*(?=\n\s*(?:MSG_DEF|$|//))', text, re.S):
        mid, body = m.group(1), m.group(2)
        line = text.count('\n', 0, m.start()) + 1
        catalog_ids.append(mid)
        if not re.fullmatch(r'[A-Z][A-Za-z]+(\.[A-Z][A-Za-z0-9]+)+', mid): add('error', 'catalog', 'src/MessageCatalog.inc', line, mid, 'identifier form: Area.Object.Event')
        lits = LIT.findall(body)
        if len(lits) < 2: add('error', 'catalog', 'src/MessageCatalog.inc', line, mid, 'title and main instruction required')
        params = set()
        for lit in lits: params |= set(re.findall(r'\{(\w+)', lit))
        declared = re.search(r'PARAMS\(([^)]*)\)', body)
        declared = set(x.strip().strip('"') for x in declared.group(1).split(',') if x.strip()) if declared else set()
        for p in sorted(params - declared): add('error', 'catalog', 'src/MessageCatalog.inc', line, mid, 'parameter {%s} not declared in PARAMS' % p)
        for p in sorted(declared - params): add('warning', 'catalog', 'src/MessageCatalog.inc', line, mid, 'declared parameter {%s} not used' % p)
    dup = sorted({i for i in catalog_ids if catalog_ids.count(i) > 1})
    for d in dup: add('error', 'catalog', 'src/MessageCatalog.inc', 0, d, 'duplicate identifier')
    # identifiers used in the code must exist
    used = set()
    for r, dirs, files in os.walk(src):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
        for f in files:
            if f.endswith(('.cpp', '.h')):
                for m in re.finditer(r'Msg::\w+\(\s*"([A-Z][\w.]+)"', read(os.path.join(r, f))):
                    used.add((m.group(1), os.path.relpath(os.path.join(r, f), root).replace('\\', '/')))
    for mid, f in sorted(used):
        if mid not in catalog_ids: add('error', 'catalog', f, 0, mid, 'identifier not in the catalog')
for d in direct: add('error', 'direct-call', d.split(':')[0], int(d.split(':')[1]), '', 'message box outside the message service (allowlist: tools/messages/allowlist.txt)')

errors = sum(1 for x in findings if x[0] == 'error')
warnings = len(findings) - errors
summary = '%d strings, %d distinct words, %d catalog messages: %d errors, %d warnings, %d direct message box calls' % (len(strings), len(words), len(catalog_ids), errors, warnings, len(direct))
print(summary)
by_rule = defaultdict(int)
for x in findings: by_rule[(x[0], x[1])] += 1
for k in sorted(by_rule): print('  %-8s %-12s %d' % (k[0], k[1], by_rule[k]))
if report:
    with open(report, 'w', encoding='utf-8') as o:
        o.write('# Message check\n\n' + summary + '\n\n| Level | Rule | Location | Text | Detail |\n|---|---|---|---|---|\n')
        for lv, rule, f, line, t, d in sorted(findings, key=lambda x: (x[0] != 'error', x[1], x[2], x[3])):
            o.write('| %s | %s | %s:%d | %s | %s |\n' % (lv, rule, f, line, t.replace('|', '\\|')[:160], d.replace('|', '\\|')))
sys.exit(1 if strict and errors else 0)
