# VinaText 2.2 release notes

Released on 26 December 2026.

VinaText is a file editor and viewer for Windows: text and code, PDFs, images, audio and video, Markdown, Office
documents, archives and folders in one tabbed workspace. Version 2.2 keeps the File Explorer up to date with changes made
outside VinaText and fixes several commands. It requires 64-bit Windows 10 (version 1607 or later) or Windows 11.

## Before you upgrade

- **Settings and sessions** of version 2.1 are kept.
- **Portable folder.** Replace the whole folder, not only `VinaText.exe`. Keep the `AppData` folder next to
  `VinaText.exe`; it holds your settings.

## Changed

- **One place for the settings: Settings > Settings Center....** The menu commands that opened one page of it are
  gone: View > Minimap > Minimap Settings..., Document > Edit > Spelling > Spelling Language..., Markdown > Markdown
  Settings..., Compare > Text Compare Settings..., Prompt > Prompt Studio Settings... and Settings > File Explorer
  Settings..., and the settings commands in the right-click menus of the minimap and of Text Compare. Those settings
  are where they were in the Settings Center (Text Editor, Markdown, Text Compare, Prompt Studio, Workspace). The View
  menu shows Show Minimap directly instead of a Minimap submenu.

## Improved

- **The File Explorer follows changes made by other programs.** Files and folders that are created, renamed or deleted
  in Windows Explorer, a terminal, a build or a `git checkout` appear in the tree or leave it within about a second.
  Only the folders that changed are updated: expanded folders, the selection and the scroll position stay as they
  were. When the selected item is deleted, the selection moves to its folder, so no other file is previewed by
  accident. Many changes at once (a build, an unzip) lead to one update. Workspace > Refresh Explorer Automatically
  turns it off.
- **Folders in the workspace can be deleted while they are shown.** VinaText watches only the top folders of the tree
  (the workspace folder and the folders added to it), with their subfolders. Before, a folder shown in the tree could
  stay in use, and Windows could ask for administrator permission to delete it or its parents.
- **Refresh keeps the tree as it was.** Expanded folders, the folders added to the workspace, the selection and the
  scroll position are kept. Before, Refresh collapsed the tree and dropped the added folders.

## Fixed

- The tree no longer missed changes after a document was saved, until another item was clicked.
- VinaText no longer stopped responding when a folder holding a file open in preview mode was deleted outside
  VinaText.
- View > Margins > Line Numbers can hide the line numbers again: they came back at once.
- Workspace > Reveal Active File in Explorer (Ctrl+Shift+Q) selects the active file in the File Explorer again. In the
  tree, Ctrl+Shift+Q still goes back to the editor.
- Document > Remove Block Comment (Ctrl+Shift+K) now finds a closing `*/` that follows punctuation without a space, as
  in `int b;*/`.
- Typing a letter in the File Explorer selects the next item whose name starts with it again. Before, only letters
  without a Ctrl shortcut in the tree, such as A, did.
- New File in the File Explorer no longer added an item to the tree when Windows could not create the file.

## Tested

This release passed the automated release test suite (`tests/release`): unit, integration, functional, regression, GUI
automation, smoke, stress, performance, memory and resource leak, security, compatibility, crash recovery, and
installer and portable package tests, on Windows 11 x64. New in this version: tests of the File Explorer tree, and
functional tests for the commands of the Document, View, Workspace, Image, PDF and Media menus, the tab and tab group
commands, encodings and line endings, and the File Explorer context menu. Commands that need the clipboard, a web
browser, a console or Windows Explorer are checked by hand.

## Known issues

- View > Split View opens a second window with its own copy of the document: changes made in one window are not shown
  in the other. Edit and save in one window only.
- Renaming an open file in the File Explorer closes its tab. Open the file again after the rename.

## Licenses

VinaText is free and open source under the MIT License. The third-party components it includes, and their
licenses, are listed in [license/THIRD-PARTY-NOTICES.md](../../license/THIRD-PARTY-NOTICES.md). No component was added
or updated in this version.
