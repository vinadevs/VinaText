# Release test suite

The tests a VinaText release must pass before it is given to users. Run them for every release, keep them working
when VinaText changes, and add a regression test for every bug fixed (`regression_test.py`).

## How to run

1. Build Release: `MSBuild VinaText.sln -p:Configuration=Release -p:Platform=x64` (Visual Studio 2022).
2. Close VinaText. The tests refuse to start while it runs and never close it for you.
3. `python tests/release/run_all.py` runs every category (30 to 60 minutes). `--only smoke,gui` runs some of them,
   and `--list` lists them.
4. Read `tests/release/reports/<version>-<date>/report.md`: every failure, every skipped check and the metrics.
5. A person goes through `UAT_checklist.md`, saved as `tests/release/reports/UAT-<version>.md` and signed.
6. Sign the report. Release only when every automated category passes, the UAT is signed and every skipped check is
   understood.

A single test runs on its own too: `python tests/release/smoke_test.py`, for example. Each test exits with code 1 when a
check fails.

## Rules the tests keep

- **Isolation.** Every app test gets its own application data and registry key and puts the user's back afterwards
  (`vt.Isolation`). Crash reports go to a temporary folder (`VINATEXT_CRASH_REPORTS_DIR`). Kept crash dumps and
  failure screenshots go to `%TEMP%\vinatext-release-tests` (`VT_ARTIFACTS`).
- **Window messages only.** The tests drive the test instance with window messages. They never simulate keyboard or
  mouse input, never read or write the clipboard, and never touch other programs' windows.
- **Opening VinaText.** It is always started with a file.
- **Release build only.** `VT_BIN` points the tests at another folder; the package test uses it for the extracted zip.
- **No network.** Nothing is sent anywhere. The Markdown security check uses a local listener to prove that no request
  is made.

## Categories

| Category | Test | What it proves |
|---|---|---|
| Unit | `tests/*/run.py` | settings, themes, minimap, Markdown renderer, Text Compare engine, terminal engine, crash core, Office viewer engine (`tests/office/run.py`), archive viewer engine (`tests/archive/run.py`), Prompt Studio engine (`tests/promptstudio/run.py`), languages (`tests/localization/run.py`) |
| Integration | `integration_test.py`, `tests/search/search_test.py`, `tests/textdiff/release_smoke.py`, `tests/office/app_test.py`, `tests/archive/app_test.py`, `tests/promptstudio/app_test.py`, `tests/localization/app_test.py` | file watcher with document and editor, session restore, second instance handoff, search, compare, Office viewer (read-only regression, errors, leaks), archive viewer (the same, passwords, nested and hostile archives, temporary files, log privacy; what each test covers: [archive_viewer.md](../../doc/dev/archive_viewer.md#features-and-their-tests)), Prompt Studio ([prompt_studio.md](../../doc/dev/prompt_studio.md#tests)), the nine languages ([localization.md](../../doc/dev/localization.md)) |
| Functional | `functional_test.py`, `tools_menu_test.py`, `undo_test.py`, `editor_commands_test.py`, `encoding_test.py`, `view_test.py`, `tabs_test.py`, `explorer_commands_test.py`, `viewers_test.py` | encodings and line endings saved byte for byte, undo, save questions, read-only files, viewers; `undo_test.py`: Ctrl+Z, Ctrl+Y and the menu commands in text, prompt and image tabs, and in the find boxes of the read-only viewers; `tools_menu_test.py`: every command of the Tools menu; `editor_commands_test.py`: every text command of the Document menu on a known text, byte for byte, one undo step each; `encoding_test.py`: Convert to and Reload as every encoding and character set, line endings, checked on disk; `view_test.py`: every View command, read in the editor and window state; `tabs_test.py`: the tab menu, tab groups, reopen closed files, Workspace commands, Move to New Window, Exit; `explorer_commands_test.py`: the File Explorer shortcut menu, on disk and in the tree; `viewers_test.py`: the Image, PDF and Media menus, read in each viewer's state line. Commands that need the clipboard, a browser, a console or Windows Explorer are reported as skipped |
| Regression | `regression_test.py`, `preview_icon_test.py`, `explorer_tree_test.py`, `tools/messages/check_messages.py` | every bug fixed for a release stays fixed; `preview_icon_test.py`: the preview tab shows the same icon as the File Explorer; `explorer_tree_test.py`: the File Explorer tree follows outside changes, Refresh keeps it as it was, no folder inside the workspace is held open, no freeze when the previewed file's folders are deleted; message spelling and catalog |
| GUI automation | `gui_test.py` | every menu command that opens a window, in both themes: it opens, is themed, closes, VinaText stays responsive |
| UAT | `UAT_checklist.md` | a person uses the release candidate for real tasks (signed) |
| Smoke | `smoke_test.py` | the build starts, opens every kind of file, closes cleanly, no crash dump |
| Stress | `stress_test.py` | 100 files, a 50 MB file, a 5 MB line, binary data, 2000 edits, repeated starts |
| Performance | `perf_test.py`, `perf_baseline.json` | start, open, save, PDF and search times and memory against limits and the baseline (fails at 2x) |
| Leaks | `leak_test.py` | GDI and USER objects, handles and memory stay flat over open/close cycles and theme changes |
| Security | `security_test.py` | ASLR, DEP and CFG on the programs, no secrets shipped, DLL planting, hostile files and command lines, Markdown makes no requests |
| Compatibility | `compatibility_test.py` | x64 only, no API newer than Windows 10 1607, manifest, app-local runtime DLLs, long and Unicode paths, themes, DPI |
| Crash recovery | `tests/crash/*`, `tests/session/session_snapshot_test.py` | crash reports are written and shown, repeated crashes, unsaved text comes back after a crash |
| Package | `package_test.py`, `tools/release/make_portable.py`, `installer/VinaTextInstaller.iss` | zip contents, no build files or user data, runs from a folder with spaces, portable data, installer |

## Not covered here (check before a release)

- **Windows 10.** The suite runs on the build PC (Windows 11). Run `compatibility_test.py` and `smoke_test.py` with
  the portable zip on a Windows 10 PC or VM.
- **Inno Setup.** Without Inno Setup 6, `package_test.py` checks the installer script only. Install it to also build
  the installer, install and uninstall it.
- **Debug-only tests.** `tests/markdown/app_test.py` and `tests/textdiff/smoke.py`, `menu_test.py`, `compare_test.py`
  and `explorer_menu_test.py` use test hooks of the Debug build. They are for development, not for the release.
- **Printing** and the crash manager's **Report a Crash** are left out of the GUI test: they reach printers and the web.

## Updating

- **Performance.** A change that makes VinaText faster or slower on purpose:
  `python tests/release/perf_test.py --update-baseline` on the reference PC, and commit `perf_baseline.json`.
- **New version.** The version comes from `src/VinaText.rc`. The website link, the installer and the zip name are
  checked against it.
- **New menu command.** It is found by `gui_test.py` automatically. If it prints, starts another program or needs a
  special context, add it to `EXCLUDED` or `NEEDS` there.
