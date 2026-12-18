# Crash reporting

When VinaText stops unexpectedly, it records a crash report on your computer. A crash warning then lets you look at the report and, if you choose, report the problem on GitHub. **Nothing is uploaded.** A report reaches the developer only when you submit a GitHub issue yourself.

- [How it works](#how-it-works)
- [The crash warning](#the-crash-warning)
- [Reporting a crash on GitHub](#reporting-a-crash-on-github)
- [Managing crash reports](#managing-crash-reports)
- [Settings](#settings)
- [Privacy](#privacy)
- [Restart and safe mode](#restart-and-safe-mode)
- [What is not captured](#what-is-not-captured)
- [For developers](#for-developers)

## How it works

VinaText uses [Google Crashpad](https://chromium.googlesource.com/crashpad/crashpad/). Three programs work together:

| Program | Role |
| --- | --- |
| `VinaText.exe` | Starts the two programs below, then records which part of the application is in use (for example "Text Editor"), the phase (startup, running, shutdown) and the last few application events. |
| `crashpad_handler.exe` | A separate process that waits for a crash. When VinaText crashes, it writes a minidump (`.dmp`) from outside the crashed process, so the crash can't damage the report. It is started with no upload address and with periodic tasks turned off. It ends when VinaText ends. |
| `VinaTextCrashReporter.exe` | Monitors VinaText. When VinaText ends with a crash exit code, it finds the report that belongs to that process (matched by process ID and start time) and shows the crash warning. It also opens the crash report manager. It ends when VinaText ends. |

If VinaText closes normally, the monitor and the handler exit without showing anything. If `crashpad_handler.exe` or `VinaTextCrashReporter.exe` is missing, VinaText still starts and works, just without crash reporting.

### Where reports are stored

| Installation | Folder |
| --- | --- |
| Portable (an `AppData` folder next to `VinaText.exe` that can be written to) | `<VinaText folder>\AppData\CrashReports` |
| Installed | `%LOCALAPPDATA%\VinaText\CrashReports` |

When VinaText creates this folder, it limits access to your user account and SYSTEM. The folder holds the Crashpad database (`reports\<id>.dmp`, `settings.dat` and metadata), `review-state.json` and `reporter-theme.ini`. `review-state.json` stores which reports you have reviewed. `reporter-theme.ini` holds the dialog colors of your VinaText theme. Neither contains crash data.

Open the folder with **Open Crash Report Folder** in Settings Center (**Crash Reporting** category) or **Open Report Folder** in the crash warning.

### Retention

Old reports are deleted automatically at each start of VinaText and when the crash report manager opens. A report is deleted when any of these limits is exceeded:

- it is older than **30 days**
- there are more than **20 reports**
- they take more than **200 MB**

The newest report is always kept. You can change the limits in Settings Center.

## The crash warning

![The crash warning](../images/crash_reporting/crash_warning.png)

![The crash warning in a dark theme](../images/crash_reporting/crash_warning_dark.png)

The crash reporter's windows use the colors of your VinaText theme: light, dark or any theme you choose in Settings Center > Appearance > Theme. This covers the crash warning, details, GitHub preview and report list, including the title bar, buttons, check boxes and scroll bars. VinaText saves the theme's dialog colors in the crash report folder when it starts and whenever you change the theme. So a crash warning shown after VinaText has closed still matches it, and an open report list changes color at once. In Windows high contrast mode, or before VinaText has saved its colors, the windows use the Windows colors. Questions (for example *Delete this crash report?*) and the folder picker are Windows dialogs and keep the Windows colors.

The warning shows the application version, the Windows version, the exception, the faulting module and whether a crash dump was saved. Its buttons:

| Button | What it does |
| --- | --- |
| **Report on GitHub...** | Shows exactly what will be put into the GitHub issue form. Nothing is sent until you choose **Open GitHub** there. See [Reporting a crash on GitHub](#reporting-a-crash-on-github). |
| **View Report Details...** | A read-only view of the shareable diagnostic summary, plus local information that is never shared or copied: the dump size, review state, loaded module count and the recorded annotations. |
| **Copy Diagnostic Summary** | Copies the sanitized summary to the clipboard. |
| **Open Report Folder** | Opens the crash report folder in File Explorer. |
| **Save Diagnostic Report...** | Saves `crash-report.txt` and `crash-report.json` to a folder you choose. It asks separately whether to include the crash dump as `crash.dmp`. |
| **Delete Report** | Deletes this report and its dump after you confirm. |
| **Restart VinaText** | Starts VinaText again. See [Restart and safe mode](#restart-and-safe-mode). |
| **Close** | Closes the warning. The report is kept. |

If no dump could be written, the warning still appears with "Crash report: Not generated", based on the exit code. For example, this happens after a fail-fast crash. Exit code 0xCFFFFFFF means that VinaText stopped responding and Windows closed it: the warning then says that it was a freeze. To find the cause of a freeze, create a memory dump file in Task Manager before closing VinaText.

![Report details](../images/crash_reporting/crash_details.png)

## Reporting a crash on GitHub

1. Choose **Report on GitHub...** in the crash warning or in the crash report manager.
2. Read the preview. It shows the issue title and the sanitized diagnostic summary, which are the only things that go into the issue form. You can also include sanitized recent log lines; this is off by default.
3. Choose **Search Existing Issues** to look for the crash signature (for example `VTC-51ACDD002F1C`). If an issue already exists, add a comment there instead.
4. Choose **Open GitHub**. Your browser opens the repository's *Crash report* issue form (`.github/ISSUE_TEMPLATE/crash_report.yml`), pre-filled with the version, Windows version, architecture, exception, module, signature and summary.
5. Describe what you were doing, review everything again, and submit the issue. You need a GitHub account to submit it.

GitHub Issues are public. **Do not attach the crash dump to an issue.** If the developer needs it, share it privately.

If the pre-filled address would be too long for the browser, the summary is shortened and the preview says so. Use **Copy** to paste the full summary into the form.

Without a crash, **Help > Report a Bug** opens the general issue page.

### Review states

| State | Set when |
| --- | --- |
| Not reviewed | The report was recorded but not looked at, for example because the warning is turned off. |
| Reviewed | You opened the crash warning or the report details. |
| Reporting page opened | You chose **Open GitHub**. |
| Marked as reported | You confirmed in the crash report manager that you submitted it. |

The state only moves forward. When there are reports that are not reviewed, VinaText tells you at start: "VinaText found 1 crash report that you have not reviewed". The notification has a **Review** action.

## Managing crash reports

Open the crash report manager with **Manage Crash Reports** in Settings Center (**Crash Reporting** category), or with **Review** in the notification about reports that are not reviewed. It lists every report with its date, version, exception, module, size and review state. From there you can:

- view details
- report a crash on GitHub
- mark a report as reported
- copy a report's summary
- save (export) a report
- delete one report or all of them
- open the folder

Only one manager is open at a time.

**Help > Report a Crash...** opens the same list, so you can choose the crash to report.

## Settings

In Settings Center, open the **Crash Reporting** category:

| Setting | Default | Notes |
| --- | --- | --- |
| Capture crash reports on this computer | On | Takes effect after a restart. When off, neither the handler nor the monitor is started. |
| Record which part of VinaText was in use | On | The component, phase and recent event annotations. |
| Show a warning after a crash | On | When off, reports are still recorded and stay "Not reviewed". |
| Tell me about crash reports I have not reviewed | On | The notification at start. |
| Maximum number of reports | 20 | 1 to 200 |
| Keep reports for (days) | 30 | 1 to 365 |
| Maximum storage (MB) | 200 | 10 to 4096 |

The category also has **Open Crash Report Folder**, **Manage Crash Reports** and **Delete All Crash Reports**.

## Privacy

- **No upload.** The handler has no upload address, uploads are turned off in its database, and VinaText makes no network request for crash reporting. The only network action is your browser opening a GitHub page, and only after you choose it.
- **The diagnostic summary is sanitized** before it is shown, copied, saved or put into an issue. These are replaced with `<redacted>` or a placeholder:
  - your user name, computer name and profile folder
  - drive and network (UNC) paths
  - e-mail addresses and IP addresses
  - `password=` / `token=`-style values and long random-looking tokens

  The summary never contains document text, file names or clipboard contents.
- **Annotations are limited** to fixed values that VinaText chooses: the product, version, build, configuration, source revision, architecture, component name, phase and a short event list. Only approved characters pass.
- **The crash dump is raw process memory.** It can contain the text of open documents and other private data. It stays on your computer unless you save it and share it yourself. It is never attached to a GitHub issue.
  This includes the archive viewer: a dump can contain parts of the files that were open from an archive and, while an
  archive with a password is open, the password. VinaText clears passwords and decrypted content from memory when they are no
  longer used, but a dump is never guaranteed to be free of private data. The annotations only say "Archive Viewer":
  no archive, entry or password is recorded in them or in the log.
- **Deleting:** use **Delete Report**, the manager, or **Delete All Crash Reports** in Settings Center. Uninstalling VinaText does not delete `%LOCALAPPDATA%\VinaText\CrashReports`; delete that folder yourself if you want.

## Restart and safe mode

**Restart VinaText** starts `VinaText.exe` from the same folder. If you check *Start without reopening the previous documents (safe mode)*, it starts with `/safeMode`. The box is checked by default when the crash happened during startup.

In safe mode, VinaText:

- opens only the files given on the command line (or a new document)
- doesn't restore the previous workspace or the unsaved changes kept from the last session
- doesn't save the workspace when it closes

Nothing is lost: the next normal start brings the previous documents back, unsaved changes included. Safe mode always starts its own window, even when another VinaText window is open. You can also start it yourself: `VinaText.exe /safeMode`.

## What is not captured

| Situation | What happens |
| --- | --- |
| **Fail-fast crashes** (`__fastfail`, `/GS` security check, 0xC0000409) | Windows ends the process without running exception handlers, so Crashpad can't write a dump. The monitor still shows the warning with "Not generated", based on the exit code. Windows Error Reporting's own dialog is turned off for VinaText (`WerSetFlags`), and no WER fail-fast integration (`WerRegisterRuntimeExceptionModule`) is implemented. |
| **Some heap corruption** | Usually captured (0xC0000374). If the heap is too damaged, it may end like a fail-fast. |
| **Hangs** (VinaText stops responding) | Not detected. Nothing is recorded unless Windows ends the program with a crash code. |
| **Killed processes** (Task Manager *End task*, `taskkill /F`), power loss, Windows shutdown | Not crashes. Nothing is recorded and no warning appears. Unsaved changes still come back through the regular session snapshot. |
| **Crashes before crash reporting starts** | The handler starts right after the settings and log configuration load. A crash earlier than that, or a missing DLL when the program loads, is not captured. |
| **`assert()` failures** | Reported as *Abort* (VinaText's own asserts are compiled out of Release builds; this applies to third-party code). |
| **Crashes of the handler or the reporter** | Not reported. If the reporter is missing, VinaText logs a warning. |
| **Architectures** | Only x64 builds link Crashpad. |
| **Stack traces** | The warning doesn't show a stack trace: reading one needs the developer's symbol files. Developers read it from the dump (see below). |

## For developers

### Source

| Path | Purpose |
| --- | --- |
| `src/crash/CrashCore.*` | No MFC. Database paths, minidump parser, summary/JSON/issue formatting, sanitizer, retention, review state. |
| `src/crash/CrashpadGlue.*` | The only file that includes Crashpad headers (they need `/std:c++latest`). |
| `src/CrashReporting.*` | Integration in VinaText: handler start, annotations, CRT fatal-error handlers, monitor launch, Help menu commands, theme colors for the reporter (`ThemeChanged`: writes `reporter-theme.ini` and posts `VinaText.CrashReporterThemeChanged` to open reporter windows). |
| `src/CrashReporter/` | `VinaTextCrashReporter.exe` (Win32, no MFC): `--monitor`, `--report <id>`, `--manage [--choose]`. `ReporterTheme.*` draws its dialogs in the theme colors, following `src/DialogTheme.cpp`. |
| `include/crashpad`, `lib/<Config>/x64/crashpad` | Vendored Crashpad (static-md triplet, v143) and `crashpad_handler.exe`. Update them with `tools/crashpad/update_crashpad.py`. |
| `tools/build/make_buildinfo.cmd` | Pre-build step: writes the source revision into `src/crash/BuildInfo.generated.h`. |

### Tests

```
python tests/crash/run.py all                    # unit tests (CrashCore) + every crash type in a probe process
python tests/crash/vinatext_crash_test.py        # Release VinaText: crashes, warning, manager, safe mode, settings
python tests/crash/stress_test.py                # repeated crashes, retention, two processes
```

The VinaText tests back up and restore `bin\x64\Release\AppData` and the VinaText registry key. Reports go to a temporary folder through `VINATEXT_CRASH_REPORTS_DIR`. Crashes are injected with `VINATEXT_CRASH_TEST=<kind>[@startup|@running|@shutdown]`. The kinds are listed in `CrashReporting::RunCrashTest`. Do not set these variables outside tests, and do not submit test issues to the public repository.

### Symbols and reading a dump

Release builds link with `/DEBUG /PDBALTPATH:%_PDB%`: the `.pdb` files are produced but contain no local path, and they are not shipped (the installer excludes `*.pdb`). For every published build:

```
python tools/symbols/archive_symbols.py
```

This copies the three executables and their `.pdb` files to `symbols/<version>-<revision>-x64/`. It also writes `manifest.json` with SHA-256 hashes, the symbol-server keys and the PDB GUID/age. Keep that folder in private storage (`symbols/` is in `.gitignore`). A build with uncommitted changes (`-modified` revision) can't be matched to a commit.

To read a dump a user shared privately:

1. Find the archive whose version and source revision match the report.
2. In WinDbg, set the symbol path to `srv*;<archive folder>`, open the `.dmp`, and run `!analyze -v`, then `k` for the stack.
3. The crash signature in the summary hashes the version, exception code, faulting module and offset. Use it to group reports of the same crash.

### JSON schema

`crash-report.json` uses `"schema": "https://github.com/vinadevs/VinaText/crash-report/v1"` and `"schemaVersion": 1`. Add fields without changing the meaning of existing ones. Increase `schemaVersion` when a field changes meaning or is removed.
