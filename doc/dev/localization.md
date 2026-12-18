# Languages of VinaText

VinaText speaks nine languages: English (the default), Vietnamese, Simplified Chinese, Japanese, Korean, Spanish, French,
German and Russian. Choose one in **Settings > Settings Center > Language**. Apply changes the whole application at once:
no restart, and open documents, unsaved text, undo, terminals, playback and the window layout stay as they are.

The translations were written with AI assistance and checked by tools and by looking at pictures of the windows. **No
language has been reviewed by a native speaker yet.** Corrections are welcome and need no C++ build: see *Correct a
translation* below.

## How it works

One system serves the whole application, every viewer and the crash reporter: `src/Localization.h` (namespace `Loc`).

```cpp
Loc::T("archive.read_only", L"Read-only")                        // the text of a key
Loc::F("archive.files", L"{1} {1|file|files} in {2}", n, name)   // a whole sentence with values
```

- The **English text in the code is the source of truth** and the fallback. `Packages/localization/en-US.json` is made from
  it and is for translators; VinaText starts without it.
- The other languages are files next to it, with the same keys.
- Order of a lookup: the chosen language, then the built-in English text. An empty translation, or one whose placeholders
  differ from English, is never shown. A missing key is written to the log once, without any document content.
- A file that is missing, damaged, too large, for another language or of another schema leaves VinaText in English, with a line
  in the log. Only the nine names in `Loc::Languages()` reach the file system; nothing is downloaded.
- Texts stay valid until VinaText ends, so any thread can use them while the language changes.

| Part | Where its texts come from |
|---|---|
| Code | `Loc::T`, `Loc::F`, `Loc::W`, `Loc::U` (UTF-8), `Loc::Item` (tables that are built once) |
| Menus, dialogs, hints of commands | the normal resources in `VinaText.rc`, in English. `ResourceText.cpp` replaces the texts when a menu or dialog is loaded; `ResourceStrings.inc` connects resources with keys (made by `extract_strings.py`) |
| Messages | `MessageCatalog.inc`: keys `message.<Id>.instruction` and `.description` |
| Settings | `SettingsSchema.cpp`: keys `setting.<id>.name`, `.description`, `.choice.<value>` |
| Themes | `AppThemeCore.cpp`: keys `theme.role.<role>.name` ... |
| Crash reporter | the same files; keys of its dialogs begin with `reporter.`. It reads the language from its `reporter-theme.ini` |

There is no dialog resource per language. Command IDs, accelerators and message maps do not know about languages.

**Changing the language** (`LanguageUI::Apply`): the new texts are loaded, the menu is built again, windows that exist get the
translation of the text they show, dialogs get the texts of their template, and every window receives
`LanguageUI::WM_CHANGED` so that it can write its own texts again (toolbars, list columns, status). Documents and views are
not created again.

**Layout**: a dialog whose texts are longer in the current language becomes wider, up to 1.7 times; a label grows into free
space first. Toolbars, panels and dialogs with their own layout measure their texts (`LanguageUI::ButtonWidth`).

**Numbers and dates** follow the regional format of Windows, not the language of VinaText (as in other Windows programs). Files,
logs and exchange formats never depend on either.

## The language files

`bin/x64/Release/Packages/localization/<tag>.json` and the same file in `bin/x64/Debug/...`: UTF-8 JSON, flat keys in
alphabetical order. (`bin/x64` is in `.gitignore`: add a new file with `git add -f`.)

```json
{
 "schemaVersion": 1,
 "locale": "de-DE",
 "nativeName": "Deutsch",
 "notes": "for people; VinaText does not use it",
 "strings": { "menu.main.edit_copy": "&Kopieren\tStrg+C" }
}
```

Limits: 4 MB, 20,000 keys, 120 characters for a key (letters, digits, `_`, `.`, `-`), 8,000 characters for a text. Unknown
members, a key that is there twice, broken UTF-8 and control characters make the file invalid. A text is never read as HTML,
script or a path.

### Rules for a text

- **Keys** say where the text is: `menu.main.<command>`, `menu.editor...`, `dialog.<dialog>.<control>`, `string.<command>` (the
  hint in the status bar, a line break, the tooltip), `message...`, `setting...`, `common...` (words used in many places) and
  one prefix for each part (`archive`, `compare`, `office`, `pdf`, `image`, `markdown`, `prompt`, `terminal`, ...). Never change a key.
- **`{1}`, `{2}`, `{file}`** are values. Keep every one; the order may change.
- **`{1|file|files}`** chooses the form that fits the number in `{1}`. Write as many forms as the language has:
  English, Spanish, German 2 (one, other); French 2 (0 and 1, other); Russian 3 (1 файл, 2 файла, 5 файлов);
  Vietnamese, Chinese, Japanese, Korean: no forms, write the word itself.
- **`&`** stands before the access key (Alt + letter). It must be different from the others in the same menu or dialog. Chinese,
  Japanese and Korean write it as `(&F)` at the end, before `...`. `&&` is a real ampersand.
- **`\t`** separates the shortcut. The shortcut itself does not change; only the names of keys are translated (Ctrl, Strg).
- `...` at the end, `\n`, and spaces at the beginning or end have a meaning: keep them.
- Use the words of [localization_glossary.md](localization_glossary.md).

### Correct a translation

1. Change the text in `bin/x64/Release/Packages/localization/<tag>.json` with any UTF-8 editor (VinaText, for example). In an
   installed or portable VinaText the folder is `Packages\localization` next to `VinaText.exe`.
2. Check it: `python tools/localization/validate_languages.py <file>`.
3. Start VinaText with that language and look at the place.
4. Copy the file to `bin/x64/Debug/Packages/localization` too, and open a pull request. Say which texts you changed and
   whether the language is your native language.

### Add a language

1. Add one line to `Loc::Languages()` (`src/Localization.cpp`), the language to the choices of `DisplayLanguage` in
   `src/SettingsSchema.cpp`, and its plural rule (Unicode CLDR) to `Loc::PluralIndex`.
2. Add it to `LANGUAGES`, `NATIVE` and `PLURAL_FORMS` in `tools/localization/locsource.py`.
3. Copy `en-US.json` to `<tag>.json`, change `locale` and `nativeName`, and translate every text.
4. Run `python tests/localization/run.py`, build, and look at every picture of
   `python tests/localization/gallery.py <folder> <tag>` and of the same with `--only extra`.

Languages written from right to left need more work: the window layout is not mirrored.

## A new text in the code

1. Write `Loc::T("area.short_name", L"English text")` (or `Loc::F` with whole sentences: never join parts of a sentence).
2. Run `python tools/localization/extract_strings.py`. It writes `en-US.json`, `ResourceStrings.inc` and `ReporterStrings.inc`.
3. Add the translation to the eight other files. `validate_languages.py` lists what is missing.

| Tool (`tools/localization`) | What it does |
|---|---|
| `extract_strings.py` (`--check`) | collects every text of the sources and resources; `--check` fails when the files are not up to date |
| `validate_languages.py` (`--warnings`) | every rule above, for every file |
| `check_placeholders.py` | only the placeholders and plural forms |
| `find_hardcoded_strings.py` (`--update`) | texts in the code that do not use `Loc::`; `hardcoded_allowlist.txt` has those that a person looked at |
| `generate_coverage_report.py` | [localization_coverage.md](localization_coverage.md) |

Results and what is still open: [localization_report.md](localization_report.md).

Tests: `tests/localization/run.py` (files, formats, plural rules, damaged files, threads), `app_test.py` (the menu in every
language, open documents, restart, damaged files, hundreds of changes), `gallery.py` (pictures for a person). The first two are
part of `tests/release/run_all.py`.

## What stays in English, on purpose

- Contents of documents and files, names of files, the output of programs in the terminal.
- Names of products, programming languages, encodings and file formats; `VinaText || <path>` in the title bar.
- The log and the technical part of a crash report (developers read them), command line switches, names of settings in the files.
- The 240 prompt templates and everything that becomes part of a prompt (section titles such as "Role"): a template is content.
- Names of new files ("New Text Document.txt") and the sample extensions.
- Number formats and names of months inside an Excel sheet.

## Limits

- Windows' own dialogs (Open, Save, Print, Font), the buttons of its standard message boxes, and names such as "This PC" in File
  Explorer follow the display language of Windows.
- Texts that were computed when a document was opened (for example the list of warnings of a Word document) keep the old language
  until the document is loaded again.
- The caret line of the status bar and similar short texts use fixed-width fonts: Chinese, Japanese and Korean are shown with a
  fallback font of Windows.
