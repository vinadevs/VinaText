# Text Compare

A read-only viewer that shows the differences between two texts in a tab: **a.cpp ↔ b.cpp**. It compares files,
open documents (including their unsaved changes) and a document with its saved file. Nothing in the viewer can change
a text: there is no editing, merging, applying, reverting or saving, and the tab is never marked as modified.

## Opening a comparison

| From | Command |
|---|---|
| Menu *Compare* | *Compare Files...* (the dialog), *Compare Open Documents...*, *Compare Active File* > *With File...* / *With Saved Version* / *Select for Compare* / *With Selected*. The other commands of a comparison are grouped under *Navigate*, *View*, *Options* and *Copy* |
| Tab context menu of a text document, *Compare* group | *With Saved Version*, *With File...*, *Select for Compare*, *With Selected (name)* |
| File Explorer, two files selected | *Compare Selected Files* |
| File Explorer, one file selected | *Select for Compare*, *Compare with Selected (name)* |

The **Compare Files** dialog takes two paths, either typed, browsed or chosen from the open documents (*Open document:
name*). It has a swap button and the ignore options, and it checks both sides before it closes. A missing file, a
folder, a binary file, a file over the size limit or the same source on both sides is reported in the dialog.

When a file is open with unsaved changes, its current text is compared, not the file on disk. *Compare with Saved
Version* compares the file on disk (**(saved)**, left) with the document (**(working copy)**, right).

Opening the same comparison again activates the existing tab and compares again.

## The viewer

* **Side by side**: original left, modified right, aligned line by line. Where one side has no line, a shaded
  placeholder keeps the two sides level. Lines whose text is equal but whose line endings differ stay side by side and
  carry a small `CRLF` / `LF` note.
* **Unified**: one pane, `−` lines of the original above `+` lines of the modified text, two line-number columns, and
  an `@@ -a,n +b,m @@` header above each block of lines.
* Deleted lines are red with a `−` marker, inserted lines are green with a `+` marker. In modified lines the changed
  words (or characters) are highlighted more strongly. Color is never the only cue: markers, line numbers and
  placeholders show the same thing.
* Syntax highlighting comes from the editor's language of each file (setting). Unified lines of the original keep no
  colors when the two files have different languages.
* Unchanged lines collapse into a `⋯ N unchanged lines` row. Double-click it or press **Enter** to expand it.
* The ruler at the right shows where all the differences are. Click it to scroll there.
* The header line shows, for each side: label, name, encoding, line ending, line count and folder.
* The status at the top right shows **Difference N of M** and the counts of removed and added lines.
* A banner explains special results: identical texts, texts that differ only in encoding, only in line endings or only
  in the final newline, equivalence under the options, a source that changed or disappeared, a cancelled
  comparison, simplified regions.

## Commands

| Action | Keys | Toolbar / menu |
|---|---|---|
| Next / previous difference | **F7** / **Shift+F7**, **Alt+Down** / **Alt+Up**, **Alt+F5** / **Shift+Alt+F5** | arrows |
| First / last difference | | ⇤ ⇥ |
| Side by side / unified | | the two layout buttons |
| All lines / with context / changes only | | *Context* menu (context lines: setting) |
| Expand section / all, collapse all | **Enter** on a collapsed row; double-click | *Context* menu, context menu |
| Refresh (compare again) | **F5** | ⟳ |
| Swap sides | | *Swap* |
| Options (ignore whitespace, case, blank lines, line endings; word / character / no inline highlighting) | | *Options* menu |
| Find | **Ctrl+F**, **F3** / **Shift+F3**; match case, whole word, regular expression; scope both / original / modified | 🔍 |
| Go to line (original or modified) | **Ctrl+G** | |
| Copy selection | **Ctrl+C**, **Ctrl+Insert** | context menu |
| Select all | **Ctrl+A** | context menu |
| Copy line, difference (unified diff), all differences, path of either side | | context menu |
| Open the original / modified in the editor | | context menu |
| Summary (counts, options, timings) | | 📄 |
| Cancel a running comparison | **Esc** | banner |

Copying never includes placeholders, collapsed-row labels or hunk headers. A selection over a collapsed section copies
its hidden lines. Search runs over the full texts: a match inside a collapsed section expands it. Replace does not
exist.

## Read-only guarantee

* The panes are read-only Scintilla controls without undo history. Typing, IME input, paste, cut, delete, drag and drop
  and every editing command (also sent as messages) leave the text unchanged. **Ctrl+V**, **Ctrl+X**, **Ctrl+Z**,
  **Ctrl+Y** and **Shift+Insert** are swallowed.
* The comparison document has no file and refuses Save, Save As and the modified flag. Closing it never asks to save.
* Sources are read with shared read access only. Open documents are read through a snapshot of their text. Nothing is
  written anywhere except the settings.

The integration tests check this with every edit path above and SHA-256 hashes of the source files before and after.

## Changes of the sources

The viewer keeps a snapshot of each side. Every 1.5 s it checks the files' size and time and the documents' change
counters:

* With *Compare again when a source changes* off (default), the banner says the comparison is outdated; **F5**
  compares again.
* With it on, the viewer compares again by itself.
* A source document closed while compared: the comparison continues with its file, if it has one.
* A document renamed or saved under another name: the comparison follows it.
* A file deleted or unreadable: the last result stays visible and the banner says what happened.

## Options and settings (Settings Center > Text Compare)

| Section | Setting | Default |
|---|---|---|
| View | Default view | Side by side |
| | Unchanged lines | Show changes with context |
| | Context lines | 3 |
| | Show the difference ruler | on |
| | Syntax highlighting | on |
| | Compare again when a source changes | off |
| Comparison | Changes within lines | Changed words |
| | Line alignment | Patience, then Myers |
| Default options | Ignore leading whitespace / trailing whitespace / whitespace changes / all whitespace / blank lines / case / line endings | off |
| Limits | Largest file to compare (MB) | 64 |

The *Options* menu of a comparison changes only that comparison.

| Option | Meaning |
|---|---|
| Ignore leading whitespace | indentation is not compared |
| Ignore trailing whitespace | spaces and tabs at line ends are not compared |
| Ignore whitespace changes | any run of spaces/tabs equals any other (`git diff -b`) |
| Ignore all whitespace | spaces and tabs are not compared (`git diff -w`) |
| Ignore blank lines | empty and whitespace-only lines never make a difference |
| Ignore case | letters compared without case (all Unicode letters, by the Windows lowercase mapping) |
| Ignore line endings | CRLF, LF, CR and a missing final newline are equal |

Equal under the options is not identical: the banner says so, and lines that differ only in ignored ways are not
marked.

## Encodings and line endings

Files are read with the editor's own loader: BOM detection, UTF-8, UTF-16 LE/BE and the code pages the editor knows.
Both sides are compared as UTF-8 text. A file in UTF-16 and the same text in UTF-8 compare as identical, and the
banner names the two encodings. Mixed line endings in one file are kept per line. A missing final newline is a
difference unless line endings are ignored. Empty files compare normally.

A file with NUL bytes and no UTF-16 BOM is treated as binary and refused.

## Engine (src/TextDiff.h, src/TextDiff.cpp)

The engine is independent of MFC and of the viewer:

1. Lines become keys (the options applied) and are interned to integers.
2. The common start and end are removed.
3. **Patience**: lines that occur exactly once on each side are aligned (longest increasing subsequence), and the
   regions between them are compared recursively.
4. **Myers** O(ND), linear space, on each remaining region. Lines that do not occur on the other side are removed
   first, which makes completely different files fast. A region whose work exceeds the limit (`costPerLine` × lines)
   is shown as replaced, and the banner says it was simplified.
5. Inside each difference, lines that are equal apart from whitespace and line endings are aligned beside each other.
   The others are paired in order and get word or character diffs (UTF-8 aware, never splitting a code point).

It runs on a worker thread with a cancel flag and a generation number: a result that arrives after a newer request
is dropped. The view keeps only indexes into the two texts. Panes are filled once per layout or collapse change, and
margins and syntax colors are produced only for the lines on screen.

## Performance (Debug build, this machine)

| Case | Time |
|---|---|
| 200,000 lines, 241 differences: read, compare, display | 122 ms + 790 ms + 108 ms |
| same, *Show all lines* (200,000 display lines) | 260 ms |
| same, jump to last difference | 36 ms |
| same, find (201 matches) | < 100 ms |
| Engine alone, Release: 200,000 lines / 6,267 differences | 71 ms |
| Engine alone, Release: 100,000 completely different lines | 168 ms |

## Tests

| Test | Command |
|---|---|
| Engine unit tests (84): algorithms, options, Unicode, inline diff, alignment, limits, random round-trips | `python tests/textdiff/run.py [--release]` |
| Viewer integration (76): entry points, navigation, layouts, collapsing, options, find, copy, read-only attack with hashes, source changes, close and delete, encodings, binary, stress, dialog | `python tests/textdiff/compare_test.py` (Debug) |
| Release smoke: opens a comparison from tab commands, commands, close without prompt | `python tests/textdiff/release_smoke.py` |
| Screenshots of both layouts in light and dark theme | `python tests/textdiff/smoke.py` (Debug) |

The integration tests use the Debug-only test hook (`VinaText.Test.ThemeStep`, step 24), send window messages only to
the test instance, write copies to a file instead of the clipboard, and restore AppData and the dialog's saved state.

## Limitations

* No merge, apply, revert or edit: by design.
* Two texts only; folder comparison is not supported.
* The side-by-side panes always split 50 / 50.
* Moved blocks are shown as a deletion and an insertion, not as a move.
* Files over the size limit (default 64 MB) and binary files are refused.
* Syntax highlighting is off for files above the editor's large-file threshold, and for unified lines of the original
  when the two files have different languages.
* Drag and drop of files onto the viewer is not supported.
