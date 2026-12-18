# File I/O, encoding and document lifecycle: audit (phase 1-2)

Scope of this phase: opening (`CEditorCtrl::LoadFile`), encoding detection, decoding, saving
(`CEditorCtrl::SaveFile`, `CEditorDoc::OnSaveDocument`, Save As, Save All, backup on exit, MFC autosave),
external change monitoring (`CEditorView::WatchFileSystemState`), Close All and exit. Data loss first.

Method: code reading, then scripted reproduction against the running Release build (real files on disk,
SHA-256 / byte comparison, the real dialogs and commands), fix, and the same scripts again on Release and Debug.
Every test folder is isolated (`D:\vt_io_tests`, a scratch folder, `%LOCALAPPDATA%\vt_io_tests`).

## Findings

Severity: Critical = data loss without the user doing anything wrong, High = corruption or wrong content,
Medium = wrong behavior with a workaround, Low = minor.

### Fixed and verified

| # | Sev. | Finding | Root cause | Evidence | Test |
|---|---|---|---|---|---|
| F-01 | Critical | Saving any file under `%LOCALAPPDATA%` (which includes `%TEMP%`: files opened from a zip, many application settings) writes an **empty file** and marks the document saved. MFC autosave files were empty too, so crash recovery restored nothing | `OnSaveDocument` treated every path starting with the MFC autosave folder (`%LOCALAPPDATA%`) as an autosave and called `CDocument::OnSaveDocument`, which serializes nothing | reproduced: 23 of 24 test files became 0 bytes in `%TEMP%` | round trip inside TEMP 24/24, T4 |
| F-02 | Critical | On Windows with the UTF-8 system code page, a Windows-1252 file has its accented letters replaced by U+FFFD on save | Undetected 8-bit text decoded with `CP_ACP` (= UTF-8) non-strictly | reproduced (`E2` -> `EF BF BD`) | round trip `cp1252.txt` |
| F-03 | Critical | Invalid UTF-8 bytes are replaced by U+FFFD on save | Same lossy decode path | reproduced | round trip `invalid-utf8.txt` |
| F-04 | Critical | A file changed by another program is reloaded **over unsaved edits**, without asking | `WatchFileSystemState` ignores `IsModified()` | reproduced | T1 |
| F-05 | Critical | Close All with exactly one modified document closes it **without asking** | The question was only asked for more than one modified document; the others were marked unmodified | reproduced | T3 |
| F-06 | High | A failed save could leave an empty file and a document marked as saved | `SaveFile` truncated the target (`CREATE_ALWAYS`) before encoding; `SaveFileWithEncoding` returned `TRUE` even when writing failed | code reading | T5, T6 (file intact, document still modified) |
| F-07 | High | UTF-32 files: wrong text on load (last characters lost after supplementary characters), different bytes after save | UTF-16 unit count vs code point count mixed up in both directions; BOM always written | reproduced | round trip `utf32*.txt` |
| F-08 | High | A UTF-16 surrogate pair across the 128 KB read block is corrupted | Each block converted alone | reproduced | round trip `utf16-boundary.txt` |
| F-09 | High | Saving characters a code page can not store: `?` written, or raw UTF-8 bytes mixed into the ANSI file | `SaveAsOther` | code reading | T6: refused, character and line reported, file unchanged |
| F-10 | Medium | Every save failure offered "Access denied - restart as administrator" | `UseAdministrationHandler` called for any failure | reproduced | T5, T6 (real error shown; admin prompt only for access denied) |
| F-11 | Medium | Deleted file, "keep it": the file was rewritten immediately; nothing protected a modified document from later prompts | Design | reproduced (behavior) | T2: kept, not rewritten, asked once, Save recreates it |
| F-12 | Medium | Saving over a file changed on disk since loading did not warn | No revalidation before writing | reproduced | T1 (confirmation, external version kept on No) |
| F-13 | Low | A short file with one NUL byte was shown as UTF-16 | 1-in-50 NUL heuristic | reproduced | round trip `embedded-nul.txt` |

### Fixed, verified only by code review / build (no dedicated test)

| # | Sev. | Finding | Fix |
|---|---|---|---|
| F-14 | Medium | Every reload leaked the previous document (its loader reference was never released) | Released after a successful load |
| F-15 | Medium | A read error or out-of-memory during loading produced a truncated document and `LoadFile` returned `TRUE`; the previous content was already gone (reload) | Load fails, the previous document is restored |
| F-16 | Medium | BOM flag and line-ending format of the previous file were kept on reload; the uchardet path skipped BOM detection and read the whole file a second time | State reset per load; BOM first; uchardet on the first 128 KB block |
| F-17 | Medium | "Save as UTF-16 / UTF-32" wrote UTF-16 without a byte order mark (not recognizable when reopened) | BOM by default for UTF-16/32 conversions |
| F-18 | Medium | Save As onto a file open in another tab: only checked for untitled documents, by path text | Checked by file identity; that tab must be closed first (Cancel aborts the Save As) |
| F-19 | Medium | Exit with "save all": failed or cancelled saves were ignored and the application quit | Asks before quitting with unsaved documents |
| F-20 | Low | Failed Save As left the new file name as tab title | Title restored |
| F-21 | Low | Hidden and system files were opened read-only | Only the read-only attribute makes a document read-only |

### Not reproduced

- Deleting an open modified file and answering "No" closes it, but MFC asks "Save changes?" first: not silent.
- Exit with modified documents (default setting "auto save files when closing"): named files were saved, untitled ones written to `AppData\backup\<title> (autosaved)`; content verified (T7). Replaced in 2.0 by the session snapshot (`doc/dev/session_snapshot.md`): files are no longer written on exit.

## Changes

| File | Change |
|---|---|
| `src/FileIO.h/.cpp` (new) | `WriteFileSafely`: temporary file in the same folder, every write checked, flushed, `ReplaceFileW` (keeps attributes, ACL, streams, encryption, compression); rename fallback; symbolic links written through; hard-linked files and folders without create rights written in place with the previous content kept for rollback; read-only/hidden/system lifted and restored; never a destructive fallback. `IsSameFile` (volume serial + file index). `ErrorText` |
| `src/Editor.cpp/.h` | Loader: state reset, BOM before detection (longer marks first), NUL/UTF-16 structural check, strict UTF-8, uchardet on the first block, strict legacy decode with raw-byte fallback, Windows-1252 as "ANSI" when the system code page is UTF-8, surrogate carry, UTF-32 fixes, lossy decode = read-only + warning, failure restores the previous document, reload leak fixed. Saver: `EncodeDocument` (whole document, strict, round-trip check per code page, BOM policy), `WriteDocumentToFile` (no state change: autosave / copy), `SaveFile` reports failures and sets the save point only after a successful write. Old `SaveAs*` encoders removed |
| `src/EditorDoc.cpp/.h` | Exact MFC autosave detection and real autosave content; overwrite confirmation when the file changed on disk; real error messages; Save As conflict by file identity; deleted-but-kept documents saved to their path |
| `src/EditorView.cpp/.h` | External change with unsaved edits asks (default: keep mine); deleted file kept without rewriting, asked once |
| `src/AppUtil.cpp/.h`, `src/VinaTextApp.cpp` | Close All asks for one modified document too and never closes a document whose save failed; Save All returns whether everything was saved; exit asks when saves failed |
| `src/SearchFileText.cpp` | (previous phase) Replace in Files writer; shares the policy, not yet the code (see below) |

## Validation (executed)

Release and Debug x64, Windows 11, system code page 65001 (UTF-8), NTFS.

| Suite | Before | After Release | After Debug |
|---|---|---|---|
| Byte round trip outside `%TEMP%` (25 files: empty, LF, CRLF, mixed, no final EOL, UTF-8 ± BOM, BOM only, U+FEFF inside, UTF-16 LE/BE BOM, UTF-16 LE no BOM, UTF-32 LE/BE, Windows-1252, Windows-1258, Shift-JIS, GB18030, Big5, EUC-KR, invalid UTF-8, embedded NUL, UTF-16 and UTF-8 block boundaries) | 19/24 identical (1258 case added later) | 25/25 identical | 25/25 identical |
| Same inside `%TEMP%` | 1/24 (empty files) | 24/24 | — |
| Decoded text equal to the original | 18/24 | 23/25 (1258 shown as ANSI; invalid UTF-8 has no reference text) | 23/25 |
| Lifecycle T1-T7 (external change, deletion, Close All, `%LOCALAPPDATA%`, locked file, unencodable text, exit) | T1, T3, T4 failed | 26/26 checks | 21/21 (T7 not run) |
| Earlier suites: search/replace 20, Replace in Files 12, Search in Files 8, comments 47, editor functions 72 | — | all passed | — |

The round trip forces a real write (an edit and its reversal leave the text unchanged but modified), so a no-op save
can not hide an encoder bug.

Not tested: disk full, write failure after partial output, network shares, removable media, long paths over 260
characters, symbolic links and hard links (code paths exist), the MFC interval autosave and crash recovery
(the autosave writer is the tested `WriteDocumentToFile`, the timer was not waited for), UTF-16 BE without BOM,
ISO-2022-JP, files over 128 MB, memory growth / handle counts. **No benchmark was run**; no performance claim is made.

## Known limitations

- **Detection**: Windows-1258 (and other 8-bit code pages uchardet does not report) open as "ANSI" (Windows-1252 on
  a UTF-8 system): the bytes are preserved; Document > Encoding > Reload with Character Set shows the right text (verified, E1).
- Conversion to legacy code pages and UTF-16/32 holds the whole document in memory (document + converted copy).
- An undecodable file is opened read-only with a warning; Document > Encoding > Reload as / with Character Set reads it again with another encoding.
- Replace in Files (`SearchFileText::Save`) and the editor save use the same policy but two implementations; to be merged into `FileIO`.
- Reload discards the undo history (existing policy, now documented).

## Encoding menu, EOL conversion, Save a Copy As, status bar (phase 3)

### Commands

| Menu | Command | What it does |
|---|---|---|
| Encoding | Reload as ANSI / UTF-8 / UTF-16 LE / UTF-16 BE / UTF-32 LE / UTF-32 BE | Reads the bytes of the file again with that encoding. The text shown can change; **the file is not written**. A byte order mark of that encoding is skipped. With unsaved changes: Save / Discard / Cancel first |
| Encoding | Reload With Character Set > region > code page | Same, for 36 Windows code pages (Western, Central European, Cyrillic, Greek, Turkish, Baltic, Hebrew, Arabic, Vietnamese, Thai, Japanese, Chinese, Korean, US-ASCII); code pages Windows can not convert are greyed out |
| Encoding | Reload With Other Code Page... | Any installed code page (existing dialog, now select-only) |
| Encoding | Convert to ANSI / UTF-8 / UTF-8 BOM / UTF-16 LE BOM / UTF-16 BE BOM / UTF-32 LE BOM / UTF-32 BE BOM | Keeps the text, changes the encoding the **next save** writes. The document becomes modified (tab `*`) even though the text did not change; converting back to the file's own encoding clears it |
| Encoding | Convert to Character Set > ..., Convert to Other Code Page... | Same for code pages. Characters the target can not store: the first one is named (code point, line); Cancel is the default; "Yes" replaces them with `?` as one undoable edit |
| Encoding / Text | EOL Conversion: Windows (CR LF), Unix (LF), Macintosh (CR) | Converts every line end of the document as one undoable step; logical lines are kept |
| File | Reload From Disk | Asks Save / Discard / Cancel when the document has unsaved changes (it silently discarded them before) |
| File | Save a Copy As... | Writes the document (current encoding, safe writer) to another file; the document keeps its file, modified state and encoding. Refuses the document's own file and files open in another tab |
| Status bar | Encoding pane | `UTF-8 BOM`, `Windows-1258`, `ANSI (Windows-1252)`...; a pending conversion shows `UTF-8 -> UTF-16 BE BOM`. Click: Encoding menu |
| Status bar | Line-end pane | `Windows (CR LF)`, `Unix (LF)`, `Macintosh (CR)`, plus `Mixed` when the document has more than one kind. Click: EOL Conversion menu |

"ANSI" is the system code page; when Windows uses UTF-8 as its code page, ANSI means Windows-1252 (same rule as detection).
The dominant line end of a file (most frequent) now sets the line-end mode at load (the first line end decided before).
Mixed state: counted on each change for documents up to 16 MB; larger documents keep the state counted at load.

The File > "Reopen With Encoding" and "Save As Encoding" submenus were removed: they are replaced by the Encoding
menu ("Save As Encoding" converted *and* saved at once, which mixed the two operations).

### Findings fixed in this phase

| # | Sev. | Finding | Evidence |
|---|---|---|---|
| F-22 | High | Reload / Reopen With Encoding discarded unsaved changes without asking | code reading; E2, E2b now ask |
| F-23 | Medium | EOL conversion turned on the display of line-end characters and was not one undo step | code reading; E6 |
| F-24 | Medium | Explicit "ANSI" reload on a UTF-8 system meant UTF-8 | code reading |
| F-25 | Medium | A conversion not saved yet survived a reload (the next save used it) | code reading; reload now clears it |
| F-26 | Low | Recent Closed Files and user extensions were found by menu position (adding a menu item broke them); the File-menu check fired for any popup at position 0 | code reading; found by command now |
| F-27 | Low | "Save as encoding" command was enabled only for read-only documents (inverted condition) | code reading; command removed |

### Validation (executed, Release x64)

| Suite | Result |
|---|---|
| Encoding / EOL / copy / status bar (E1-E8, 35 checks): Windows-1258 reload shows the Vietnamese text and saves the same bytes; reload with unsaved changes asks (Cancel keeps, No discards); Convert to UTF-16 LE BOM writes nothing until saved, then `FF FE` + UTF-16, reopened identically; lossy conversion warns with U+65E5, No changes nothing, Yes writes `?`, Undo restores; convert and convert back is not modified; mixed EOL file: CRLF mode, LF conversion keeps 5 lines, one undo restores, EOL display untouched; Save a Copy As writes the copy, leaves the document file and modified state; status bar clicks open both menus | 35/35 |
| Status bar captured: `UTF-8`, after conversion `UTF-8 -> UTF-16 BE BOM`, line ends `Windows (CR LF)  Mixed`; tab title gets `*` after a conversion | inspected |
| Round trip 25 files, lifecycle T1-T7, search 20, Replace in Files 12, Search in Files 8, comments 47 | all passed |
| Editor functions | 65/70: the 5 clipboard paste checks could not run: `OpenClipboard` returns access denied for every process in the test session (also with VinaText closed). Clipboard code was not changed; the suite passed 72/72 earlier the same day |

Not tested: ISO-2022-JP and other stateful code pages on files larger than 128 KB (decoded per 128 KB block: the
escape state is not carried over), the Encoding menu with screen readers, high DPI layout of the longer status texts.

## Large files (phase 4)

### Findings

| # | Sev. | Finding | Root cause | Evidence |
|---|---|---|---|---|
| F-28 | High | Typing in a big file took ~1.5 s per letter (100 MB), ~0.3 s at 20 MB | Auto complete searched the **whole document** with a regex on every typed letter, de-duplicating with a linear search (quadratic) | measured |
| F-29 | High | Opening any file copied the whole text twice (UTF-8 + UTF-16): peak memory 5.6x the file size (563 MB for 100 MB) | URL link detection scanned the whole document in `InitilizeSetting` (open, save, reload, settings) | measured with temporary memory probes |
| F-30 | High | Jumping to the end of a big code file took seconds (4.8 s at 100 MB); "Large File Edit Mode" did not help (3.1 s) | Syntax highlighting (lexing) of everything before the target; the mode did not turn it off | measured |
| F-31 | Medium | The large file prompt was dead (only above 2 GB) and unsafe: "No" left an open tab with the file's path and an **empty editor**, which could be saved over the file | `FILE_SIZE_LIMITATION` = `INT_MAX`; early return from `OnInitialUpdate` | code reading |
| F-32 | Medium | Large file mode had to be turned on by hand, per tab, and only disabled auto complete / auto indentation / word highlighting | design | code reading |
| F-33 | Low | The style buffer (one byte per character) was allocated even when nothing is highlighted | document options | measured (text 100 MB + styles 100 MB) |

### Changes

- **Automatic large file mode** for files of 64 MB or more (`LargeFileThresholdMB` in the settings file, 1-1900;
  Settings Center "Open Big Files In Large File Mode", the former "Check Large File Size Before Open" setting).
  Loaded without style data; no syntax highlighting (plain text), no folding margin, no word wrap, no idle styling,
  no auto complete, auto indentation, word highlighting or spell checking. The language pane shows
  `(large file mode)`; Document > Large File Mode turns it on/off for any document (turning it off on a file loaded
  without style data brings highlighting back after reopening; a message says so).
- **Files over 2 GB** are refused with a message before a tab is created (editor positions are 32-bit).
- **URL links** are detected on the visible lines only (plus a few lines around them), again when the view scrolls
  or the text changes — for every file size.
- **Auto complete** collects words within 512 KB around the caret, de-duplicated with a hash set, at most 1000 —
  for every file size.

### Measurements (Release x64, single runs on this machine, warm file cache; C++-like generated text)

| | 100 MB before | 100 MB after | 500 MB after | 20 MB after (normal mode) |
|---|---|---|---|---|
| Open (text loaded, UI answering) | 1.7 s | 0.7 s | 1.4 s | 0.7 s |
| Peak working set | 563 MB | 176 MB | 616 MB | 113 MB |
| Go to end | 4.8 s | 10 ms | 5 ms | 0.48 s (highlighting on) |
| Type 10 characters at the end | 15.7 s | 11 ms | 15 ms | 46 ms |
| Enter + 5 characters mid-file | 6.3 s | 12 ms | 30 ms | 75 ms |
| Select All (status bar) | 40 ms | 13 ms | 13 ms | — |
| Scroll 50 pages | 0.5 s | 0.1 s | 0.2 s | — |

Functional tests (16 checks): large mode automatic at 100 MB (no lexer, no wrap, peak below 2.5x), URL link on the
visible line marked and a far one only after scrolling to it, auto complete still shown, the menu toggle removes and
restores highlighting, a 2.1 GB file refused with no tab left. Regression suites all passed (round trip 25/25,
lifecycle, encoding 35, untitled numbering 11, search 20, Search in Files 8, comments 47, editor functions 72).

Limitations: the file is still read on the UI thread (0.7 s for 100 MB, 1.4 s for 500 MB here, cold cache not
measured); Search in Files / Replace in Files keep their own 64 MB per-file limit; files close to 2 GB need about
twice their size in memory to open and were not tested beyond 500 MB.

## Not done yet (rest of the specification)

Backup manager (simple/timestamped, retention), recovery snapshots of unsaved documents, session files, recent-files
unification, background file loading, File & Document settings page, failure-injection suite (disk full,
partial writes), stress tests, before/after benchmarks.
