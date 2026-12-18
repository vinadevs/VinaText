# Syntax engine and language configuration

This describes the configuration-driven syntax highlighting engine that replaces the hard-coded
`EditorLexerDark` / `EditorLexerLight` tables, how languages and themes are configured, and what was
validated. The per-language status is in [language_support_report.md](language_support_report.md).

## Overview

| Part | File | Role |
|---|---|---|
| Engine | `src/SyntaxEngine.h/.cpp` (`Syntax::Engine`, `SyntaxEngineMgr`) | Loads language/theme JSON, discovers Lexilla lexers, detects languages, resolves styles, applies a language to a Scintilla control |
| Editor integration | `src/Editor.cpp` (`CEditorCtrl::InitilizeSetting`, `DetectFileLexer`) | Uses the engine; falls back to the legacy tables when the engine is not ready or `UseLegacySyntaxEngine` is set |
| Language mode picker | `src/LanguageModeDlg.h/.cpp` | Document > Programming Language..., or click the language in the status bar |
| Configuration dialog | `src/SyntaxConfigDlg.h/.cpp` | Preference > Language & Syntax Configuration... |
| Migration tool | `tools/syntax/migrate_legacy.py` | Generates the built-in JSON from the legacy C++ tables |
| Report tool | `tools/syntax/support_report.py` | Generates `doc/dev/language_support_report.md` |

Lexing is done by Lexilla 5.0.1 (`VinaTextLexer.dll`, 129 lexers) through `CreateLexer` and
`SCI_SETILEXER`. The engine only decides *which* lexer, keywords, properties and colors to use.

The legacy implementation is still compiled in and used as a fallback. It should only be removed after
the dark theme has been validated at runtime (see Limitations).

## Configuration files

Built-in (shipped, read-only): `<exe>\Packages\syntax\`

```
languages\<id>.json      128 curated language definitions
themes\<id>.json         16 themes
lexer-styles.json        style names of lexers without Lexilla metadata (from SciLexer.h)
samples\*                preview samples used by the configuration dialog
```

User (written by the dialog): `<AppData>\syntax\user\`

```
languages\<id>.json      user languages, or overrides of built-in ones (top-level keys replace the built-in key)
themes\<id>.json         custom and imported themes
syntax-overrides.json    style overrides (token / language / lexer)
file-associations.json   user file associations
```

Every write is atomic (temporary file + rename) and keeps a `.bak` copy. Files are JSON with comments
and trailing commas allowed (JSONC).

> `bin/x64` is in `.gitignore`. The existing `Packages` files are force-added, so the new
> `Packages/syntax` folders must be added with `git add -f` as well, for both Release and Debug.

### Language definition

```jsonc
{
  "schemaVersion": 1,
  "id": "python",                      // letters, digits, - _ . +
  "displayName": "Python",
  "aliases": ["py"],
  "category": "Scripting",
  "lexer": { "provider": "lexilla", "name": "python" },   // or the shorthand "lexer": "python"
  "fallbackLexer": "props",            // used when "name" is not in the bundled Lexilla
  "supportLevel": "native",            // native | shared | approximate | plain
  "legacyKey": "python",               // VINATEXT_SUPPORTED_LANGUAGE key (auto complete)
  "extensions": [".py", ".pyw"],
  "filenames": ["SConstruct"],
  "filenamePatterns": ["*.py.in"],
  "firstLine": ["^#!.*\\bpython[0-9.]*\\b"],   // ECMAScript regex on the first 512 characters
  "priority": 50,                      // extension conflicts: higher wins, then id
  "keywords": { "0": "and as assert ..." },  // Scintilla keyword set index -> words
  "keywordsAdd": { "0": "myword" },    // user additions / removals on top of "keywords"
  "keywordsRemove": { "0": "print" },
  "properties": { "fold.quotes.python": "1" },
  "comments": { "lineComment": "#", "blockComment": ["\"\"\"", "\"\"\""] },
  "brackets": [["(", ")"]],
  "autoClosingPairs": [["\"", "\""]],
  "surroundingPairs": [["(", ")"]],
  "wordChars": "",
  "editor": { "tabSize": 4, "insertSpaces": true },
  "folding": { "enabled": true, "method": "lexer" },
  "highlightingEnabled": true,
  "previewFile": "python.py"           // file in the samples folder
}
```

List fields also accept a single string. Every Lexilla lexer that no definition uses is also offered as a
generic language `lexilla-<lexer>` (no keywords or associations); saving changes to one in the dialog
stores a complete user definition.

### Themes

```jsonc
{
  "schemaVersion": 1, "id": "my-theme", "name": "My Theme", "type": "dark",
  "extends": "dark-modern",                   // inheritance, at most 8 levels; cycles are reported and cut
  "editor": { "background": "#1E1E1E", "foreground": "#D4D4D4" },
  "tokens": { "keyword": { "foreground": "#569CD6", "bold": true }, "comment.doc": { "italic": true } },
  "languages": { "python": { "5": { "foreground": "#C586C0" } } },   // per language, by style number
  "lexers": { "cpp": { "6": { "foreground": "#CE9178" } } }          // per lexer, by style number
}
```

Token categories are hierarchical (`comment.doc` falls back to `comment`, then `default`). The style
number to category mapping comes from Lexilla metadata (`TagsOfStyle`, `NameOfStyle`) and, for lexers
without metadata, from the `SCE_` names in `lexer-styles.json`.

The *VinaText Classic Light/Dark* themes contain the legacy colors of the 43 migrated languages
(`languageStylesComplete`) and use the application editor colors (`"editorColors": "application"`).
They are the automatic default, chosen from the application light/dark setting.

Built-in themes: Dark Modern, Dark+, Light Modern, Light+, Monokai, One Dark, Dracula, Nord,
Solarized Dark/Light, GitHub Light/Dark, High Contrast Dark/Light, VinaText Classic Dark/Light.
They are written from public palettes; no theme files were copied.

### Style resolution

For each style, properties (foreground, background, bold, italic, underline, font, size) are merged
from lowest to highest priority, property by property:

1. editor default colors
2. theme token category (general to specific)
3. theme language style
4. theme lexer style
5. user token override
6. user language override
7. user lexer override

### Language detection

1. user association: exact file name, then glob pattern, then extension
2. exact file name of a definition (`Dockerfile`, `CMakeLists.txt`, ...)
3. file name pattern (`PathMatchSpec`)
4. extension (higher `priority` wins, ties by id)
5. first-line regex (shebang, `<?xml`, ...); the file's first 512 bytes are read only when needed
6. plain text

A language chosen manually (language mode picker) is kept until *Auto Detect* is chosen. When file
associations change, open documents without a manual language are detected again. Changing the language
never modifies the document or its undo history.

## Configuration dialog

Preference > Language & Syntax Configuration... All edits go to working copies. The preview uses the
working copies; open editors change only on *Apply* or *OK*; *Cancel* discards everything.

Tabs: General, Lexer (Lexilla property list with type and description from the lexer), Syntax Styles
(edit as my override for this language / token / lexer, or edit the theme when it is a custom theme),
Keywords (add, remove, replace, import/export, sort, dedupe), File Associations (rules, user
associations, detection test, conflicts), Comments & Brackets, Indentation, Code Folding, Advanced (raw
JSON with validation, configuration diagnostics, engine start-up time) and Preview.

Theme bar: New, Duplicate, Rename, Import (VinaText or VS Code theme), Export, Delete, Reset. Built-in
themes are read-only; editing one offers to create a copy.

### VS Code theme import

Supported: `colors.editor.background` / `editor.foreground`, `tokenColors` (TextMate scope selectors mapped
to token categories; a more specific selector wins), `semanticTokenColors` as fallback colors, `include`
of files in the same folder (depth 4), JSONC. The import shows a report of what was mapped and ignored.

Not supported: workbench colors other than the two above, exclusion selectors, the context of descendant
selectors (`source.cpp keyword` is treated as `keyword`), `tokenColors` given as a file reference,
semantic highlighting, icon themes, product icon themes. VS Code
extensions are never downloaded or executed.

## Security limits

- configuration files larger than 4 MB are rejected
- theme inheritance at most 8 levels, theme include depth 4, at most 10000 `tokenColors` rules per import
- includes are limited to the folder of the imported theme (no `..`, absolute paths or drive letters)
- invalid regular expressions are reported and ignored; first-line matching reads at most 512 characters
- invalid files are skipped and listed in the Advanced tab (at most 500 diagnostics); they never stop start-up

## Settings

`vinatext-app-settings.json`: `SyntaxThemeId` (empty = automatic), `UseLegacySyntaxEngine` (fallback to the
old tables), `RecentLanguages` (language mode picker).

## Regenerating the built-in configuration

```
python tools/syntax/migrate_legacy.py . <legacy_styles_light.json> bin/x64/Release/Packages/syntax bin/x64/Debug/Packages/syntax
python tools/syntax/support_report.py bin/x64/Release/Packages/syntax doc/dev/language_support_report.md bin/x64/Release/VinaTextLexer.dll
```

`migrate_legacy.py` parses `EditorCommonDef.h`, `EditorLexerDark.cpp`, `EditorColorDark.h`,
`EditorColorLight.h` and `SciLexer.h`. The optional capture file is the legacy light-theme output recorded
from the running application; when given, the migrated colors are checked against it.

## Validation

All results below were obtained by driving the Release build (x64) with scripted window messages; no unit
tests were added.

| Area | Result |
|---|---|
| Legacy color parity, light theme: 43 migrated languages, every style (foreground, background, bold, italic, underline) compared with the legacy implementation | 0 differences |
| Language detection, 21 cases (Dockerfile, CMakeLists.txt, .gitignore, .bashrc, .env, Makefile, Jenkinsfile, shebangs, .h, .m, .kt, Cargo.toml, .jsonc, docker-compose.yml, .txt, .vue, .tsql, .rs, .scss, unknown extension) | 21 / 21 |
| Configuration dialog: unsaved preview, Apply, Cancel, override persistence, theme switch, override priority over the theme, reset | 13 / 13 |
| VS Code theme import (JSONC, `include`, tokenColors, semantic fallback, report, apply, back to automatic) | 7 / 7 |
| Keywords add/remove, file association, detection test, re-detection of an open document, document not modified | 6 / 6 |
| Advanced JSON: invalid JSON, wrong types, invalid regex rejected; JSONC applied; Cancel keeps disk unchanged | 7 / 7 |
| Corrupted user configuration (invalid JSON, non-object root, missing id, 5 MB file, unknown lexer, invalid regex, theme cycle, wrong override types, invalid associations): no crash, highlighting unaffected, 13 problems listed in diagnostics | 4 / 4 checks, 13 diagnostics |
| Language mode picker: select, Auto Detect, document unmodified and no undo entry | passed |
| Debug build: compiles, opens a C++ file with legacy colors, dialog opens, clean exit | passed |

Performance (Release, one run each):

| Measurement | Time |
|---|---|
| Engine start-up (129 lexers, 207 languages incl. generic, 18 themes) | 15 - 31 ms |
| Launch and open an 8 MB, 150 000 line C++ file | 0.7 s |
| Full colourise of that file (C++ / Python lexer) | 422 ms / 347 ms |
| Language switch on that file (C++ to Python, Plain Text, back to C++) | 21 - 47 ms |
| Theme switch + Apply to the open editors | about 460 ms |

## Limitations

- **TextMate grammars are not implemented.** A definition with `"provider": "textmate"` is treated as plain
  text with a note. Implementing it needs a regex engine compatible with Oniguruma and a grammar
  interpreter; this was not added.
- **Dark theme parity was not verified at runtime.** VinaText Classic Dark is generated from the same
  legacy tables (the dark and light code paths are structurally identical), but the dark output of the
  running application was not captured and compared.
- 20 curated languages have no suitable lexer in Lexilla 5.0.1 and are plain text (file detection,
  comments, brackets and indentation still work); 15 use an approximate lexer and 23 a lexer of a related
  language. See the report.
- No semantic highlighting and no grammar injection; embedded languages work only where the Lexilla lexer
  supports them (for example HTML with JavaScript, CSS and PHP).
- VS Code theme import ignores the context of descendant selectors and does not support exclusion selectors.
- Large files follow the existing large-file mode of VinaText; the engine adds no separate limit.
- New dialog texts are English only; the two new menu items have Vietnamese translations.
