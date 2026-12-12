"""
Migrates the legacy hard-coded syntax tables of VinaText into the configuration-driven
syntax system (Packages/syntax). Safe to re-run: generated files are overwritten, user
files (AppData/syntax/user) are never touched.

Inputs  : src/EditorCommonDef.h, src/EditorLexerDark.cpp, src/EditorColorDark.h,
          src/EditorColorLight.h, include/scintilla/SciLexer.h
          optional: legacy_styles_light.json (styles captured from the running legacy engine,
          used to validate the migration and to copy bold/italic/underline flags exactly)
Outputs : <out>/languages/*.json, <out>/themes/*.json, <out>/lexer-styles.json, <out>/samples/*

usage: python migrate_legacy.py <repo root> <capture json or -> <out dir> [<out dir> ...]
"""
import json, os, re, sys

ROOT = sys.argv[1]
CAPTURE = sys.argv[2]
OUTS = sys.argv[3:]

def read(rel):
    return open(os.path.join(ROOT, rel), encoding='utf-8', errors='replace').read()

def c_unescape(s):
    return bytes(s, 'utf-8').decode('unicode_escape').encode('latin-1').decode('utf-8', errors='replace')

# ---------------------------------------------------------------------------------------
# Scintilla style constants
sci = {}
for m in re.finditer(r'#define\s+(SCE_\w+)\s+(-?\d+)', read('include/scintilla/SciLexer.h')):
    sci[m.group(1)] = int(m.group(2))

# ---------------------------------------------------------------------------------------
# legacy language table (extensions <-> legacy key)
common = read('src/EditorCommonDef.h')
ext_block = re.search(r'arrLangExtensions\[\]\s*=\s*\{(.*?)\n\s*0,', common, re.S).group(1)
exts = re.findall(r'_T\("([^"]*)"\)', ext_block)
name_block = re.search(r'arrLexerNames\[\]\s*=\s*\{(.*?)\n\s*0,', common, re.S).group(1)
legacy_keys = re.findall(r'"([^"]*)"', name_block)
legacy_ext = dict(zip(legacy_keys, exts))
legacy_ext['makefile'] = ''

# ---------------------------------------------------------------------------------------
# legacy init functions
lexer_src = read('src/EditorLexerDark.cpp')
key_to_init = dict(re.findall(r'czLexer == "(\w+)"\)\s*\n\s*(Init_\w+_Editor)', lexer_src))
inits = {}
for m in re.finditer(r'void EditorLexerDark::(Init_\w+_Editor)\([^)]*\)\s*\{(.*?)\n\}', lexer_src, re.S):
    body = m.group(2)
    lx = re.search(r'SetLexer\("([^"]+)"\)', body)
    kws = re.findall(r'SetKeywords\(EditorColorDark::(\w+)(?:\s*,\s*(\d+))?\)', body)
    table = re.search(r'EditorColorDark::(g_rgb_Syntax_\w+)\[', body)
    strs = re.search(r'EditorColorDark::g_str_(\w+?)_language', body)
    inits[m.group(1)] = {
        'lexer': lx.group(1) if lx else 'null',
        'keywords': [(k, int(i) if i else 0) for k, i in kws],
        'table': table.group(1) if table else None,
        'strprefix': strs.group(1) if strs else None,
    }

# ---------------------------------------------------------------------------------------
# legacy color headers
def parse_colors(rel):
    src = read(rel)
    colors = {m.group(1): (int(m.group(2)), int(m.group(3)), int(m.group(4)))
              for m in re.finditer(r'const COLORREF (\w+)\s*=\s*RGB\((\d+),\s*(\d+),\s*(\d+)\)', src)}
    tables = {}
    for m in re.finditer(r'static SScintillaColors (g_rgb_Syntax_\w+)\[\]\s*=\s*\{(.*?)\};', src, re.S):
        entries = []
        for e in re.finditer(r'\{\s*(-?\w+)\s*,\s*(\w+)\s*\}', m.group(2)):
            sid = e.group(1)
            sid = int(sid) if re.match(r'-?\d+$', sid) else sci.get(sid)
            if sid is None or sid < 0:
                continue
            entries.append((sid, e.group(2)))
        tables[m.group(1)] = entries
    strings = {m.group(1): c_unescape(m.group(2)) for m in re.finditer(r'static CString (g_str_\w+)\s*=\s*_T\("((?:[^"\\]|\\.)*)"\)', src)}
    keywords = {}
    for m in re.finditer(r'static const char\*\s+(\w+)\s*=\s*((?:\s*"(?:[^"\\]|\\.)*")+)\s*;', src):
        keywords[m.group(1)] = ' '.join(''.join(c_unescape(x) for x in re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(2))).split())
    return colors, tables, strings, keywords

dark_colors, dark_tables, dark_strings, dark_keywords = parse_colors('src/EditorColorDark.h')
light_colors, light_tables, light_strings, light_keywords = parse_colors('src/EditorColorLight.h')

def hexcolor(rgb):
    return '#%02X%02X%02X' % rgb

def colorref_to_hex(v):
    v = int(v)
    return '#%02X%02X%02X' % (v & 0xFF, (v >> 8) & 0xFF, (v >> 16) & 0xFF)

capture = json.load(open(CAPTURE, encoding='utf-8-sig')) if CAPTURE != '-' else {}

# ---------------------------------------------------------------------------------------
# legacy key -> new language identity
IDENTITY = {
    'python': ('python', 'Python', 'Scripting'), 'cpp': ('cpp', 'C++', 'Systems'), 'ada': ('ada', 'Ada', 'Systems'),
    'asm': ('asm', 'Assembly', 'Systems'), 'inno': ('innosetup', 'Inno Setup', 'Build'), 'bash': ('shellscript', 'Shell Script (Bash)', 'Scripting'),
    'batch': ('bat', 'Windows Batch', 'Scripting'), 'c': ('c', 'C', 'Systems'), 'cmake': ('cmake', 'CMake', 'Build'),
    'cs': ('csharp', 'C#', 'Systems'), 'css': ('css', 'CSS', 'Web'), 'erlang': ('erlang', 'Erlang', 'Functional'),
    'fortran': ('fortran', 'Fortran', 'Systems'), 'hypertext': ('html', 'HTML', 'Web'), 'java': ('java', 'Java', 'Systems'),
    'javascript': ('javascript', 'JavaScript', 'Scripting'), 'typescript': ('typescript', 'TypeScript', 'Scripting'),
    'lua': ('lua', 'Lua', 'Scripting'), 'matlab': ('matlab', 'MATLAB', 'Scientific'), 'pascal': ('pascal', 'Pascal', 'Systems'),
    'perl': ('perl', 'Perl', 'Scripting'), 'phpscript': ('php', 'PHP', 'Web'), 'powershell': ('powershell', 'PowerShell', 'Scripting'),
    'ruby': ('ruby', 'Ruby', 'Scripting'), 'rust': ('rust', 'Rust', 'Systems'), 'sql': ('sql', 'SQL', 'Database'),
    'tcl': ('tcl', 'Tcl', 'Scripting'), 'vb': ('vb', 'Visual Basic', 'Systems'), 'verilog': ('verilog', 'Verilog', 'Hardware'),
    'vhdl': ('vhdl', 'VHDL', 'Hardware'), 'xml': ('xml', 'XML', 'Web'), 'kix': ('json', 'JSON', 'Data'),
    'golang': ('go', 'Go', 'Systems'), 'markdown': ('markdown', 'Markdown', 'Markup'), 'protobuf': ('proto', 'Protocol Buffers', 'Data'),
    'r': ('r', 'R', 'Scientific'), 'FLEXlm': ('flexlm', 'FlexLM License', 'Other'), 'Resource': ('rc', 'Windows Resource Script', 'Build'),
    'autoit': ('autoit', 'AutoIt', 'Scripting'), 'freebasic': ('freebasic', 'FreeBASIC', 'Systems'), 'vcxproj': ('msbuild', 'MSBuild Project', 'Build'),
    'makefile': ('makefile', 'Makefile', 'Build'), 'plaintext': ('plaintext', 'Plain Text', 'Other'),
}
# legacy lexer choices that are an approximation of the language (keyword set of the language on another lexer)
APPROXIMATE_LEGACY = {'innosetup': 'Uses the assembler lexer (legacy choice); Lexilla has a native "inno" lexer',
                      'flexlm': 'Uses the Python lexer', 'msbuild': 'Uses the C++ lexer, use XML for full support',
                      'go': None, 'json': None}

LINE_COMMENTS = {'python': '#', 'shellscript': '#', 'bat': 'REM', 'cmake': '#', 'perl': '#', 'ruby': '#', 'r': '#', 'tcl': '#',
                 'powershell': '#', 'sql': '--', 'lua': '--', 'ada': '--', 'vhdl': '--', 'matlab': '%', 'erlang': '%',
                 'vb': "'", 'freebasic': "'", 'asm': ';', 'innosetup': ';', 'autoit': ';', 'makefile': '#', 'fortran': '!'}
BRACKETS_DEFAULT = [['{', '}'], ['[', ']'], ['(', ')']]
QUOTES = [['"', '"'], ["'", "'"]]

languages = {}
legacy_styles = {'dark': {}, 'light': {}}
validation = []
for key in legacy_keys + ['makefile']:
    ident = IDENTITY.get(key)
    if not ident:
        print('WARN: no identity for legacy key', key); continue
    lid, display, category = ident
    init = inits.get(key_to_init.get(key, ''), None)
    if key == 'plaintext' or init is None:
        init = {'lexer': 'null', 'keywords': [], 'table': None, 'strprefix': None}
    lang = {
        'schemaVersion': 1, 'id': lid, 'displayName': display, 'aliases': [lid, key] if key != lid else [lid],
        'category': category, 'description': display + ' (migrated from the legacy VinaText syntax tables)',
        'legacyKey': key,
        'lexer': {'provider': 'lexilla' if init['lexer'] != 'null' else 'none', 'name': init['lexer']},
        'supportLevel': 'native',
        'extensions': ['.' + e for e in legacy_ext.get(key, '').split('|') if e],
        'filenames': [], 'filenamePatterns': [], 'firstLine': [], 'priority': 50,
        'keywords': {}, 'properties': {},
        'comments': {}, 'brackets': BRACKETS_DEFAULT, 'autoClosingPairs': BRACKETS_DEFAULT + QUOTES,
        'surroundingPairs': BRACKETS_DEFAULT + QUOTES,
        'editor': {}, 'folding': {'enabled': True}, 'previewFile': None,
    }
    if lid in APPROXIMATE_LEGACY and APPROXIMATE_LEGACY[lid]:
        lang['supportLevel'] = 'approximate'
        lang['supportNote'] = APPROXIMATE_LEGACY[lid]
    if init['lexer'] == 'null':
        lang['supportLevel'] = 'plain'
    for var, idx in init['keywords']:
        if var in dark_keywords:
            lang['keywords'][str(idx)] = dark_keywords[var]
        else:
            print('WARN: keyword var not found', var)
    p = init['strprefix']
    if p:
        cl = dark_strings.get('g_str_%s_commentline' % p, '').strip()
        cs = dark_strings.get('g_str_%s_commentStart' % p, '').strip()
        ce = dark_strings.get('g_str_%s_commentEnd' % p, '').strip()
        if cl: lang['comments']['lineComment'] = cl
        if cs and ce: lang['comments']['blockComment'] = [cs, ce]
    if 'lineComment' not in lang['comments'] and lid in LINE_COMMENTS:
        lang['comments']['lineComment'] = LINE_COMMENTS[lid]
    if key == 'makefile':
        lang['filenames'] = ['Makefile', 'makefile', 'GNUmakefile']
        lang['extensions'] = ['.mk', '.mak']
    if key == 'cmake':
        lang['filenames'] = ['CMakeLists.txt']
    languages[lid] = lang

    # exact legacy styles
    table = init['table']
    cap = capture.get(key, {}).get('styles', {})
    for variant, tables, colors in (('dark', dark_tables, dark_colors), ('light', light_tables, light_colors)):
        styles = {}
        if table and table in tables:
            for sid, cname in tables[table]:
                if cname not in colors:
                    print('WARN: color', cname, 'missing in', variant); continue
                st = {'foreground': hexcolor(colors[cname])}
                c = cap.get(str(sid))
                if c:
                    if int(c['bold']): st['bold'] = True
                    if int(c['italic']): st['italic'] = True
                    if int(c['underline']): st['underline'] = True
                    if variant == 'light' and colorref_to_hex(c['fore']) != st['foreground']:
                        validation.append('%s style %d: table %s, legacy engine %s' % (key, sid, st['foreground'], colorref_to_hex(c['fore'])))
                styles[str(sid)] = st
        if variant == 'light':
            for sid, c in cap.items():
                if sid not in styles:
                    validation.append('%s style %s: set by legacy engine but not in table (fore %s)' % (key, sid, colorref_to_hex(c['fore'])))
        if styles:
            legacy_styles[variant][lid] = styles

print('legacy languages:', len(languages))
print('validation against the running legacy engine (light):', 'OK' if not validation else '%d differences' % len(validation))
for v in validation[:40]:
    print('   ', v)

# ---------------------------------------------------------------------------------------
# additional catalog languages: lexer provider and support level are explicit.
# native      = a Lexilla lexer made for this language
# shared      = the language family lexer (e.g. LexCPP for C-like languages) with the language keywords
# approximate = a lexer of a related language, highlighting is partial
# plain       = no lexer provider yet (plain text, file detection still works)
K = {
 'kotlin': 'abstract actual annotation as break by catch class companion const constructor continue crossinline data delegate do dynamic else enum expect external false field file final finally for fun get if import in infix init inline inner interface internal is lateinit noinline null object open operator out override package param private property protected public receiver reified return sealed set setparam super suspend tailrec this throw true try typealias typeof val var vararg when where while',
 'swift': 'associatedtype class deinit enum extension fileprivate func import init inout internal let open operator private precedencegroup protocol public rethrows static struct subscript typealias var break case catch continue default defer do else fallthrough for guard if in repeat return throw switch where while Any as await false is nil self Self super throws true try async actor some',
 'dart': 'abstract as assert async await base break case catch class const continue covariant default deferred do dynamic else enum export extends extension external factory false final finally for Function get hide if implements import in interface is late library mixin new null on operator part required rethrow return sealed set show static super switch sync this throw true try typedef var void when while with yield',
 'scala': 'abstract case catch class def do else enum export extends false final finally for forSome given if implicit import lazy match new null object override package private protected return sealed super then this throw trait true try type val var while with yield using',
 'zig': 'addrspace align allowzero and anyframe anytype asm async await break callconv catch comptime const continue defer else enum errdefer error export extern fn for if inline linksection noalias noinline nosuspend opaque or orelse packed pub resume return struct suspend switch test threadlocal try union unreachable usingnamespace var volatile while true false null undefined',
 'objc': 'auto break case char const continue default do double else enum extern float for goto if inline int long register restrict return short signed sizeof static struct switch typedef union unsigned void volatile while id self super nil Nil YES NO BOOL SEL IMP Class instancetype nonatomic atomic strong weak copy assign readonly readwrite',
 'groovy': 'abstract as assert boolean break byte case catch char class const continue def default do double else enum extends false final finally float for goto if implements import in instanceof int interface long native new null package private protected public return short static strictfp super switch synchronized this threadsafe throw throws trait transient true try var void volatile while',
 'solidity': 'abstract address anonymous as assembly bool break byte bytes calldata catch constant constructor continue contract delete do else emit enum event external fallback false for function if immutable import indexed interface internal is library mapping memory modifier new override payable pragma private public pure receive return returns revert storage string struct true try type uint int unchecked using view virtual while',
 'glsl': 'attribute const uniform varying buffer shared coherent volatile restrict readonly writeonly layout centroid flat smooth noperspective patch sample break continue do for while switch case default if else subroutine in out inout float double int void bool true false invariant precise discard return mat2 mat3 mat4 vec2 vec3 vec4 ivec2 ivec3 ivec4 bvec2 bvec3 bvec4 uint uvec2 uvec3 uvec4 sampler2D sampler3D samplerCube struct precision highp mediump lowp',
 'hlsl': 'AppendStructuredBuffer asm bool break Buffer ByteAddressBuffer case cbuffer centroid class column_major compile const continue default discard do double else export extern false float float2 float3 float4 float4x4 for groupshared half if in inline inout int int2 int3 int4 interface line linear matrix min16float namespace nointerpolation noperspective out packoffset pass precise register return row_major RWBuffer RWTexture2D sample sampler SamplerState shared snorm static string struct switch tbuffer technique Texture2D Texture3D TextureCube true typedef uint uniform unorm unsigned vector void volatile while',
 'cuda': '__global__ __device__ __host__ __shared__ __constant__ __managed__ __restrict__ __syncthreads threadIdx blockIdx blockDim gridDim warpSize dim3 auto break case char const continue default do double else enum extern float for goto if inline int long register return short signed sizeof static struct switch typedef union unsigned void volatile while class namespace template typename public private protected virtual new delete this true false nullptr',
 'opencl': '__kernel kernel __global global __local local __constant constant __private private read_only write_only auto break case char const continue default do double else enum extern float for goto half if inline int long return short signed sizeof static struct switch typedef union unsigned void volatile while float2 float4 int2 int4 uint size_t',
 'starlark': 'and as assert break class continue def del elif else except False finally for from global if import in is lambda load None nonlocal not or pass raise return True try while with yield',
}
C_COMMENTS = {'lineComment': '//', 'blockComment': ['/*', '*/']}
HASH = {'lineComment': '#'}
CATALOG = [
 # id, display, category, provider lexer, level, extensions, filenames, comments, keywords key, extra
 ('cpp', None, None, None, None, ['.cpp', '.cc', '.cxx', '.c++', '.hpp', '.hh', '.hxx', '.h++', '.inl', '.ipp', '.h'], [], None, None, {}),
 ('kotlin', 'Kotlin', 'Systems', 'cpp', 'shared', ['.kt', '.kts'], [], C_COMMENTS, 'kotlin', {}),
 ('swift', 'Swift', 'Systems', 'cpp', 'shared', ['.swift'], [], C_COMMENTS, 'swift', {}),
 ('objective-c', 'Objective-C', 'Systems', 'cpp', 'shared', ['.m'], [], C_COMMENTS, 'objc', {'priority': 40}),
 ('objective-cpp', 'Objective-C++', 'Systems', 'cpp', 'shared', ['.mm'], [], C_COMMENTS, 'objc', {}),
 ('d', 'D', 'Systems', 'd', 'native', ['.d', '.di'], [], C_COMMENTS, None, {}),
 ('zig', 'Zig', 'Systems', 'cpp', 'shared', ['.zig'], [], {'lineComment': '//'}, 'zig', {}),
 ('nim', 'Nim', 'Systems', 'nim', 'native', ['.nim', '.nims', '.nimble'], [], HASH, None, {}),
 ('delphi', 'Delphi', 'Systems', 'pascal', 'native', ['.dpr', '.dpk', '.dfm'], [], {'lineComment': '//', 'blockComment': ['{', '}']}, None, {}),
 ('cobol', 'COBOL', 'Systems', 'COBOL', 'native', ['.cob', '.cbl', '.cpy'], [], {'lineComment': '*>'}, None, {}),
 ('fsharp', 'F#', 'Functional', 'fsharp', 'native', ['.fs', '.fsi', '.fsx'], [], {'lineComment': '//', 'blockComment': ['(*', '*)']}, None, {}),
 ('scala', 'Scala', 'Functional', 'cpp', 'shared', ['.scala', '.sc'], [], C_COMMENTS, 'scala', {}),
 ('dart', 'Dart', 'Systems', 'cpp', 'shared', ['.dart'], [], C_COMMENTS, 'dart', {}),
 ('haskell', 'Haskell', 'Functional', 'haskell', 'native', ['.hs', '.lhs'], [], {'lineComment': '--', 'blockComment': ['{-', '-}']}, None, {}),
 ('ocaml', 'OCaml', 'Functional', 'caml', 'native', ['.ml', '.mli'], [], {'blockComment': ['(*', '*)']}, None, {}),
 ('elixir', 'Elixir', 'Functional', None, 'plain', ['.ex', '.exs'], [], HASH, None, {}),
 ('lisp', 'Lisp', 'Functional', 'lisp', 'native', ['.lisp', '.lsp', '.cl', '.el'], [], {'lineComment': ';'}, None, {}),
 ('scheme', 'Scheme', 'Functional', 'lisp', 'shared', ['.scm', '.ss', '.rkt'], [], {'lineComment': ';'}, None, {}),
 ('clojure', 'Clojure', 'Functional', 'lisp', 'shared', ['.clj', '.cljs', '.cljc', '.edn'], [], {'lineComment': ';'}, None, {}),
 ('julia', 'Julia', 'Scientific', 'julia', 'native', ['.jl'], [], HASH, None, {}),
 ('groovy', 'Groovy', 'Systems', 'cpp', 'shared', ['.groovy', '.gvy'], [], C_COMMENTS, 'groovy', {}),
 ('solidity', 'Solidity', 'Systems', 'cpp', 'shared', ['.sol'], [], C_COMMENTS, 'solidity', {}),
 ('javascriptreact', 'JavaScript React (JSX)', 'Web', 'cpp', 'approximate', ['.jsx'], [], C_COMMENTS, None, {'supportNote': 'C-like lexer: embedded JSX markup is not tokenized as XML'}),
 ('typescriptreact', 'TypeScript React (TSX)', 'Web', 'cpp', 'approximate', ['.tsx'], [], C_COMMENTS, None, {'supportNote': 'C-like lexer: embedded JSX markup is not tokenized as XML'}),
 ('zsh', 'Zsh', 'Scripting', 'bash', 'shared', ['.zsh'], ['.zshrc', '.zprofile', '.zshenv'], HASH, None, {}),
 ('fish', 'Fish', 'Scripting', 'bash', 'approximate', ['.fish'], [], HASH, None, {}),
 ('autohotkey', 'AutoHotkey', 'Scripting', None, 'plain', ['.ahk'], [], {'lineComment': ';'}, None, {}),
 ('xhtml', 'XHTML', 'Web', 'hypertext', 'native', ['.xhtml'], [], {'blockComment': ['<!--', '-->']}, None, {}),
 ('scss', 'SCSS', 'Web', 'css', 'shared', ['.scss'], [], C_COMMENTS, None, {'properties': {'lexer.css.scss.language': '1'}}),
 ('less', 'Less', 'Web', 'css', 'shared', ['.less'], [], C_COMMENTS, None, {'properties': {'lexer.css.less.language': '1'}}),
 ('sass', 'Sass', 'Web', None, 'plain', ['.sass'], [], {'lineComment': '//'}, None, {}),
 ('vue', 'Vue', 'Web', 'hypertext', 'approximate', ['.vue'], [], {'blockComment': ['<!--', '-->']}, None, {'supportNote': 'HTML lexer: <script> is tokenized as JavaScript, TypeScript and template syntax are not'}),
 ('svelte', 'Svelte', 'Web', 'hypertext', 'approximate', ['.svelte'], [], {'blockComment': ['<!--', '-->']}, None, {}),
 ('razor', 'Razor', 'Web', 'hypertext', 'approximate', ['.cshtml', '.razor'], [], {'blockComment': ['@*', '*@']}, None, {}),
 ('asp', 'ASP', 'Web', 'hypertext', 'native', ['.asp', '.aspx', '.ascx', '.asa'], [], {'blockComment': ['<!--', '-->']}, None, {}),
 ('jsp', 'JSP', 'Web', 'hypertext', 'native', ['.jsp', '.jspf'], [], {'blockComment': ['<%--', '--%>']}, None, {}),
 ('restructuredtext', 'reStructuredText', 'Markup', None, 'plain', ['.rst'], [], {}, None, {}),
 ('asciidoc', 'AsciiDoc', 'Markup', 'asciidoc', 'native', ['.adoc', '.asciidoc'], [], {'lineComment': '//'}, None, {}),
 ('latex', 'LaTeX', 'Markup', 'latex', 'native', ['.tex', '.sty', '.cls', '.ltx'], [], {'lineComment': '%'}, None, {}),
 ('jsonc', 'JSON with Comments', 'Data', 'json', 'native', ['.jsonc'], ['tsconfig.json', 'jsconfig.json', '.eslintrc.json', 'settings.json', 'launch.json', 'tasks.json'], C_COMMENTS, None, {'properties': {'lexer.json.allow.comments': '1'}, 'priority': 60}),
 ('jsonl', 'JSON Lines', 'Data', 'json', 'native', ['.jsonl', '.ndjson'], [], {}, None, {}),
 ('yaml', 'YAML', 'Data', 'yaml', 'native', ['.yaml', '.yml'], ['.clang-format', '.clang-tidy'], HASH, None, {}),
 ('toml', 'TOML', 'Data', 'toml', 'native', ['.toml'], ['Cargo.lock', 'Pipfile'], HASH, None, {'fallbackLexer': 'props'}),
 ('ini', 'INI', 'Data', 'props', 'native', ['.ini', '.cfg', '.inf', '.reg'], [], {'lineComment': ';'}, None, {}),
 ('properties', 'Properties', 'Data', 'props', 'native', ['.properties'], [], HASH, None, {}),
 ('csv', 'CSV', 'Data', None, 'plain', ['.csv'], [], {}, None, {}),
 ('tsv', 'TSV', 'Data', None, 'plain', ['.tsv', '.tab'], [], {}, None, {}),
 ('graphql', 'GraphQL', 'Data', None, 'plain', ['.graphql', '.gql'], [], HASH, None, {}),
 ('apacheconf', 'Apache Configuration', 'Config', 'conf', 'native', ['.htaccess', '.conf'], ['.htaccess', 'httpd.conf', 'apache2.conf'], HASH, None, {}),
 ('nginx', 'Nginx Configuration', 'Config', None, 'plain', [], ['nginx.conf'], HASH, None, {}),
 ('editorconfig', 'EditorConfig', 'Config', 'props', 'native', [], ['.editorconfig'], {'lineComment': '#'}, None, {}),
 ('gitconfig', 'Git Configuration', 'Config', 'props', 'native', [], ['.gitconfig', '.gitmodules', 'config'], HASH, None, {'filenamePatterns': ['*/.git/config']}),
 ('ignore', 'Ignore File', 'Config', 'props', 'approximate', [], ['.gitignore', '.dockerignore', '.npmignore', '.hgignore', '.gitattributes'], HASH, None, {}),
 ('dotenv', 'Environment File', 'Config', 'props', 'approximate', ['.env'], ['.env', '.env.local', '.env.development', '.env.production'], HASH, None, {'filenamePatterns': ['.env.*']}),
 ('mysql', 'MySQL', 'Database', 'mysql', 'native', [], [], {'lineComment': '--', 'blockComment': ['/*', '*/']}, None, {}),
 ('pgsql', 'PostgreSQL', 'Database', 'sql', 'shared', ['.pgsql', '.psql'], [], {'lineComment': '--', 'blockComment': ['/*', '*/']}, None, {}),
 ('sqlite', 'SQLite', 'Database', 'sql', 'shared', [], [], {'lineComment': '--', 'blockComment': ['/*', '*/']}, None, {}),
 ('tsql', 'T-SQL', 'Database', 'mssql', 'native', ['.tsql'], [], {'lineComment': '--', 'blockComment': ['/*', '*/']}, None, {}),
 ('plsql', 'PL/SQL', 'Database', 'sql', 'shared', ['.pls', '.plsql', '.pck', '.pkb', '.pks'], [], {'lineComment': '--', 'blockComment': ['/*', '*/']}, None, {}),
 ('ninja', 'Ninja', 'Build', None, 'plain', ['.ninja'], ['build.ninja'], HASH, None, {}),
 ('meson', 'Meson', 'Build', None, 'plain', [], ['meson.build', 'meson_options.txt'], HASH, None, {}),
 ('dockerfile', 'Dockerfile', 'Build', 'bash', 'approximate', ['.dockerfile'], ['Dockerfile', 'Containerfile'], HASH, None, {'filenamePatterns': ['Dockerfile.*', '*.Dockerfile']}),
 ('dockercompose', 'Docker Compose', 'Build', 'yaml', 'native', [], ['docker-compose.yml', 'docker-compose.yaml', 'compose.yml', 'compose.yaml'], HASH, None, {'priority': 70}),
 ('terraform', 'Terraform', 'Build', None, 'plain', ['.tf', '.tfvars'], [], {'lineComment': '#', 'blockComment': ['/*', '*/']}, None, {}),
 ('hcl', 'HCL', 'Build', None, 'plain', ['.hcl'], [], {'lineComment': '#', 'blockComment': ['/*', '*/']}, None, {}),
 ('bazel', 'Bazel / Starlark', 'Build', 'python', 'approximate', ['.bzl', '.bazel', '.star'], ['BUILD', 'BUILD.bazel', 'WORKSPACE', 'WORKSPACE.bazel', 'MODULE.bazel'], HASH, 'starlark', {}),
 ('gradle', 'Gradle', 'Build', 'cpp', 'shared', ['.gradle'], [], C_COMMENTS, 'groovy', {}),
 ('jenkinsfile', 'Jenkinsfile', 'Build', 'cpp', 'shared', [], ['Jenkinsfile'], C_COMMENTS, 'groovy', {'filenamePatterns': ['Jenkinsfile.*', '*.jenkinsfile']}),
 ('glsl', 'GLSL', 'Graphics', 'cpp', 'shared', ['.glsl', '.vert', '.frag', '.geom', '.comp', '.tesc', '.tese'], [], C_COMMENTS, 'glsl', {}),
 ('hlsl', 'HLSL', 'Graphics', 'cpp', 'shared', ['.hlsl', '.fx', '.fxh', '.hlsli'], [], C_COMMENTS, 'hlsl', {}),
 ('cuda', 'CUDA', 'Graphics', 'cpp', 'shared', ['.cu', '.cuh'], [], C_COMMENTS, 'cuda', {}),
 ('opencl', 'OpenCL', 'Graphics', 'cpp', 'shared', ['.cl'], [], C_COMMENTS, 'opencl', {'priority': 40}),
 ('systemverilog', 'SystemVerilog', 'Hardware', 'verilog', 'native', ['.sv', '.svh'], [], C_COMMENTS, None, {}),
 ('diff', 'Diff', 'Other', 'diff', 'native', ['.diff', '.patch', '.rej'], [], {}, None, {}),
 ('log', 'Log', 'Other', 'errorlist', 'approximate', ['.log'], [], {}, None, {'supportNote': 'Error list lexer: highlights compiler/tool error lines'}),
 ('git-commit', 'Git Commit Message', 'Other', None, 'plain', [], ['COMMIT_EDITMSG', 'MERGE_MSG', 'TAG_EDITMSG'], HASH, None, {}),
 ('git-rebase', 'Git Rebase', 'Other', None, 'plain', [], ['git-rebase-todo'], HASH, None, {}),
 ('regex', 'Regular Expression', 'Other', None, 'plain', ['.regex'], [], {}, None, {}),
 ('nsis', 'NSIS', 'Build', 'nsis', 'native', ['.nsi', '.nsh'], [], {'lineComment': ';', 'blockComment': ['/*', '*/']}, None, {}),
 ('coffeescript', 'CoffeeScript', 'Scripting', 'coffeescript', 'native', ['.coffee'], [], HASH, None, {}),
 ('raku', 'Raku', 'Scripting', 'raku', 'native', ['.raku', '.rakumod', '.p6', '.pm6'], [], HASH, None, {}),
 ('smalltalk', 'Smalltalk', 'Systems', 'smalltalk', 'native', ['.st'], [], {}, None, {}),
 ('registry', 'Windows Registry', 'Config', 'registry', 'native', [], [], {'lineComment': ';'}, None, {'priority': 60, 'extensionsOverride': ['.reg']}),
 ('bibtex', 'BibTeX', 'Markup', 'bibtex', 'native', ['.bib'], [], {'lineComment': '%'}, None, {}),
 ('po', 'Gettext PO', 'Other', 'po', 'native', ['.po', '.pot'], [], HASH, None, {}),
 ('gdscript', 'GDScript', 'Scripting', 'gdscript', 'native', ['.gd'], [], HASH, None, {}),
]
for (lid, display, category, lexer, level, extensions, filenames, comments, kw, extra) in CATALOG:
    if lid in languages:  # extend a migrated language
        lang = languages[lid]
        for e in extensions:
            if e not in lang['extensions']:
                lang['extensions'].append(e)
        continue
    lang = {
        'schemaVersion': 1, 'id': lid, 'displayName': display, 'aliases': [lid], 'category': category,
        'description': display, 'lexer': {'provider': 'lexilla' if lexer else 'none', 'name': lexer or 'null'},
        'supportLevel': level, 'extensions': extensions, 'filenames': filenames, 'filenamePatterns': [],
        'firstLine': [], 'priority': 50, 'keywords': {'0': K[kw]} if kw else {}, 'properties': {},
        'comments': comments or {}, 'brackets': BRACKETS_DEFAULT, 'autoClosingPairs': BRACKETS_DEFAULT + QUOTES,
        'surroundingPairs': BRACKETS_DEFAULT + QUOTES, 'editor': {}, 'folding': {'enabled': True}, 'previewFile': None,
    }
    for k2, v2 in extra.items():
        if k2 == 'extensionsOverride':
            lang['extensions'] = v2
        else:
            lang[k2] = v2
    if level == 'shared' and 'supportNote' not in lang:
        lang['supportNote'] = 'Uses the "%s" lexer with the keywords of %s' % (lexer, display)
    if level == 'plain' and 'supportNote' not in lang:
        lang['supportNote'] = 'No lexer provider available yet: file detection and editor settings only'
    languages[lid] = lang

# ambiguous / extra detection rules on migrated languages
languages['c']['priority'] = 40                         # .h stays C++ unless the user decides otherwise
languages['cpp']['priority'] = 50
languages['c']['extensions'] = ['.c', '.h']
languages['matlab']['priority'] = 45                    # .m: MATLAB (45) vs Objective-C (40)
languages['pascal']['priority'] = 45                    # .inc
languages['shellscript']['extensions'] += ['.bash', '.ksh']
languages['shellscript']['filenames'] = ['.bashrc', '.bash_profile', '.bash_logout', '.profile', 'PKGBUILD']
languages['shellscript']['firstLine'] = ['^#!.*\\b(bash|sh|ksh|dash)\\b']
languages['python']['firstLine'] = ['^#!.*\\bpython[0-9.]*\\b']
languages['python']['filenames'] = ['SConstruct', 'SConscript']
languages['perl']['firstLine'] = ['^#!.*\\bperl\\b']
languages['ruby']['firstLine'] = ['^#!.*\\bruby\\b']
languages['ruby']['filenames'] = ['Rakefile', 'Gemfile', 'Podfile', 'Vagrantfile']
languages['php']['firstLine'] = ['^<\\?php', '^#!.*\\bphp\\b']
languages['xml']['firstLine'] = ['^<\\?xml']
languages['javascript']['firstLine'] = ['^#!.*\\bnode\\b']
languages['javascript']['extensions'] = ['.js', '.mjs', '.cjs']
languages['typescript']['extensions'] = ['.ts', '.mts', '.cts']
languages['powershell']['extensions'] += ['.psd1']
languages['vb']['extensions'] += ['.vba']
languages['sql']['priority'] = 50
for lid, lang in languages.items():
    lang['editor'].setdefault('tabSize', 2 if lid in ('yaml', 'dockercompose', 'json', 'jsonc', 'html', 'xml', 'css', 'scss', 'less', 'vue', 'svelte', 'markdown') else 4)
    if lid in ('yaml', 'dockercompose', 'python', 'fsharp', 'haskell', 'nim', 'coffeescript', 'gdscript', 'bazel'):
        lang['editor']['insertSpaces'] = True
    if lid in ('makefile',):
        lang['editor']['insertSpaces'] = False
    if lid in ('python', 'yaml', 'nim', 'coffeescript', 'fsharp', 'haskell', 'gdscript', 'bazel'):
        lang['folding']['method'] = 'indentation'
    if lid in ('xml', 'html', 'xhtml', 'asp', 'jsp', 'vue', 'svelte', 'razor', 'msbuild', 'php'):
        lang['brackets'] = BRACKETS_DEFAULT + [['<', '>']]

# ---------------------------------------------------------------------------------------
# lexer style names (SciLexer.h) for lexers without Lexilla style metadata
PREFIX = {
 'cpp': 'SCE_C_', 'python': 'SCE_P_', 'hypertext': 'SCE_H_', 'xml': 'SCE_H_', 'phpscript': 'SCE_HPHP_', 'perl': 'SCE_PL_',
 'ruby': 'SCE_RB_', 'vb': 'SCE_B_', 'vbscript': 'SCE_B_', 'freebasic': 'SCE_B_', 'purebasic': 'SCE_B_', 'blitzbasic': 'SCE_B_', 'powerbasic': 'SCE_B_',
 'props': 'SCE_PROPS_', 'latex': 'SCE_L_', 'lua': 'SCE_LUA_', 'errorlist': 'SCE_ERR_', 'batch': 'SCE_BAT_', 'makefile': 'SCE_MAKE_',
 'diff': 'SCE_DIFF_', 'conf': 'SCE_CONF_', 'ada': 'SCE_ADA_', 'lisp': 'SCE_LISP_', 'matlab': 'SCE_MATLAB_', 'octave': 'SCE_MATLAB_',
 'asm': 'SCE_ASM_', 'as': 'SCE_ASM_', 'fortran': 'SCE_F_', 'f77': 'SCE_F_', 'css': 'SCE_CSS_', 'nsis': 'SCE_NSIS_', 'yaml': 'SCE_YAML_',
 'tex': 'SCE_TEX_', 'erlang': 'SCE_ERLANG_', 'mssql': 'SCE_MSSQL_', 'verilog': 'SCE_V_', 'kix': 'SCE_KIX_', 'au3': 'SCE_AU3_',
 'bash': 'SCE_SH_', 'vhdl': 'SCE_VHDL_', 'caml': 'SCE_CAML_', 'haskell': 'SCE_HA_', 'sql': 'SCE_SQL_', 'smalltalk': 'SCE_ST_',
 'inno': 'SCE_INNO_', 'cmake': 'SCE_CMAKE_', 'r': 'SCE_R_', 'powershell': 'SCE_POWERSHELL_', 'mysql': 'SCE_MYSQL_', 'po': 'SCE_PO_',
 'pascal': 'SCE_PAS_', 'markdown': 'SCE_MARKDOWN_', 'coffeescript': 'SCE_COFFEESCRIPT_', 'tcl': 'SCE_TCL_', 'rust': 'SCE_RUST_',
 'registry': 'SCE_REG_', 'bibtex': 'SCE_BIBTEX_', 'json': 'SCE_JSON_', 'nim': 'SCE_NIM_', 'd': 'SCE_D_', 'fsharp': 'SCE_FSHARP_',
 'raku': 'SCE_RAKU_', 'asciidoc': 'SCE_ASCIIDOC_', 'gdscript': 'SCE_GD_', 'COBOL': 'SCE_C_', 'julia': 'SCE_JULIA_', 'toml': 'SCE_TOML_',
}
lexer_styles = {}
for lexer, prefix in PREFIX.items():
    names = {}
    for name, value in sci.items():
        if name.startswith(prefix) and not (prefix == 'SCE_H_' and lexer == 'hypertext' and False):
            if prefix == 'SCE_B_' or not any(name.startswith(p) and p != prefix and len(p) > len(prefix) for p in PREFIX.values()):
                names.setdefault(str(value), name)
    if lexer in ('hypertext', 'phpscript'):  # HTML lexer styles: HTML + embedded JS/VB/Python/PHP
        for name, value in sci.items():
            if name.startswith(('SCE_H_', 'SCE_HJ_', 'SCE_HJA_', 'SCE_HB_', 'SCE_HBA_', 'SCE_HP_', 'SCE_HPA_', 'SCE_HPHP_')):
                names.setdefault(str(value), name)
    if names:
        lexer_styles[lexer] = names

# ---------------------------------------------------------------------------------------
# themes
DARK_MODERN = {
 'default': '#CCCCCC', 'keyword': '#569CD6', 'keyword.control': '#C586C0', 'type': '#4EC9B0', 'function': '#DCDCAA',
 'variable': '#9CDCFE', 'constant': '#4FC1FF', 'macro': '#C586C0', 'preprocessor': '#C586C0', 'operator': '#D4D4D4',
 'string': '#CE9178', 'string.character': '#CE9178', 'string.escape': '#D7BA7D', 'string.regex': '#D16969', 'number': '#B5CEA8',
 'comment': '#6A9955', 'comment.doc': '#6A9955', 'tag': '#569CD6', 'attribute': '#9CDCFE', 'attribute.value': '#CE9178',
 'css.selector': '#D7BA7D', 'css.property': '#9CDCFE', 'json.property': '#9CDCFE', 'markup.heading': '#569CD6', 'markup.link': '#3794FF',
 'markup.code': '#CE9178', 'diff.added': '#81B88B', 'diff.deleted': '#C74E39', 'diff.changed': '#E2C08D', 'invalid': '#F44747', 'label': '#C8C8C8',
}
THEMES = [
 # id, name, type, background, foreground, palette overrides (relative to base), bold keywords, italic comments
 ('dark-modern', 'Dark Modern', 'dark', '#1F1F1F', '#CCCCCC', {}, False, False),
 ('dark-plus', 'Dark+', 'dark', '#1E1E1E', '#D4D4D4', {'default': '#D4D4D4'}, False, False),
 ('light-modern', 'Light Modern', 'light', '#FFFFFF', '#3B3B3B', {'default': '#3B3B3B', 'keyword': '#0000FF', 'keyword.control': '#AF00DB', 'type': '#267F99', 'function': '#795E26', 'variable': '#001080', 'constant': '#0070C1', 'macro': '#AF00DB', 'preprocessor': '#AF00DB', 'operator': '#3B3B3B', 'string': '#A31515', 'string.character': '#A31515', 'string.escape': '#EE0000', 'string.regex': '#811F3F', 'number': '#098658', 'comment': '#008000', 'comment.doc': '#008000', 'tag': '#800000', 'attribute': '#E50000', 'attribute.value': '#0000FF', 'css.selector': '#800000', 'css.property': '#E50000', 'json.property': '#0451A5', 'markup.heading': '#800000', 'markup.link': '#0451A5', 'markup.code': '#A31515', 'diff.added': '#098658', 'diff.deleted': '#A31515', 'invalid': '#CD3131', 'label': '#000000'}, False, False),
 ('light-plus', 'Light+', 'light', '#FFFFFF', '#000000', 'light-modern', False, False),
 ('monokai', 'Monokai', 'dark', '#272822', '#F8F8F2', {'default': '#F8F8F2', 'keyword': '#F92672', 'keyword.control': '#F92672', 'type': '#66D9EF', 'function': '#A6E22E', 'variable': '#F8F8F2', 'constant': '#AE81FF', 'macro': '#F92672', 'preprocessor': '#F92672', 'operator': '#F92672', 'string': '#E6DB74', 'string.character': '#E6DB74', 'string.escape': '#AE81FF', 'string.regex': '#E6DB74', 'number': '#AE81FF', 'comment': '#88846F', 'comment.doc': '#88846F', 'tag': '#F92672', 'attribute': '#A6E22E', 'attribute.value': '#E6DB74', 'css.selector': '#A6E22E', 'css.property': '#66D9EF', 'json.property': '#66D9EF', 'markup.heading': '#A6E22E', 'markup.link': '#66D9EF', 'markup.code': '#E6DB74', 'invalid': '#F44747'}, False, True),
 ('one-dark', 'One Dark', 'dark', '#282C34', '#ABB2BF', {'default': '#ABB2BF', 'keyword': '#C678DD', 'keyword.control': '#C678DD', 'type': '#E5C07B', 'function': '#61AFEF', 'variable': '#E06C75', 'constant': '#D19A66', 'macro': '#C678DD', 'preprocessor': '#C678DD', 'operator': '#56B6C2', 'string': '#98C379', 'string.character': '#98C379', 'string.escape': '#56B6C2', 'string.regex': '#56B6C2', 'number': '#D19A66', 'comment': '#7F848E', 'comment.doc': '#7F848E', 'tag': '#E06C75', 'attribute': '#D19A66', 'attribute.value': '#98C379', 'css.selector': '#E06C75', 'css.property': '#ABB2BF', 'json.property': '#E06C75', 'markup.heading': '#E06C75', 'markup.link': '#61AFEF', 'markup.code': '#98C379'}, False, True),
 ('dracula', 'Dracula', 'dark', '#282A36', '#F8F8F2', {'default': '#F8F8F2', 'keyword': '#FF79C6', 'keyword.control': '#FF79C6', 'type': '#8BE9FD', 'function': '#50FA7B', 'variable': '#F8F8F2', 'constant': '#BD93F9', 'macro': '#FF79C6', 'preprocessor': '#FF79C6', 'operator': '#FF79C6', 'string': '#F1FA8C', 'string.character': '#F1FA8C', 'string.escape': '#FF79C6', 'string.regex': '#FF5555', 'number': '#BD93F9', 'comment': '#6272A4', 'comment.doc': '#6272A4', 'tag': '#FF79C6', 'attribute': '#50FA7B', 'attribute.value': '#F1FA8C', 'css.selector': '#50FA7B', 'css.property': '#8BE9FD', 'json.property': '#8BE9FD', 'markup.heading': '#BD93F9', 'markup.link': '#8BE9FD', 'markup.code': '#50FA7B', 'invalid': '#FF5555'}, False, True),
 ('nord', 'Nord', 'dark', '#2E3440', '#D8DEE9', {'default': '#D8DEE9', 'keyword': '#81A1C1', 'keyword.control': '#81A1C1', 'type': '#8FBCBB', 'function': '#88C0D0', 'variable': '#D8DEE9', 'constant': '#B48EAD', 'macro': '#5E81AC', 'preprocessor': '#5E81AC', 'operator': '#81A1C1', 'string': '#A3BE8C', 'string.character': '#EBCB8B', 'string.escape': '#EBCB8B', 'string.regex': '#EBCB8B', 'number': '#B48EAD', 'comment': '#616E88', 'comment.doc': '#616E88', 'tag': '#81A1C1', 'attribute': '#8FBCBB', 'attribute.value': '#A3BE8C', 'css.selector': '#81A1C1', 'css.property': '#88C0D0', 'json.property': '#8FBCBB', 'markup.heading': '#88C0D0', 'markup.link': '#88C0D0', 'markup.code': '#A3BE8C', 'invalid': '#BF616A'}, False, False),
 ('solarized-dark', 'Solarized Dark', 'dark', '#002B36', '#839496', {'default': '#839496', 'keyword': '#859900', 'keyword.control': '#859900', 'type': '#B58900', 'function': '#268BD2', 'variable': '#268BD2', 'constant': '#CB4B16', 'macro': '#CB4B16', 'preprocessor': '#CB4B16', 'operator': '#839496', 'string': '#2AA198', 'string.character': '#2AA198', 'string.escape': '#DC322F', 'string.regex': '#DC322F', 'number': '#D33682', 'comment': '#586E75', 'comment.doc': '#586E75', 'tag': '#268BD2', 'attribute': '#93A1A1', 'attribute.value': '#2AA198', 'css.selector': '#268BD2', 'css.property': '#93A1A1', 'json.property': '#268BD2', 'markup.heading': '#268BD2', 'markup.link': '#6C71C4', 'markup.code': '#2AA198', 'invalid': '#DC322F'}, False, True),
 ('solarized-light', 'Solarized Light', 'light', '#FDF6E3', '#657B83', 'solarized-dark', False, True),
 ('github-light', 'GitHub Light', 'light', '#FFFFFF', '#24292F', {'default': '#24292F', 'keyword': '#CF222E', 'keyword.control': '#CF222E', 'type': '#953800', 'function': '#8250DF', 'variable': '#953800', 'constant': '#0550AE', 'macro': '#CF222E', 'preprocessor': '#CF222E', 'operator': '#CF222E', 'string': '#0A3069', 'string.character': '#0A3069', 'string.escape': '#0A3069', 'string.regex': '#116329', 'number': '#0550AE', 'comment': '#6E7781', 'comment.doc': '#6E7781', 'tag': '#116329', 'attribute': '#0550AE', 'attribute.value': '#0A3069', 'css.selector': '#116329', 'css.property': '#0550AE', 'json.property': '#0550AE', 'markup.heading': '#0550AE', 'markup.link': '#0A3069', 'markup.code': '#0A3069', 'diff.added': '#116329', 'diff.deleted': '#82071E', 'invalid': '#82071E'}, False, False),
 ('github-dark', 'GitHub Dark', 'dark', '#0D1117', '#C9D1D9', {'default': '#C9D1D9', 'keyword': '#FF7B72', 'keyword.control': '#FF7B72', 'type': '#FFA657', 'function': '#D2A8FF', 'variable': '#FFA657', 'constant': '#79C0FF', 'macro': '#FF7B72', 'preprocessor': '#FF7B72', 'operator': '#FF7B72', 'string': '#A5D6FF', 'string.character': '#A5D6FF', 'string.escape': '#79C0FF', 'string.regex': '#7EE787', 'number': '#79C0FF', 'comment': '#8B949E', 'comment.doc': '#8B949E', 'tag': '#7EE787', 'attribute': '#79C0FF', 'attribute.value': '#A5D6FF', 'css.selector': '#7EE787', 'css.property': '#79C0FF', 'json.property': '#79C0FF', 'markup.heading': '#79C0FF', 'markup.link': '#A5D6FF', 'markup.code': '#A5D6FF', 'diff.added': '#7EE787', 'diff.deleted': '#FFA198', 'invalid': '#FFA198'}, False, False),
 ('high-contrast-dark', 'High Contrast Dark', 'dark', '#000000', '#FFFFFF', {'default': '#FFFFFF', 'keyword': '#569CD6', 'keyword.control': '#C586C0', 'type': '#4EC9B0', 'function': '#DCDCAA', 'variable': '#9CDCFE', 'constant': '#4FC1FF', 'string': '#CE9178', 'number': '#B5CEA8', 'comment': '#7CA668', 'comment.doc': '#7CA668', 'operator': '#FFFFFF', 'invalid': '#FF0000'}, True, False),
 ('high-contrast-light', 'High Contrast Light', 'light', '#FFFFFF', '#000000', {'default': '#000000', 'keyword': '#0F4A85', 'keyword.control': '#B5200D', 'type': '#185E73', 'function': '#5E2CBC', 'variable': '#001080', 'constant': '#0F4A85', 'macro': '#B5200D', 'preprocessor': '#B5200D', 'operator': '#000000', 'string': '#0F4A85', 'string.character': '#0F4A85', 'string.escape': '#B5200D', 'string.regex': '#B5200D', 'number': '#096D48', 'comment': '#515151', 'comment.doc': '#515151', 'tag': '#0F4A85', 'attribute': '#264F78', 'attribute.value': '#0F4A85', 'json.property': '#0F4A85', 'markup.heading': '#0F4A85', 'markup.link': '#0F4A85', 'markup.code': '#0F4A85', 'invalid': '#B5200D'}, True, False),
]
themes = {}
for tid, name, ttype, bg, fg, pal, bold_kw, italic_comments in THEMES:
    base = dict(DARK_MODERN)
    if isinstance(pal, str):
        base.update(themes[pal]['_palette']); palette = base
    else:
        base.update(pal); palette = base
    tokens = {k: {'foreground': v} for k, v in palette.items()}
    if bold_kw:
        tokens['keyword']['bold'] = True; tokens['keyword.control']['bold'] = True
    if italic_comments:
        tokens['comment']['italic'] = True; tokens['comment.doc']['italic'] = True
    themes[tid] = {'schemaVersion': 1, 'id': tid, 'name': name, 'type': ttype,
                   'editor': {'background': bg, 'foreground': fg}, 'tokens': tokens, '_palette': palette}
# Solarized Light / Light+ use their own backgrounds with inherited palettes
themes['solarized-light']['tokens']['default'] = {'foreground': '#657B83'}
themes['light-plus']['tokens']['default'] = {'foreground': '#000000'}
for t in themes.values():
    t.pop('_palette', None)
    t['license'] = 'Colors inspired by the public palette of the original theme; no theme files were copied.'

# exact legacy look: background follows the VinaText application theme (no editor colors)
CLASSIC_TOKENS_DARK = {'default': {'foreground': '#FFFFFF'}}
CLASSIC_TOKENS_LIGHT = {'default': {'foreground': '#000000'}}
themes['vinatext-classic-dark'] = {'schemaVersion': 1, 'id': 'vinatext-classic-dark', 'name': 'VinaText Classic Dark', 'type': 'dark',
    'editor': {}, 'tokens': CLASSIC_TOKENS_DARK, 'extends': 'dark-modern', 'languageStylesComplete': True, 'editorColors': 'application', 'languages': legacy_styles['dark'],
    'description': 'Exact colors of the legacy VinaText dark syntax tables for migrated languages; other languages use Dark Modern token colors.'}
themes['vinatext-classic-light'] = {'schemaVersion': 1, 'id': 'vinatext-classic-light', 'name': 'VinaText Classic Light', 'type': 'light',
    'editor': {}, 'tokens': CLASSIC_TOKENS_LIGHT, 'extends': 'light-modern', 'languageStylesComplete': True, 'editorColors': 'application', 'languages': legacy_styles['light'],
    'description': 'Exact colors of the legacy VinaText light syntax tables for migrated languages; other languages use Light Modern token colors.'}

# ---------------------------------------------------------------------------------------
SAMPLES = {
 'cpp': ('cpp.cpp', '#include <vector>\n#define SQUARE(x) ((x) * (x))\n\n// Line comment\n/* Block comment */\nnamespace demo {\n/// Documentation comment\ntemplate <typename T>\nclass Stack {\npublic:\n    void push(const T& value) { items.push_back(value); }\n    bool empty() const noexcept { return items.empty(); }\nprivate:\n    std::vector<T> items;\n};\n}\n\nint main() {\n    const char* text = "Hello, \\"VinaText\\"\\n";\n    char c = \'x\';\n    auto raw = R"(raw string)";\n    for (int i = 0; i < 10; ++i) {\n        if (i % 2 == 0 && SQUARE(i) > 4) continue;\n    }\n    return 0x1F + 3.14f;\n}\n'),
 'c': ('c.c', '#include <stdio.h>\n\n/* entry point */\nint main(void) {\n    int count = 42; // answer\n    printf("count = %d\\n", count);\n    return 0;\n}\n'),
 'csharp': ('csharp.cs', 'using System;\n\nnamespace Demo\n{\n    /// <summary>Greeter</summary>\n    public class Greeter\n    {\n        private readonly string name = "World";\n        public string Greet() => $"Hello, {name}!";\n        public static void Main() { Console.WriteLine(new Greeter().Greet()); }\n    }\n}\n'),
 'java': ('java.java', 'package demo;\n\nimport java.util.List;\n\n/** Javadoc comment */\npublic class Main {\n    @Override\n    public String toString() { return "Main"; }\n    public static void main(String[] args) {\n        List<Integer> values = List.of(1, 2, 3); // line comment\n        int sum = values.stream().mapToInt(Integer::intValue).sum();\n    }\n}\n'),
 'python': ('python.py', '#!/usr/bin/env python3\n"""Module docstring."""\nimport os\n\n\n@decorator\nclass Greeter(object):\n    def __init__(self, name: str = "World") -> None:\n        self.name = name  # comment\n\n    def greet(self):\n        return f"Hello, {self.name}!" if self.name else None\n\n\nvalues = [x ** 2 for x in range(10) if x % 2 == 0]\nprint(0x1F, 3.14, True)\n'),
 'javascript': ('javascript.js', '// JavaScript sample\nconst re = /ab+c/gi;\nclass Counter {\n  #count = 0;\n  increment() { return ++this.#count; }\n}\nasync function load(url) {\n  const response = await fetch(`${url}/data`);\n  return response.ok ? response.json() : null;\n}\n'),
 'typescript': ('typescript.ts', 'interface User {\n  id: number;\n  name?: string;\n}\n\nexport function greet<T extends User>(user: T): string {\n  return `Hello, ${user.name ?? "anonymous"}`; // comment\n}\n'),
 'rust': ('rust.rs', 'use std::collections::HashMap;\n\n/// Documentation\n#[derive(Debug, Clone)]\nstruct Point { x: f64, y: f64 }\n\nfn main() {\n    let mut map: HashMap<&str, i32> = HashMap::new();\n    map.insert("one", 1); // comment\n    let p = Point { x: 1.0, y: 2.5 };\n    println!("{:?} {}", p, r#"raw"#);\n}\n'),
 'go': ('go.go', 'package main\n\nimport "fmt"\n\n// Greeter greets.\ntype Greeter struct{ Name string }\n\nfunc (g Greeter) Greet() string { return fmt.Sprintf("Hello, %s", g.Name) }\n\nfunc main() {\n\tfor i := 0; i < 3; i++ {\n\t\tfmt.Println(Greeter{"Go"}.Greet(), i)\n\t}\n}\n'),
 'html': ('html.html', '<!DOCTYPE html>\n<html lang="en">\n<head>\n  <title>Sample</title>\n  <style>\n    body { color: #333; margin: 0 auto; }\n  </style>\n  <script>\n    function hello() { alert("Hi"); } // embedded JavaScript\n  </script>\n</head>\n<body>\n  <!-- comment -->\n  <p class="intro">Hello &amp; welcome</p>\n</body>\n</html>\n'),
 'xml': ('xml.xml', '<?xml version="1.0" encoding="UTF-8"?>\n<!-- comment -->\n<project name="demo" version="1.0">\n  <item id="1"><![CDATA[raw <data>]]></item>\n  <empty/>\n</project>\n'),
 'css': ('css.css', '/* CSS sample */\n@media (max-width: 600px) {\n  .card > h1:hover, #main {\n    color: #FF8800 !important;\n    margin: 0 auto;\n    font-size: 1.5em;\n  }\n}\n'),
 'json': ('json.json', '{\n  "name": "vinatext",\n  "version": 1.16,\n  "enabled": true,\n  "tags": ["editor", null],\n  "nested": { "key": "value" }\n}\n'),
 'jsonc': ('jsonc.jsonc', '{\n  // comment\n  "editor.tabSize": 4, /* block */\n  "files.exclude": { "**/.git": true }\n}\n'),
 'yaml': ('yaml.yaml', '# YAML sample\nversion: "3.9"\nservices:\n  web:\n    image: nginx:latest\n    ports:\n      - "80:80"\n    enabled: true\n    replicas: 3\n'),
 'markdown': ('markdown.md', '# Heading\n\nSome *italic* and **bold** text with `code` and a [link](https://example.com).\n\n- item one\n- item two\n\n```cpp\nint main() { return 0; }\n```\n\n> quote\n'),
 'sql': ('sql.sql', '-- SQL sample\nSELECT u.id, COUNT(*) AS total\nFROM users u\nJOIN orders o ON o.user_id = u.id\nWHERE u.created_at > \'2024-01-01\' AND o.amount >= 10.5\nGROUP BY u.id\nORDER BY total DESC;\n'),
 'shellscript': ('shellscript.sh', '#!/usr/bin/env bash\n# comment\nset -euo pipefail\nname="${1:-world}"\nfor f in *.txt; do\n  if [[ -f "$f" ]]; then\n    echo "Hello $name: $(wc -l < "$f")"\n  fi\ndone\n'),
 'powershell': ('powershell.ps1', '# PowerShell sample\nparam([string]$Name = "World")\nfunction Get-Greeting {\n    param($Who)\n    return "Hello, $Who"\n}\nGet-ChildItem -Path . | Where-Object { $_.Length -gt 1KB } | ForEach-Object { $_.Name }\n'),
 'bat': ('bat.bat', '@echo off\nREM Batch sample\nset NAME=World\nif "%NAME%"=="World" (\n  echo Hello %NAME%\n) else (\n  goto :end\n)\n:end\n'),
 'php': ('php.php', '<?php\n// PHP sample\nnamespace App;\nclass User {\n    public function __construct(private string $name = "World") {}\n    public function greet(): string { return "Hello, {$this->name}"; }\n}\necho (new User())->greet();\n?>\n'),
 'ruby': ('ruby.rb', '# Ruby sample\nclass Greeter\n  attr_reader :name\n  def initialize(name = "World")\n    @name = name\n  end\n  def greet = "Hello, #{@name}!"\nend\nputs Greeter.new.greet if __FILE__ == $0\n'),
 'lua': ('lua.lua', '-- Lua sample\nlocal function greet(name)\n  return "Hello, " .. (name or "World")\nend\nfor i = 1, 3 do print(greet(i)) end\n--[[ block comment ]]\n'),
 'cmake': ('cmake.cmake', '# CMake sample\ncmake_minimum_required(VERSION 3.20)\nproject(Demo LANGUAGES CXX)\nset(CMAKE_CXX_STANDARD 20)\nadd_executable(demo main.cpp)\nif(WIN32)\n  target_compile_definitions(demo PRIVATE UNICODE)\nendif()\n'),
 'makefile': ('Makefile', '# Makefile sample\nCXX ?= g++\nCXXFLAGS = -O2 -Wall\n\nall: demo\n\ndemo: main.o util.o\n\t$(CXX) $(CXXFLAGS) -o $@ $^\n\n.PHONY: clean\nclean:\n\trm -f *.o demo\n'),
 'diff': ('diff.diff', 'diff --git a/main.cpp b/main.cpp\n--- a/main.cpp\n+++ b/main.cpp\n@@ -1,3 +1,3 @@\n int main() {\n-    return 1;\n+    return 0;\n }\n'),
 'ini': ('ini.ini', '; INI sample\n[General]\nname = VinaText\nversion=1.16\n\n[Paths]\ndata = C:\\Data\n'),
 'kotlin': ('kotlin.kt', '// Kotlin sample\ndata class User(val id: Int, val name: String?)\n\nfun main() {\n    val users = listOf(User(1, "Ann"), User(2, null))\n    for (u in users) println(u.name ?: "unknown")\n}\n'),
 'perl': ('perl.pl', '#!/usr/bin/perl\nuse strict;\nuse warnings;\n# comment\nmy @items = (1, 2, 3);\nforeach my $i (@items) {\n    print "Item: $i\\n" if $i =~ /\\d/;\n}\n'),
 'vb': ('vb.vb', "' Visual Basic sample\nModule Program\n    Sub Main()\n        Dim name As String = \"World\"\n        If name <> \"\" Then\n            Console.WriteLine(\"Hello, \" & name)\n        End If\n    End Sub\nEnd Module\n"),
 'plaintext': ('plaintext.txt', 'Plain text has no syntax highlighting.\nTiếng Việt, 日本語, 中文 are displayed with the editor default style.\n'),
}
for lid, (fname, _) in SAMPLES.items():
    if lid in languages:
        languages[lid]['previewFile'] = 'samples/' + fname

def dump(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(data, f, indent=2, ensure_ascii=False)
        f.write('\n')

for out in OUTS:
    for lid, lang in languages.items():
        dump(os.path.join(out, 'languages', lid + '.json'), lang)
    for tid, theme in themes.items():
        dump(os.path.join(out, 'themes', tid + '.json'), theme)
    dump(os.path.join(out, 'lexer-styles.json'), {'schemaVersion': 1, 'description': 'Style names per lexer from SciLexer.h, used when a Lexilla lexer has no style metadata', 'lexers': lexer_styles})
    for lid, (fname, text) in SAMPLES.items():
        os.makedirs(os.path.join(out, 'samples'), exist_ok=True)
        with open(os.path.join(out, 'samples', fname), 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
print('written: %d languages, %d themes, %d lexer style tables, %d samples -> %s' % (len(languages), len(themes), len(lexer_styles), len(SAMPLES), ', '.join(OUTS)))
