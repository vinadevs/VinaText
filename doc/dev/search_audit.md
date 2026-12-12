# Search, Replace and Navigation: audit (phase 1)

Scope: Quick Search / Quick Replace (Ctrl+F / Ctrl+H), the Search & Replace window (Search in Files, Replace in
Files), the editor search primitives (`CEditorCtrl`), the folder workers and the match counter. File and path
search, Go to Line and the results panes were read but not changed.

Method: the code was read first; every finding marked *reproduced* was then reproduced against the running
Release build with scripted tests (cross-process control of the real dialogs, file bytes compared on disk), fixed,
and the same tests re-run on Release and Debug. Findings marked *code reading* were not reproduced.

## Findings

Severity: Critical = data loss, High = wrong result or hang, Medium = wrong behavior with a workaround, Low = minor.

### Fixed and verified

| # | Sev. | Component | Finding | Root cause | Evidence | Test |
|---|---|---|---|---|---|---|
| S-01 | Critical | Replace in Files | Unsaved changes of an open document are lost: the file is rewritten behind the editor, which then reloads it | Worker ignores open documents | reproduced | RF1 open document |
| S-02 | Critical | Replace in Files | Binary files are truncated (a 16 byte file became 3 bytes) | Files read with a text-mode `wifstream` + `codecvt_utf8` (stops at the first NUL / invalid byte) and saved back | reproduced | RF2 |
| S-03 | High | Replace in Files | CRLF files are rewritten with LF | Text-mode stream converts line endings | reproduced | RF1 CRLF |
| S-04 | High | Replace in Files | UTF-16 and non-UTF-8 files are silently skipped (no replacement, no message) | `codecvt_utf8` fails on them; the hidden editor has no encoding | reproduced | RF1 UTF-16 / 8-bit |
| S-05 | High | Replace All / Replace Next (editor) | Non-ASCII search or replacement text corrupts the document: `héllo -> x` leaves `xo`, `abc -> ñöü` writes invalid UTF-8, Replace Next does nothing on CJK text | UTF-16 lengths (`CString::GetLength`) passed to Scintilla as byte lengths | reproduced | R1, R2, R4 |
| S-06 | High | Replace All (editor) | A regex matching the empty string (`^`, `x*`) hangs the application | Loop restarts at the same position after a zero-length match | reproduced | H1, H2 |
| S-07 | Medium | Replace in Files, Specific Path = a file | Reports replacements but never writes the file; the filter is checked against the filter text instead of the path | Hidden editor never saved; wrong argument | reproduced | RF3 |
| S-08 | Medium | File filter | `*.txt` does not match `UPPER.TXT`; only `*.ext` patterns work | Case-sensitive comparison of `Mid(2)` with the extension | reproduced | RF1 upper case, FF1 |
| S-09 | Medium | Search in Files | Unsaved changes of open documents are not found (the disk file is searched) | Worker reads files only | reproduced | FF1 open document |
| S-10 | Medium | Search/Replace in Files, Stop | Stop calls `TerminateThread` (can leave the heap lock held or a file half written); the wait loop (`PumpMessage` + `Sleep`) swallows `WM_QUIT`; the thread handle is used after the auto-deleted `CWinThread` closed it | Design | code reading (the deadlock itself is not deterministic) | FF3: stop in 59 ms, process alive |
| S-11 | Medium | Folder workers | The worker thread creates a Scintilla window whose parent is a UI-thread dialog (cross-thread parent: attached input queues) and calls `SetFocus` on it | `Create(..., m_pWndParent)`, `SetTextToEditor` | code reading | suites pass, Debug: no assertion |
| S-12 | Medium | Folder workers | The hidden editor runs with Scintilla code page 0 instead of UTF-8 (non-ASCII case folding and regex classes per byte) | Only `LoadFile` sets the code page | code reading | — |
| S-13 | Low | Quick Search / Quick Replace incremental search | Typing `a` then `b` in `ab ab` selects the second `ab` | Each keystroke searches from the end of the current match | reproduced | S1 |
| S-14 | Low | Search All, match counter | A zero-length match ends the search: later matches are not listed or counted | `break` on zero-length match | code reading | FF2 (terminates) |
| S-15 | Low | Folder workers | Current path (`CString`) written by the worker and read by the UI thread without a lock | — | code reading | — |
| S-16 | Low | Search/Replace in Files | Pressing Stop also cleared the results pane | Clear before the stop check | code reading | — |

### Open (not changed)

| # | Sev. | Component | Finding | Recommendation |
|---|---|---|---|---|
| O-01 | Low (latent) | `SearchEngine.h` | `COUNT_WORD` regex branch tests `!(REGEX)` inside `if (REGEX)`; `SEARCH_WORD` escapes the regex for regex+whole word+ignore case; `REPLACE_WORD` returns `0` as `std::basic_string` on `regex_error` (null-pointer construction: crash); plain replace goes through `regex_replace` (interprets `$&`); regex compiled per call | Not reachable from the UI any more (only `replace_word_regex` with a fixed pattern is used). Delete the unused functions |
| O-02 | Medium | Regex | Editor and folder search use Scintilla's basic regex: no `\|`, no `{n}`, groups are `\( \)`; `SCFIND_CXX11REGEX` is never set | Decide whether to switch to ECMAScript syntax (changes the syntax users know) |
| O-03 | High (outside search) | Editor file loading | With the Windows "UTF-8 system code page" option, a Windows-1252 file is shown with U+FFFD and saving it would destroy the accented characters (observed with `french.txt`) | Encoding detection fallback in `CEditorCtrl::LoadFile` |
| O-04 | Low | Resources | Duplicate control ids: 330, 345, 348 | Renumber |
| O-05 | Low | File/path search (`FindPathWorker`) | `wsprintf` into 2048 chars (1024 output limit) truncates long paths; no cancel; search target lower-cased on every iteration | Reuse `SearchFileText::EnumerateFiles` |
| O-06 | Medium | Search in Files | Results appear only when the search ends (no streaming); an invalid regular expression gives "no result" instead of an error | Streaming results with a session id |
| O-07 | Low | Replace in Files | Writing replaces the file (`ReplaceFile`): hard links are broken; a change between the revision check and the replace is not detected (short window) | Document; optional in-place write mode |
| O-08 | — | Go to Line, path results, navigate dialog | Read only, not tested | Phase 2 |

## Changes

| File | Change |
|---|---|
| `src/SearchFileText.h/.cpp` (new) | File text service for the workers: byte-exact loading (BOM, UTF-8, UTF-16 LE/BE, legacy code page with round-trip check), binary / size (64 MB) skip, writing back in the same encoding with a revision check (size + last write time) and an atomic temp-file + `ReplaceFile`, case-insensitive file filter with `!exclusions`, folder enumeration (no path length limit, no reparse-point loops, `.git` `.svn` `.hg` skipped, cancellable), path keys, non-blocking `WaitForThread` |
| `src/FindReplaceTextWorker.h/.cpp` | Common `CFolderTextWorker` (cancel flag, progress, locked current path, hidden editor on a message-only window with UTF-8 code page and no undo); Search in Files searches open documents' editor text; Replace in Files never writes open documents (they are replaced in their editor afterwards, undoable), skips read-only / binary / unidentified files and reports every skipped file with its reason; zero-length matches handled |
| `src/FindDlg.cpp/.h`, `src/ReplaceDlg.cpp/.h` | One `RunFolderSearch` / `RunFolderReplace` instead of two copies each; Stop = cancel request; the dialog survives being destroyed while a search runs (alive token); Specific Path = a file fixed |
| `src/Editor.cpp/.h` | `ReplaceNext`, `ReplaceAll`, `ReplaceAllInSelection`, `ReplaceSearchedText` rewritten on UTF-8 byte lengths and one shared loop that always progresses on zero-length matches; the match length comes from the target, not from the search text |
| `src/EditorView.cpp` | Match counter continues after zero-length matches |
| `src/QuickSearch.cpp`, `src/QuickReplace.cpp` | Incremental search restarts at the start of the current match |

Encodings: an 8-bit file is decoded with the code page uchardet reports (as the editor does), then the system code page
if it is not UTF-8. Search in Files additionally falls back to Windows-1252 (reading cannot damage a file);
Replace in Files writes only files whose encoding was identified and reports the others.

## Validation (executed)

Release x64 and Debug x64, Windows 11, system code page 65001 (UTF-8). Scripts drive the real dialogs; file results are compared byte by byte.

| Suite | Content | Before | After (Release) | After (Debug) |
|---|---|---|---|---|
| Editor search/replace | R1-R5, S1-S2, H1-H6: non-ASCII replace all/next, undo, `$&` literal, incremental search, zero-length regex, regex groups, invalid regex, replace in selection | 6 of 12 failed, H1 hung the application | 20/20 | 20/20 |
| Replace in Files | filter case, CRLF, UTF-8 BOM, UTF-16LE, unidentified 8-bit, read-only, subfolder, open document (disk + buffer), binary, single file | 8 of 11 failed | 12/12 | 12/12 |
| Search in Files | filter case, UTF-16, 8-bit, open document unsaved text, binary skipped, regex `^`, large folder: responsiveness and Stop | not run before | 12/12 | 8/8 (large folder skipped) |
| Regression | comment commands, editor selection/clipboard functions | 47/47, 72/72 | 47/47, 72/72 | — |

Measured (single runs, Release, this machine; not a benchmark series):

- Search in Files, 2000 files x 110 KB (220 MB), no match: 3.07 s, including up to ~0.75 s of the test's polling interval
- UI answered a probe within 1 ms while that search ran; Stop ended it in 59 ms
- No baseline of the previous implementation was measured; no comparison is claimed

Not tested: Windows-1252 writing on a machine with a legacy system code page (here uchardet did not identify the
sample and the file was correctly left untouched), UTF-16BE, files over 64 MB, network paths, long paths over 260
characters, a file changing between load and write (revision check), closing the application during a search.

## Not done yet (rest of the specification)

ripgrep backend, Quick Open (Ctrl+P), streaming results with session ids, replace preview / diff / backups,
`.gitignore` support, `file:line:col` navigation, Search & Navigation settings page, search history changes,
benchmarks against ripgrep. Decisions needed before that work:

1. **ripgrep**: redistribute the pinned `rg.exe` (MIT / Unlicense, about 5 MB, SHA-256 checked at build time) or keep the native engine only.
2. **Ctrl+P** is Printer Setup today: move Printer Setup to another key for Quick Open?
3. **Regex syntax**: keep Scintilla's basic syntax or switch editor and files to ECMAScript (`SCFIND_CXX11REGEX`)?
