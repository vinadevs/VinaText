# VinaText 2.0 release notes

VinaText is a file editor and viewer for Windows: text and code, PDFs, images, audio and video, Markdown and folders in
one tabbed workspace. Version 2.0 is a major update: a new interface, new viewers and tools, and a rewrite of how
documents are kept, searched and reported. It requires 64-bit Windows 10 (version 1607 or later) or Windows 11.

## Before you upgrade

- **Password-protected files.** Saving and opening files with a VinaText password is no longer included. Open such
  files with VinaText 1.16 and save them without a password before you move to 2.0.
- **Windows 7, 8.1 and XP** are no longer supported. Version 1.16 stays available on the releases page.
- **Portable folder.** Keep `VinaText.exe`, `VinaTextCrashReporter.exe` and `crashpad_handler.exe` together, with
  the `Packages` and `license` folders, when you copy VinaText. The Visual C++ and MFC runtime DLLs are in the folder
  too, so the Visual C++ Redistributable is no longer needed.

## New

- **Modern light and dark interface.** One theme engine colors the whole window: frame, menus, toolbars, tabs, panels,
  dialogs, viewers and tooltips. It follows the Windows light or dark mode or a theme you choose, and includes a
  Theme Designer. See [theme_engine.md](theme_engine.md).
- **Vector icons** drawn sharp at any display scale, recolored for light and dark backgrounds.
  See [icon_system.md](icon_system.md).
- **Settings Center** (Settings > Settings Center...): every setting in one searchable window, applied only when you
  choose Apply or OK. See [settings_center.md](settings_center.md).
- **Markdown preview** in a tab next to the Markdown document. See [markdown_preview.md](markdown_preview.md).
- **Minimap** next to the text, with the matches of the selected word. See [minimap.md](minimap.md).
- **Text Compare**: the differences between two files, two open documents, or a document and its saved file.
  See [text_compare.md](text_compare.md).
- **New terminal** for CMD, PowerShell and WSL tabs. See [terminal_engine.md](terminal_engine.md).
- **Unsaved documents are kept** when VinaText closes and come back, changes included, at the next start.
  See [session_snapshot.md](session_snapshot.md).
- **New PDF viewer**: thumbnails, bookmarks, search, text selection and copy, zoom and rotation.
  See [pdf_viewer.md](pdf_viewer.md).
- **New image viewer** based on the Windows Imaging Component and Direct2D. See [image_viewer.md](image_viewer.md).
- **Configurable syntax highlighting**: languages and colors are defined in files under `Packages/syntax`.
  See [syntax_engine.md](syntax_engine.md) and [language_support_report.md](language_support_report.md).
- **Crash reports kept on your computer.** If VinaText stops unexpectedly, you can review a sanitized summary and,
  only if you choose, report it on GitHub. Nothing is uploaded. See [crash_reporting.md](crash_reporting.md).
- **Clearer messages and a diagnostic log** (Output panel and log files). See [messages.md](messages.md).
- **Installer.** Besides the portable ZIP, a setup program installs VinaText for you only (no administrator
  rights) or for everyone, with a Start menu entry and an uninstaller that keeps your settings.

## Improved

- **Search All with a progress window.** Search in Files, Replace in Files and Search Files and Folders show what is
  being searched and can be stopped at any time; the results found until then are kept.
- **Search Files and Folders**: sizes in megabytes (decimals allowed, an empty box means no limit), date ranges
  that cover whole days, several filter patterns and exclusions (`*.cpp; *.h; !*_test*`), paths longer than 260
  characters, and no endless loops through folder links. It is also much faster on large folders.
- **Search in Files**: no path length limit, version-control folders skipped, open documents searched with their
  unsaved changes. See [search_audit.md](search_audit.md).
- **Opening and saving files**: safer saving, better encoding detection, and clear messages when a file cannot be
  read or written. See [file_io_audit.md](file_io_audit.md).
- **Dialogs** follow the theme and the display scale. See [dialog_modernization.md](dialog_modernization.md).

## Fixed

- VinaText could close with an error when it was closed while a question was open during the opening of a file.
  Closing now brings the question forward instead.
- A file made writable (or read-only) by another program no longer asks "Allow Editing"; the tab simply follows.
- A portable VinaText wrote its log to `%APPDATA%\VinaText\logs`; the log now goes to the `logs` folder of its
  own application data.
- Several dialogs (file information, language mode, syntax settings, image size and rename, image save options,
  PDF password) and the scroll bars of text boxes were white in the dark theme. The date boxes of Search Files and
  Folders too.
- A file kept open by another program (a log file being written) could not be opened.
- Opening a device name such as `NUL` or `CON` showed "File Deleted"; VinaText now says it opens files and folders
  only. A path longer than 259 characters is explained instead of being ignored.
- Security: the single-instance pipe refuses remote clients, DLLs are no longer looked up in the current folder,
  and the programs are built with Control Flow Guard.
- Windows 10 and 11 are declared in the program manifest, so Windows reports its real version to VinaText.

## No longer included

- Build, run and debug commands (compiler and debugger windows, breakpoints), project templates and the project
  manager.
- The embedded web browser tab.
- Saving and opening password-protected files (see "Before you upgrade").
- The Vietnamese translation of the interface.
- The Path Comparator, the Text Reference window and the "learn programming" samples.
- The old settings dialogs, replaced by the Settings Center.

## Tested

This release passed the release test suite (`tests/release`): unit, integration, functional, regression, GUI
automation, smoke, stress, performance, memory and resource leak, security, compatibility, crash recovery, and
installer and portable package tests, on Windows 11 x64.

## Licenses

VinaText is free and open source under the MIT License. The third-party components it includes, and their
licenses, are listed in [license/THIRD-PARTY-NOTICES.md](../../license/THIRD-PARTY-NOTICES.md).
