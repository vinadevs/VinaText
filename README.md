# VinaText

A fast, native file editor and viewer for Windows, not only a text editor: edit text and code, read PDFs, view and
edit images, play audio and video, preview Markdown, compare texts, run terminals and browse folders, all in one tabbed
workspace. In nine languages. Free and open source.

Website: https://vinatext.dev · Releases: https://github.com/vinadevs/VinaText/releases

**Light on memory, made for the AI era.** For everyday work you no longer need a heavy IDE or tool that takes 1 to 2 GB
of RAM. VinaText covers the basic operations of a working day (editing, searching, viewing, comparing, terminals) and
uses little memory, so you can spend your RAM on your AI agents. With eight everyday files open (code, text, Markdown,
JSON, a PDF and a picture), VinaText and its helper processes used about 220 MB on Windows 11 x64.

What is new in each version is in the [release notes](https://github.com/vinadevs/VinaText/releases).

![VinaText with the File Explorer, document tabs and the C++ editor with its minimap (dark theme)](doc/images/screenshots/dark-workspace.png)

## Screenshots

| | |
|---|---|
| ![Markdown preview](doc/images/screenshots/markdown-preview.png) **Markdown preview** | ![PDF viewer with page thumbnails](doc/images/screenshots/pdf-viewer.png) **PDF viewer** |
| ![Image viewer](doc/images/screenshots/image-viewer.png) **Image viewer** | ![Text Compare, side by side](doc/images/screenshots/text-compare.png) **Text Compare** |
| ![Search in files with the results list](doc/images/screenshots/search.png) **Search in files** | ![Light theme](doc/images/screenshots/light-workspace.png) **Light theme** |

![AI Prompt Studio: sections, form and the finished prompt](doc/images/screenshots/prompt-studio-dark.png)

![Settings Center](doc/images/screenshots/settings-center.png)

The screenshots show a generated demo project (`tools/screenshots/make_demo.py`), captured from the Release build with
`tools/screenshots/capture.py`.

## Features

- **Text and code**: Scintilla-based tabs, multiple selections, syntax highlighting configured by files, folding,
  auto completion, encodings and line endings, a minimap, and search and replace in files.
- **Viewers**: PDF (thumbnails, bookmarks, search, copy), images (zoom, rotate, adjust, crop, resize, save), audio and
  video, Markdown preview, and Text Compare. Word, Excel and PowerPoint files (`.docx`, `.xlsx`, `.pptx`) open in a
  read-only viewer for reading, searching and copying (not a full Office replacement: see
  [doc/dev/office_viewer.md](doc/dev/office_viewer.md)). ZIP, RAR and 7z archives open in a read-only viewer too:
  browse, search and preview the files in them without extracting. It does not create, change or extract archives
  (see [doc/dev/archive_viewer.md](doc/dev/archive_viewer.md)).
- **AI Prompt Studio**: writes one structured input file for an AI model from 240 templates, forms and the content of your
  files, and exports it as Markdown, JSON or text. It works offline and contacts no AI service
  (see [doc/dev/prompt_studio.md](doc/dev/prompt_studio.md)).
- **Workspace**: File Explorer with search by name, type, size and date; CMD, PowerShell and WSL terminal tabs;
  unsaved documents kept between sessions.
- **Appearance**: light and dark themes that follow Windows, a Theme Designer, vector icons for every display scale,
  and the Settings Center.
- **Nine languages**: English, Vietnamese, Simplified Chinese, Japanese, Korean, Spanish, French, German and Russian, for
  every window, viewer and message. Change it in Settings > Language without a restart. The translations were written with
  AI assistance and have not been reviewed by native speakers yet: corrections are welcome and need no C++ build
  (see [doc/dev/localization.md](doc/dev/localization.md)).
- **Privacy**: crash reports stay on your computer. Nothing is uploaded unless you choose to report a crash on
  GitHub yourself. See [doc/dev/crash_reporting.md](doc/dev/crash_reporting.md).
- **Software updates**: VinaText automatically checks GitHub for new releases and notifies users when a newer version
  is available. VinaText does not automatically download or install updates. Once a day it asks GitHub for the latest
  release (no identifier, no statistics); turn it off in Settings Center > General > Software updates. See
  [doc/dev/release_checker.md](doc/dev/release_checker.md).

## Requirements

- 64-bit Windows 10 (version 1607 or later) or Windows 11. Nothing else needs to be installed: the Visual C++ and MFC
  runtime comes with VinaText.
- The Markdown preview and the Word document view use the Microsoft Edge WebView2 Runtime (part of Windows 11, installed on most Windows 10
  systems).
- Media playback uses the Windows Media Player component and the codecs installed on the system.

## Install

The current version is 2.3, released on 29 December 2026. Download it from the
[releases page](https://github.com/vinadevs/VinaText/releases):

- **Installer** (`VinaText-Setup-x64-2.3.exe`): installs for you only (no administrator rights) or for everyone, with
  a Start menu entry and an uninstaller. Your settings are kept when you uninstall.
- **Portable ZIP** (`VinaText-Portable-2.3.zip`): extract the whole archive into a writable folder and run
  `VinaText.exe`. Settings stay in the `AppData` folder next to it. Keep the programs and folders of the archive
  together.

Both hold the same files. `SHA256SUMS.txt` on the release page has their checksums (`Get-FileHash <file>` in
PowerShell).

## Build

- Visual Studio 2022 (Community, Professional or Enterprise) with the **MSVC v143** build tools, **C++ MFC** and
  **C++ ATL** for v143, and a Windows 10 or 11 SDK.
- Open `VinaText.sln` and build the **Release | x64** configuration, or from a Developer Command Prompt:

  ```
  msbuild VinaText.sln -p:Configuration=Release -p:Platform=x64 -m
  ```

- Once after cloning, run `python tools/prompts/build_templates.py`: it writes the prompt templates into `Packages`.
- The output goes to `bin\x64\Release`. The build also produces `VinaTextCrashReporter.exe` and copies
  `crashpad_handler.exe`, `VinaTextArchive.dll` (the archive library) and the `license` folder next to `VinaText.exe`. Ship these together.
- Google Crashpad is linked from `include/crashpad` and `lib/<Configuration>/x64/crashpad`
  (`tools/crashpad/update_crashpad.py` updates it). See [doc/dev/crash_reporting.md](doc/dev/crash_reporting.md).
- `VinaTextArchive.dll` is 7-Zip 26.06 built with decoders only, from `tools/archive`
  ([how to build it](tools/archive/README.md)).

## Tests

The tests are in `tests/` (one folder per area). Python tests start the Release build with temporary data and restore
the application data afterwards. Close any running VinaText first.

The release test suite runs every category (unit, integration, functional, regression, GUI, smoke, stress,
performance, leaks, security, compatibility, crash recovery, package) and writes a report with a sign-off sheet:

```
python tests/release/run_all.py
python tests/release/run_all.py --only smoke,gui
```

See [tests/release/README.md](tests/release/README.md). Single areas run on their own too, for example
`python tests/search/search_test.py` or `python tests/settings/run.py`.

## Release

`tools/release/release.py` prepares a release (needs Visual Studio 2022 and Inno Setup 6):

```
python tools/release/release.py --set-version 2.3   # once: the version in the programs, installer and website
python tools/release/release.py                     # check, build, test, portable zip, installer, release text
```

The files to upload are written to `dist/<version>/`: `VinaText-Setup-x64-<version>.exe`, `VinaText-Portable-<version>.zip`,
`SHA256SUMS.txt`, and `release-notes-<version>.md` for the GitHub release. Nothing is published by the tool. The
website download links expect the tag `v<version>` and exactly these file names.

## Documentation

Design notes and guides are in [doc/](doc): themes, icons, settings, syntax engine, Markdown preview, minimap, Text
Compare, terminal, PDF, image, Office and archive viewers, AI Prompt Studio, session restore, messages and logging, crash reporting.

## Source folders

- `src`: application source code (`src/CrashReporter`: the crash reporter program)
- `include`, `lib`: third-party headers and libraries
- `res`: resources (icons, bitmaps)
- `bin`: build output and the `Packages` data folder (languages, syntax, themes)
- `doc`: documentation
- `tests`: automated tests
- `tools`: build, release, icon, menu, message, screenshot, settings, symbol and syntax tools
- `installer`: Inno Setup script (built by `tools/release/release.py`)
- `webpage`: project website
- `license`: VinaText license and third-party licenses

## Contributing

Bug reports and pull requests are welcome on GitHub. Please do not attach crash dumps or files with personal data to
public issues; the Crash report form explains what is safe to share.

## License

VinaText is released under the [MIT License](license/License-VinaText.txt). It includes third-party components under
their own licenses: see [license/THIRD-PARTY-NOTICES.md](license/THIRD-PARTY-NOTICES.md).
