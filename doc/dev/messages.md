# Messages, Notifications and Logging

This document describes how VinaText talks to the user (dialogs, notifications, the status bar) and how it records what it
does (the diagnostic log, the Output panel, log files). It covers:

- the audit of the legacy messages;
- the rules for writing new messages and the terminology;
- the architecture;
- the settings;
- the tests that were run and their results;
- the known limitations.

Source files:

| File | Role |
|---|---|
| `src/MessageCatalog.inc` | every user-facing message: identifier, severity, presentation, buttons, texts |
| `src/Messages.h/.cpp` | `Msg::Show`, `Msg::Notify`, `Msg::Status`: task dialogs, notifications, framework prompts |
| `src/Log.h/.cpp` | structured, thread-safe log: in-memory history, asynchronous rotating UTF-8 log files |
| `src/MessageWindow.h/.cpp` | the Output panel (virtual list of log records, filters, search, export) |
| `src/SettingsCenterDlg.h/.cpp` | Settings Center: notifications, Output panel and logs |
| `tools/messages/` | local spelling, style, terminology and catalog checks |

## 1. Audit of the legacy messaging

The audit was made with `tools/messages/check_messages.py` before any change. It covers every string in `src/*.cpp`,
`src/*.h` and `src/VinaText.rc`, and every message box call.

| | Before | After |
|---|---|---|
| strings checked | 1,594 | 3,019 (the catalog and the new UI included) |
| direct message box calls (`AfxMessageBox`, `AfxMessageBoxFormat`, `::MessageBox`, `CTaskDialog`) | 250 + 3 | 0 (outside the message service and start-up code) |
| spelling errors (Windows spell checker, en-US, plus the project dictionary) | 31 | 0 |
| style errors ("[Error]" tags, "can not", "is not exist", "does not allow to", ...) | 147 | 0 |
| warnings (terminology, exclamation marks, double spaces, ellipses) | 273 | 0 |

Legacy patterns that were replaced:

- message boxes everywhere (`AfxMessageBox`, `AfxMessageBoxFormat`, `::MessageBox`, three hand-built `CTaskDialog`s), with
  titles such as "Error", "VinaText" or none at all;
- tags in the text (`[Error]`, `[Path Error]`, `[System Warning]`, `[Host Error]` ...), exclamation marks, `...` at the end of
  log lines, banner lines (`___________| COUNTER INFORMATION |____`);
- Yes/No answers explained in the text ("Yes: keep it open ... No: close it.") instead of buttons that say what they do;
- a "Message Window" pane fed with colored rich-edit text by `LOG_OUTPUT_MESSAGE_*` helpers (no level, no component, no
  time, nothing written to disk);
- confirmations for success ("New settings updated.", "Extension list refreshed.", "Full Path Copied.") that interrupted
  the work with a modal dialog.

### Bugs found and fixed during the audit

| Where | Bug | Fix |
|---|---|---|
| `WindowsPrinter::PrintPDF` | said "PDF file printed." without checking that a print handler ran | the result of `ShellExecute` is checked: `Pdf.Print.Sent` or `Pdf.Print.Failed` |
| `FileExplorerCtrl` (open all files) | "This folder contains more than %d files" showed the number of files, not the limit | `Explorer.OpenAll.Many` shows both |
| `PathComparatorDlg` | `wsprintf` into `TCHAR[MAX_PATH]` with two paths: buffer overflow with long paths | buffers removed (catalog parameters) |
| `CAppDataFile` (`FileUtil.cpp`) | logged `GetLastError()` when the file **had** been opened, and nothing when it had not | inverted condition fixed; a missing file read at start-up is a Debug record |
| password dialogs | "Password is invalid" for an empty password | `Security.Password.Empty` |
| `QuickReplace` | "Read only mode." | `Replace.ReadOnly` |
| replace in files | the confirmation used an information icon and Yes was the default | warning icon, the default button is Cancel |
| `Cryptography.cpp` | narrow strings (`"BCryptEncrypt"`) passed to a wide `%s` | wide literals |
| `CProjectManager::OnProperties` | unreachable placeholder that showed "Properties..." | removed |
| Output panel (new code) | `!IS_LIGHT_THEME` negated the wrong operand (the macro has no parentheses) | `!(IS_LIGHT_THEME)` |
| image delete, copy conflicts, file creation | destructive buttons were the default | the safe answer is the default |

Behavior that is kept on purpose:

- **Notifying about file changes.** `m_bDisplayMessageBoxForFileChange` now decides between a non-modal notification and a
  log record only.

## 2. Writing messages

### Rules

- **Language.** Messages use American English and sentence case. They state facts and avoid blame ("Unable to save
  "report.txt"", not "You failed to ...").
- **Main instruction.** It says what happened or what is asked, in one line: "Save changes to "{file}"?",
  "Unable to open "{file}"".
- **Description.** It gives the consequence or the way forward: "If you don't save, your changes will be lost."
- **Buttons.** Buttons name their action ("Save", "Don't Save", "Move to Recycle Bin", "Replace", "Keep Changes"), not
  Yes/No. Destructive actions are never the default button. Escape gives Cancel, or the safe answer when there is no
  Cancel button.
- **Forbidden in texts.** No "[Tag]" prefixes, exclamation marks, trailing ellipses, "Please", or "can not" (write
  "cannot" or "unable to"). Ellipses stay in menu items that open a dialog.
- **Technical details.** Error codes, HRESULTs, paths and times go in the expandable "Show technical details" area, which
  Copy Details copies with the message ID. They are not part of the instruction.
- **Choosing the presentation.**
  - A modal dialog is used only when the user must decide, or must know before continuing.
  - Results and success are notifications ("The settings were saved") or log records.
- **Data-loss warnings.** Questions about unsaved changes, overwriting and permanent deletion cannot be turned off.
  Settings can only hide information and success notifications.

### Terminology

| Use | Not |
|---|---|
| Settings | Preference, Preferences, Options (for the application settings) |
| Output (panel) | Message Window, Message Log |
| File Explorer | Explorer Window |
| folder | directory |
| read-only | read only |
| Recycle Bin | recycle bin |
| autocomplete | auto complete |
| browser | web browser |
| Reload | Refresh File |
| program | execution file |
| Go to | Goto |
| cannot / unable to | can not |

`tools/messages/terminology.txt` holds the machine-checked part of this table. Dialog names may keep "Options" and
"Configuration" ("Search Options", "Syntax Configuration").

### Adding a message

1. Add a `MSG_DEF` line to `src/MessageCatalog.inc`:
   ```
   MSG_DEF("Area.Object.Event", Warning, Dialog, L"IDYES=Replace|IDNO=Cancel", L"IDNO", L"Title",
           L"Main instruction with {name}", L"Description, {count} {count|file|files}.", PARAMS("name", "count"))
   ```
   - The identifier is stable. Logs, tests and translations use it, so never derive it from the English text.
   - Severity is one of Success, Information, Question, Warning, Error or Critical. Presentation is one of Dialog,
     Notification, Status or Log.
   - `{count|singular|plural}` chooses the plural form.
2. Call it:
   ```cpp
   if (Msg::Show("Area.Object.Event", { { L"name", strName }, { L"count", n } }) != IDYES) return;
   Msg::Show("File.Delete.Failed", { { L"path", strPath } }, Msg::Details::Win32(::GetLastError()));
   Msg::Notify("Explorer.PathCopied");
   ```
   `Msg::Show` returns the button ID (`IDYES`, `IDNO`, `IDCANCEL`, `IDOK` ...). A missing or unknown parameter triggers an
   ASSERT in Debug builds and a log warning in Release builds.
3. For diagnostics only (no user interruption), use the log:
   ```cpp
   Log::Write(Log::Level::Warning, Log::Component::FileIO, L"...", L"Event.Id", errorCode);
   Log::Writef(Log::Level::Info, Log::Component::Search, _T("%d files searched"), n);
   ```
4. Run `python tools/messages/check_messages.py . <spellcheck.exe> --strict`. A message box called anywhere else fails the
   check, unless the file is in `tools/messages/allowlist.txt`. The allowlist has `Messages.cpp` (the fallback when task
   dialogs are not available) and `VinaTextApp.cpp` (the framework hook).

## 3. Architecture

```
 code ──Msg::Show(id, args)──► catalog lookup ─► format {params} ─► localize ─┬─► task dialog (UI thread, modal)
                                                                             ├─► notification popup (non-modal)
                                                                             ├─► status bar text
                                                                             └─► Log::Write(level, component, text, id)
 any thread ──Log::Write──► mutex ─► history (deque, bounded) ─► Output panel (posted message, reads in batches)
                                   └► pending queue ─► writer thread ─► vinatext.log (UTF-8, rotation, retention)
```

### Dialogs (`Msg::Show`, presentation Dialog)

- **Shape.** `TaskDialogIndirect` with custom buttons from the catalog, the default button, and the severity icon.
- **Owner and position.** The owner is the active popup of the application, so the dialog is centered on the window the
  user is working in.
- **Technical details.** Errors and dialogs with details get a "Show technical details" expander (message ID, operation,
  Win32 error or HRESULT text, time) and a **Copy Details** button. Copy Details copies the full text and leaves the dialog
  open.
- **Threads and re-entrancy.** Dialogs are shown from the UI thread only. A worker thread gets an ASSERT, and the message
  is logged instead. The same message is never shown twice at once.
- **Framework prompts.** MFC's own prompts reach the service through `CVinaTextApp::DoMessageBox`. "Save changes to X?"
  becomes `File.Save.UnsavedChanges` with Save / Don't Save / Cancel buttons.
- **Fallback.** Without comctl32 v6, a plain message box with the same answers is shown.
- **Start-up.** Before the main window exists (for example a missing DLL), the framework's standard message box is used.

### Notifications (`Msg::Notify`, presentation Notification)

- **Window.** Owned popups with `WS_EX_NOACTIVATE`. They never take the focus or the keyboard. They sit at the bottom
  right of the main window and follow it when it moves or resizes.
- **Display time.** They dismiss themselves after the display time (6 s by default). Hovering pauses the timer.
  Notifications that carry an action, and critical ones, stay until closed.
- **Grouping.** Repeats of the same message are grouped into one notification with a counter. The number of visible
  notifications is limited (3 by default). Older ones are removed first.
- **Settings.** Information and success notifications can be turned off. Warnings and errors cannot.

### Log (`Log::Write`)

- **Record.** Each record has:
  - a sequence number and a UTC time;
  - a level (Trace, Debug, Information, Warning, Error, Critical);
  - a component (Application, Text Editor, File I/O, Search, Image Viewer, PDF Viewer, ...);
  - an event (the message ID, when there is one);
  - the message, with control characters removed and line breaks kept;
  - the thread ID and the Win32 error or HRESULT code.
- **Threads.** `Write` can be called from any thread. It takes a mutex for a few microseconds and never touches a window.
- **History.** The in-memory history is bounded (10,000 records by default, 1,000 to 200,000).
- **Writer thread.**
  - It writes the log files in batches of up to 512 records, or every 500 ms.
  - The current file is `vinatext.log`. At the size limit (10 MB by default) it is renamed `vinatext.1.log`, and so on.
  - Files beyond the count limit (5) or older than the retention time (30 days) are deleted.
- **File format.** Lines look like
  `2026-12-02T01:05:07.286Z [WARN] [File I/O] [File.Save.Failed] message (code 32) {tid 30888}`. Continuation lines are
  indented with `    | `.
- **Queue limit.** The pending queue holds 100,000 records. When it is full, routine records are dropped first, and errors
  are kept. The number of dropped records is counted and written to the file ("N log records were not written ...").
- **Write failures.** When the file cannot be written, the records are counted as dropped and the writer tries again after
  30 s. A failure is never logged recursively.
- **Location.** The default folder is `%APPDATA%\VinaText\logs`. Settings can choose another folder.

### Output panel

- **List.** An owner-data list view showing Time, Level, Component, Message, Event and Thread. The Level column names the
  level in words; color is an extra cue only.
- **Updates.** The log posts one coalesced message when records arrive. The panel reads new records in batches every
  150 ms. It scrolls only when it is already at the end, unless auto-scroll is turned off.
- **Controls.** Level filter, component filter, search (Ctrl+F, F3 / Shift+F3, match case), Clear (hides the shown
  records; the log keeps them), Copy, Copy All Shown, Save As (UTF-8, optional folder redaction), Pause, Auto-scroll, and
  Open Log Folder.
- **Context menu.** Open the file or reveal a path mentioned in a message, and view the messages in a text editor.

## 4. Settings (Settings > Notifications & Diagnostics)

| Setting | Default | Range |
|---|---|---|
| Show information notifications | on | |
| Show success notifications | on | |
| Display time | 6 s | 2–60 |
| Maximum visible notifications | 3 | 1–10 |
| Group repeated notifications | on | |
| Output: level shown by default | Information and above | |
| Output: time / component / thread columns | on / on / off | |
| Output: scroll to new messages | on | |
| Messages kept in memory | 10,000 | 1,000–200,000 |
| Write log files | on | |
| Minimum level in the file | Information | |
| Log folder | `%APPDATA%\VinaText\logs` | |
| Maximum file size | 10 MB | 1–200 |
| Files to keep | 5 | 1–50 |
| Delete files older than | 30 days | 0 (never)–3650 |
| Record debug / trace messages | off / off | |
| Hide folder names when saving messages to a file | off | |
| Delete Log Files... | asks first; Cancel is the default | |

"Notify When Another Program Changes an Open File" (Settings > General) chooses between a notification and a log record
for external changes that need no decision. Questions about unsaved changes are always asked.

## 5. Privacy

- Logs and messages stay on the computer. VinaText sends no telemetry, analytics or remote logs.
- Log files contain file paths, because they are needed to diagnose file problems. With "Hide folder names when saving
  messages to a file", Save As in the Output panel replaces the folders of every path with `<folder>\` and keeps the file
  names. Copy to the clipboard is not redacted.
- Passwords (file encryption) and file contents are never logged.
- The checks in `tools/messages` run locally. Spelling uses the Windows Spell Checking API (`spellcheck.cpp`, en-US), and
  no text is sent to an online service.

## 6. Localization

VinaText is shown in English only. The Vietnamese interface (`LocalizationHandler`, `VinaText_Language_VN.po`) was
removed, so catalog texts and labels are used as they are written.

## 7. Tests and results

All results below come from runs on 2026-12-02 on Windows 11 (build 26300), with the Release x64 build unless noted.
Debug x64 also builds without errors.

### Log stress test (`logstress.exe`: the real `Log.cpp`, real files)

| Scenario | Result |
|---|---|
| 1,000,000 records from one thread | 2.15–2.47 s (about 2.2 µs per record, including formatting and queueing) |
| 1,000,000 records from 8 threads at the same time | 1.48–3.79 s |
| History after 2,000,001 records | 10,000 records, strictly increasing sequence numbers, no duplicates |
| `Read(afterSeq)` | returns exactly the newer records |
| Error records under overload | all 1,000 kept (`counts[Error] == 1000`) |
| Records dropped by the full queue | about 0.1 % (1,564–3,508 of 2,000,001), all routine records; each drop is reported in the file |
| Rotation, 1 MB × 5 | 5 files, largest 1,022,267 bytes |
| Large files (200 MB limit) | 2,000,001 records in one 162 MB file; drop notices present |
| Control characters / Unicode | BEL and ESC removed; é, ế, ✓, 😀 and line breaks kept; every file is valid UTF-8 |
| Shutdown | 2–6 ms; the last record ("VinaText closed.") is in the file |

Writing 400,000 records per second is far beyond what the application produces. Under that flood, the file writer cannot
keep up and drops routine records, as designed.

### GUI tests (`msgtests.ps1`, the real application)

35 checks, 0 failures, on the Release and the Debug build. In the Debug build, an ASSERT (for example a missing message
parameter) would have stopped the run.

| Group | What is checked |
|---|---|
| M1 log file | the start record with the version; UTC ISO 8601 time stamps; the close record flushed on exit |
| M2 task dialog | title, instruction and description; buttons "Create" (default) and "Cancel"; Escape does not create the file; Create does; the question is logged with its ID |
| M3 notification | one popup; the foreground window is unchanged (no focus taken); no modal dialog; three repeats grouped in one popup; logged; dismissed after the display time |
| M4 error dialog | "Unable to open ..."; Copy Details and OK buttons; the dialog stays open after Copy Details; the clipboard holds the message ID, the file and the time; ERROR record with component and ID |
| M5 Output panel | records listed; the level filter (errors only) and the search reduce the list; the application stays responsive |
| M6 settings | "VinaText Settings" with the Notifications & Diagnostics page; Delete Log Files asks with Cancel as the default; Cancel keeps the files; Delete removes them; logging continues in a new file |

The image viewer suite (`imgtests.ps1`) also passes: 122 checks, 0 failures. One expectation was updated to the new
wording ("Another program changed ...").

The old harnesses read message boxes through their Static controls. Task dialogs have none, so `dlgharness.ps1` now reads
them with UI Automation and clicks their buttons with `TDM_CLICK_BUTTON` (`[Dlg]::Press`, `[Dlg]::TaskButtons`).

### Regression suites (`regress.ps1`)

All the earlier suites were run on the final Release build, with no failures:

| Suite | Result |
|---|---|
| pdftests | 58 passed, 0 failed |
| lifecycle (external changes, deletion, Close All, locked files, unencodable text, exit) | 23 passed, 0 failed |
| encodingtests | 35 passed, 0 failed |
| untitledtests | 11 passed, 0 failed |
| largetests | 16 passed, 0 failed |
| commenttests | 47 checks, 0 failed |
| searchrepro / fifrepro / rifrepro | 20 / 12 / 12 passed, 0 failed |
| roundtrip | 25 / 25 files identical after open and save |
| functests (editor commands) | 72 passed, 0 failed |

The checker run `python tools/messages/check_messages.py . spellcheck.exe --strict` reports 0 errors and 0 warnings for
3,019 strings and 192 catalog messages.

## 8. Known limitations

- **Dark theme.** Task dialogs have no dark theme (a Windows limitation). Notifications and the Output panel follow the
  editor theme.
- **Progress.** Progress reporting is not unified. Search, replace in files and the image viewer keep their own progress
  displays.
- **Status presentation.** The Status presentation exists, but no catalog message uses it yet.
- **Delete Log Files.** It briefly turns off file writing so that the current file can be deleted. Records written in that
  half second stay in memory and are not written to the file.
- **Missing file at start-up.** When VinaText is started with a missing file and the user answers Cancel to "does not
  exist, create it?", the application exits. This is MFC's start-up behavior and was the same before.
- **Language check scope.** The language check covers spelling, the style rules and the terminology table. It is not a full
  grammar review: wording that the rules do not cover was reviewed by hand only in the texts that were rewritten.
