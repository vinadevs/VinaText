# VinaText 2.1 release notes

VinaText is a file editor and viewer for Windows: text and code, PDFs, images, audio and video, Markdown, Office
documents, archives and folders in one tabbed workspace. Version 2.1 adds read-only viewers for Office documents and for
ZIP, RAR and 7z archives, the AI Prompt Studio, nine interface languages and a simpler menu bar. It requires 64-bit Windows 10 (version 1607 or later) or Windows 11.

## Before you upgrade

- **Settings and sessions** of version 2.0 are kept.
- **Files that now open in VinaText.** `.docx`, `.xlsx`, `.pptx`, `.zip`, `.rar` and `.7z` files opened in VinaText are
  shown in the new viewers. Windows file associations are not changed. Each viewer can be turned off in the Settings
  Center (Office Viewer, Archive Viewer).
- **The menu bar changed.** Edit, Selection and Search are now in the Document menu, the prompt commands are in a new
  Prompt menu, and file and path bookmarks are in Workspace. The keyboard shortcuts are the same.
- **Language.** VinaText starts in English. Choose another language in Settings > Settings Center... > Language; no
  restart is needed.
- **Portable folder.** Replace the whole folder, not only `VinaText.exe`: there are new files in it (`VinaTextArchive.dll`,
  the languages and the prompt templates in `Packages`). Keep
  the `AppData` folder next to `VinaText.exe`; it holds your settings.

## New

- **Office document viewer (read-only)**: Word, Excel and PowerPoint files (`.docx`, `.xlsx`, `.pptx`) open in a tab
  to read, search and copy: a continuous Word page, an Excel grid with sheets, the formula bar and Go To (values as
  saved, never recalculated), PowerPoint slides with thumbnails and notes. Nothing can be changed or saved. Macros are
  not run and online content is not loaded. It is not a full Office replacement: charts, animations and some layouts are
  not shown, and old `.doc`/`.xls`/`.ppt` and password-protected files are not supported.
  See [office_viewer.md](office_viewer.md).
- **Archive viewer (read-only)**: ZIP, RAR and 7z files open in a tab with a folder tree, a sortable list, search and a
  preview. Text, pictures, PDFs, Markdown, Office documents, audio, video and archives inside the archive open in
  VinaText's own viewers without extracting. Passwords are supported. WinRAR or 7-Zip are not needed. An archive is never
  changed, and nothing in it is run. Creating, changing and extracting archives is not part of it.
  See [archive_viewer.md](archive_viewer.md).
- **AI Prompt Studio**: writes one complete prompt file for any AI model. Choose one of 240 templates, fill in a form, add
  your files as context and export Markdown, JSON or text. It works offline, contacts no AI service, needs no API key and
  runs nothing it imports. See [prompt_studio.md](prompt_studio.md).
- **Nine languages**: English, Vietnamese, Simplified Chinese, Japanese, Korean, Spanish, French, German and Russian, for
  menus, dialogs, viewers and messages. The translations were written with AI assistance and have not been reviewed by
  native speakers yet. Corrections are welcome and need no C++ build. See [localization.md](localization.md).
- **Simpler menu bar**: fewer menus, with the commands for the open document in the Document menu.
- **Undo and redo** (Ctrl+Z, Ctrl+Y) in prompt, text and image tabs, and in the find boxes of the PDF, Markdown and Text
  Compare tabs.
- **Settings Center**: new categories Language, Office Viewer and Archive Viewer. See [settings_center.md](settings_center.md).

## Faster

Measured on one Windows 11 x64 computer, against the build before these changes:

- **Search in files** does less work for every file: a search through 2,000 small files took 0.2 s instead of 1.4 s when
  the files had been read before, and 1.1 s instead of 2.5 s the first time.
- **Start**: the window was there after 0.6 s instead of 0.8 s. Changing the theme benefits too.

## Fixed

- File Explorer preview: the icon of the preview tab now always matches the icon of the file.
- Tools menu: every command was checked, and the ones that did nothing or failed were fixed.
- The column titles of the crash report list were missing.
- The scroll bars of text boxes with several lines were white in the dark theme, in dialogs and panels.

## Tested

This release passed the automated release test suite (`tests/release`): unit, integration, functional, regression, GUI
automation, smoke, stress, performance, memory and resource leak, security, compatibility, crash recovery, and
installer and portable package tests, on Windows 11 x64.

## Licenses

VinaText is free and open source under the MIT License. The third-party components it includes, and their
licenses, are listed in [license/THIRD-PARTY-NOTICES.md](../../license/THIRD-PARTY-NOTICES.md). New in this version:
7-Zip 26.06 (decoders only, GNU LGPL, with the unRAR license restriction) and miniz 3.0.2 (MIT). How the 7-Zip library is
built is described in `tools/archive` of the source code.
