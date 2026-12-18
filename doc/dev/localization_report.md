# Localization: audit, tests and state

State of 2026-12-18, version 2.1. How the system works: [localization.md](localization.md). Words:
[localization_glossary.md](localization_glossary.md). Numbers for each language: [localization_coverage.md](localization_coverage.md).

## Audit: what was there

- Every text was English and written in the code, the `.rc` files, the message catalog and the settings table. Sentences were
  often put together from parts (`"Found " + n + " file(s)"`), which cannot be translated.
- There was no language setting, and no file with texts.
- Texts were cut off as soon as they were longer than English: toolbars, dialogs and list columns had fixed widths.

The inventory of all texts is `Packages/localization/en-US.json`: 4,644 keys (about 20,000 words), made from the sources by
`extract_strings.py`. `find_hardcoded_strings.py` lists the 529 texts that stay outside on purpose
(`tools/localization/hardcoded_allowlist.txt`: log texts, names, technical values).

## Tests

All on the Release build, Windows 11 x64.

| Test | Result |
|---|---|
| Files of nine languages: structure, every key, placeholders, plural forms, access keys | 0 errors |
| `tests/localization/run.py`, unit tests (also with AddressSanitizer) | 44,935 checks, 0 failed |
| `tests/localization/app_test.py`: 493 texts of the main menu in every language; 11 open documents keep their windows, text, selection, scroll position and undo; a terminal keeps its shells; Cancel; restart; missing, empty, cut, invalid and incomplete files; 270 changes | 58 checks, 0 failed |
| Other unit suites (settings, themes, minimap, archive, Office, Prompt Studio, Markdown, Text Compare, terminal, crash) | 0 failed |
| App suites: smoke, functional, Tools menu, undo, regression, preview icon, integration, search, Text Compare, Office, archive, Prompt Studio, crash, session, security, compatibility, GUI, performance, leaks | 0 failed (two of them after their tests were corrected, see below) |
| Installer: compiles with nine languages and the nine files | yes. Not installed in this run |

Measured on the build PC (270 changes, 8 documents and the Settings window open), before the last two fixes of the list below; the
limits for growth were checked again after them:

| | |
|---|---|
| One change of the language | median 140 ms, slowest 232 ms |
| GDI objects, USER objects, handles over 270 changes | no growth |
| Private memory over 270 changes | +6 MB (141 to 148 MB) |
| Start to the main window, English and Russian | 763 ms and 758 ms |
| Reading one language file (425 KB) | 5 ms |
| Finding one text | 10 ns |

## Found by looking at the pictures, and fixed

`gallery.py` made pictures of the viewers, panels, dialogs, settings pages, context menus, the save question and the crash reporter in
every language; they were looked at by the AI assistant that did this work, not by a speaker of each language.

- Lines were broken inside words (Russian, Vietnamese, French) where the code page of Windows is UTF-8: `ResourceText::WrapFlag`.
- A switch that was off said "activado" in Spanish: the beginning of "Desactivado" was cut off.
- The list of crash reports had no column titles, in every language.
- Titles of panels stayed in the old language after a restart.
- Names of settings categories and buttons of the crash report list were cut off.
- After a change of the language or the theme, the Archive Viewer showed wrong icons: the shared list of icons is made again then.
- The column "Note" of the problems in Prompt Studio was too narrow for Russian.
- In Spanish and French, "Language" of a document was the word for a human language.

The wider spelling check (`check_messages.py` reads every text now) found three mistakes in the English texts.

Two older tests were corrected: `tests/search/search_test.py` used a copy of the user's own data, so an unsaved document of the user
became the active tab, and it ended with code 0 after a failure. `preview_icon_test.py` took its picture before File Explorer was painted.

## Not done

- **Review by native speakers**: none, in any language. `tests/release/UAT_checklist.md` has UAT-LOC-001 to 011 for a person; none is ticked.
- Pictures at 125 % to 200 % scale in every language, Windows 10, and a screen reader.
- Limits of the design: see [localization.md](localization.md#limits).
