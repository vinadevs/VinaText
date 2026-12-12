# VinaText user acceptance checklist

A person, ideally someone who did not write the change, uses the release candidate like a user would. Copy this file
to `tests/release/reports/UAT-<version>.md` (for example `UAT-2.0.md`), tick every box, write a note where something
felt wrong, and sign at the end. `run_all.py` reads that file: the release is signed off when every box is ticked and
it is signed.

Use the **portable zip** (`dist/VinaText-Portable-<version>.zip`) extracted to a new folder, not the build folder, and
your own everyday files (copies of them). Do it once in the Light theme and look at the main points again in the Dark
theme. If you can, use a second PC that has never had Visual Studio installed.

## First start
- [ ] The zip extracts and `VinaText.exe` starts with a double click, without installing anything else.
- [ ] Windows does not report a missing DLL. The window opens at a sensible size and the text is sharp.
- [ ] Help > About shows the right version, and the license notices open.

## Everyday editing
- [ ] Open a text file by dragging it onto the window, and another one from File > Open. Both show correctly.
- [ ] Type, undo and redo, cut, copy and paste. Find and Replace work, including "Replace All".
- [ ] Save, close and reopen: the change is there. The tab shows `*` while there are unsaved changes.
- [ ] A file with accented or Asian characters (UTF-8 and a legacy encoding) opens and saves without damage.
- [ ] Syntax colours are right for a few languages you use (for example C++, Python, JSON, Markdown).
- [ ] Opening a large file (100 MB or more) works, and scrolling stays smooth.

## Files, folders and search
- [ ] The File Explorer pane shows your folders. Opening, renaming and creating a file from it works.
- [ ] Search Files and Folders finds files by name, size and date. Stop ends a long search.
- [ ] Search in Files finds text in a folder, and a double click opens the right line.

## Viewer features
- [ ] Images (PNG, JPG, GIF) open. Zoom and next/previous work.
- [ ] A PDF opens; pages, zoom and search in the PDF work.
- [ ] Markdown preview shows a README, and links are not followed without asking.
- [ ] Compare Files shows the differences of two versions of a file. Next and previous difference work.
- [ ] The terminal pane opens a shell in the folder of the current file.

## Safety of the user's work
- [ ] Closing with unsaved changes either asks or (with "keep the previous state" on) brings them back at the next start.
- [ ] A file changed by another program while open is reloaded, or VinaText asks first when you have unsaved changes.
- [ ] Ending VinaText from Task Manager and starting it again brings back the unsaved text.

## Look and messages
- [ ] Dark theme: no white dialogs or white boxes in the windows you used. Light theme looks normal.
- [ ] The messages you saw are clear and say what to do. None of them have spelling mistakes.
- [ ] Settings changed in the Settings Center are kept after a restart.

## Package and installer
- [ ] With the installer (if one is shipped): install for the current user, start from the Start menu, uninstall.
  Your settings are kept and the program folder is removed.
- [ ] The download link on the website points to the release's zip file.

## Notes

(Anything that felt wrong, slow or confusing, even if it is not a failure.)

Signed by:
Date:
