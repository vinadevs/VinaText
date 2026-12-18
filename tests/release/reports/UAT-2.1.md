# VinaText user acceptance checklist

A person, ideally someone who did not write the change, uses the release candidate like a user would. Copy this file
to `tests/release/reports/UAT-<version>.md` (for example `UAT-2.1.md`), tick every box, write a note where something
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

## Office documents (read-only viewer)
Use copies of real Word, Excel and PowerPoint files you know well. Nothing in this section may be ticked from the
automated tests: it needs a person looking at the result. Note any file that looks clearly wrong (and what was wrong).
- [ ] UAT-OFFICE-001: A Word file (.docx) with headings, lists, a table, a picture and accented or Asian text reads
  correctly in one continuous page. Find, zoom and Copy of selected text work.
- [ ] UAT-OFFICE-002: An Excel file (.xlsx) shows the values Excel shows (dates, money, percentages), including the
  first rows and columns kept in place when frozen. Sheet tabs, Go To (for example `B12` or `Sheet2!A1`) and Copy of a
  range into another program work. Formulas show in the formula bar; nothing is recalculated.
- [ ] UAT-OFFICE-003: A PowerPoint file (.pptx) shows the slides close to PowerPoint, with pictures, shapes and tables.
  Thumbnails, next and previous slide, speaker notes and Fit work. Content that cannot be shown is reported in the bar.
- [ ] UAT-OFFICE-004: Nothing can be changed: typing does nothing, Save, Cut, Paste and Undo are unavailable, closing
  never asks to save, and the file's modified date is the same after closing.
- [ ] UAT-OFFICE-005: An old `.doc`, `.xls` or `.ppt` file, a password-protected file and a damaged file each give a
  clear message and leave no empty tab. A link in a document opens only after clicking it and confirming.
- [ ] UAT-OFFICE-006: A large workbook (100,000 rows or more) and a presentation with many slides open without the
  window freezing, and scrolling stays smooth. Dark and Light themes both look right in the viewer.

## Archives (read-only viewer)
Use copies of real archives you know well, from different programs. Nothing in this section may be ticked from the
automated tests: it needs a person looking at the result.
- [ ] UAT-ARCHIVE-001: A ZIP, a RAR and a 7z file open in a tab, on a PC without WinRAR and 7-Zip. The folders, names (also
  accented and Asian ones), sizes and dates are those that Windows or another program shows.
- [ ] UAT-ARCHIVE-002: Going through the folders with the tree, double-click, the path bar, Back, Forward and the keyboard
  (Backspace, Alt+Left) feels natural. Hiding the tree and the preview works, and they stay hidden at the next start.
- [ ] UAT-ARCHIVE-003: Searching while typing finds the files you expect; the choices (match case, current folder, type)
  and sorting by each column work.
- [ ] UAT-ARCHIVE-004: A text file, a picture, a PDF, a Word, an Excel and a PowerPoint file from an archive read correctly in
  their own tab. The title shows which archive they come from.
- [ ] UAT-ARCHIVE-005: Music and video from an archive play, and stop when the tab is closed.
- [ ] UAT-ARCHIVE-006: Nothing can be changed: there is no way to add, rename, delete, save or extract, closing never asks to
  save, and the archive's modified date is the same afterwards. A program in an archive is never started.
- [ ] UAT-ARCHIVE-007: Archives with a password (also one that hides its file names) ask for it in clear words, tell when it
  is wrong, and can be cancelled.
- [ ] UAT-ARCHIVE-008: A damaged file, a file that is not an archive and a set with a missing part each give an
  explanation you understand.
- [ ] UAT-ARCHIVE-009: A large archive (several GB, or 100,000 files and more) opens without the window freezing; opening a
  file from a large solid RAR or 7z can be stopped.
- [ ] UAT-ARCHIVE-010: Dark and Light themes, 100 %, 150 % and 200 % display scale, and use with only the keyboard and with a
  screen reader (Narrator) are all acceptable.

## AI Prompt Studio
Use a real task of yours. Nothing in this section may be ticked from the automated tests.
- [ ] UAT-PROMPT-001: A template for your own field is easy to find (categories, search, tags), and its questions make sense
  to somebody who works in that field.
- [ ] UAT-PROMPT-002: The prompt made with it, given by you to the AI models you use (a Markdown file and Copy Prompt), leads
  to a useful answer. The model uses the attached files and says which one it means.
- [ ] UAT-PROMPT-003: Copy Prompt and paste into another program gives exactly the text of the preview.
- [ ] UAT-PROMPT-004: Files from your work (code, a PDF, a Word and an Excel file) are added with Files and with drag and drop,
  and their text in the preview is right. Add Selection from Editor asks which prompt when several are open.
- [ ] UAT-PROMPT-005: Sections are moved with the mouse and the keyboard, renamed and turned off. Undo brings back each step.
- [ ] UAT-PROMPT-006: The problems listed under the preview are understandable, and a click leads to the right place.
- [ ] UAT-PROMPT-007: A template made in the Template Designer, or copied from a built-in one, does what you planned, also
  after exporting it and importing it on another PC.
- [ ] UAT-PROMPT-008: A professional read some of the medical, legal, finance and engineering templates and found their
  limits and review instructions appropriate.
- [ ] UAT-PROMPT-009: Dark and Light themes, 100 %, 150 % and 200 % display scale, only the keyboard, and a screen reader
  (Narrator) are all acceptable.

## Languages
Nothing in this section may be ticked from the automated tests. Where it says a native speaker, write the name and the language.
- [ ] UAT-LOC-001: A new installation starts in English.
- [ ] UAT-LOC-002: Settings > Language shows the nine languages with their own names. Apply changes VinaText at once, Cancel
  does not, and the language is kept after a restart.
- [ ] UAT-LOC-003: A native speaker of each language used the menus, the settings and one viewer, and found the words natural and
  correct: Vietnamese [ ] Chinese [ ] Japanese [ ] Korean [ ] Spanish [ ] French [ ] German [ ] Russian [ ].
- [ ] UAT-LOC-004: The language changes while a document has unsaved text: the text, the selection and undo are as before.
- [ ] UAT-LOC-005: The language changes while a command runs in a terminal and while a video plays: both go on.
- [ ] UAT-LOC-006: In German, French and Russian, no text is cut off in the windows you use, at 100 %, 150 % and 200 % scale.
- [ ] UAT-LOC-007: Chinese, Japanese and Korean texts have no boxes instead of characters, also in the status bar.
- [ ] UAT-LOC-008: Messages (save question, an error, a question with a number of files) are complete sentences of the language.
- [ ] UAT-LOC-009: Documents, names of files and output of the terminal are never translated.
- [ ] UAT-LOC-010: Dark and Light themes look the same in every language. Alt + letter opens the menus.
- [ ] UAT-LOC-011: The installer offers the languages, an upgrade keeps the language, and the crash report window has the same language.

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

Prepared by Claude Code on 2026-12-16. This is preparation, not acceptance: no box was ticked.
Looked at screenshots of the program from the portable zip (synthetic files, Light and Dark, 1 display scale):
- From an archive: Word, Excel, PowerPoint, PDF, picture, Markdown source, Python file and an MP4 video were shown.
  The video was seen playing; its sound was not checked. RAR 5 and solid 7z lists were shown. The archives were unchanged.
- Found and fixed this way: a PDF from an archive opened as raw text; a picture from an archive showed
  "Reading folder..." without end and "0 bytes".
Not looked at: real files, sound, dragging and typing by hand, other display scales, Narrator, the installer, a second PC.
The Prompt Studio and language sections were added on 2026-12-18; nobody has gone through them yet.

(Anything that felt wrong, slow or confusing, even if it is not a failure.)

Signed by:
Date:
