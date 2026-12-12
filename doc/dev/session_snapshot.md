# Session snapshot: unsaved changes kept when VinaText closes

Since 2.0, VinaText closes without asking whether to save and reopens unsaved documents, changes included, the
next time it starts (like Notepad++). The files themselves change only when the user saves them.

Code: `src/SessionSnapshot.h/.cpp`. Test: `tests/session/session_snapshot_test.py` (Release, 24 checks).

## Behaviour

| Situation | What happens |
|---|---|
| VinaText closes with unsaved text documents | No question. Each document's text is kept in a snapshot; the file on disk is not written |
| Next start (with or without files on the command line) | Every kept document comes back, still unsaved (`*`), with its text, selection and scroll position. Untitled documents get their number back |
| A kept file was changed by another program in between | The unsaved version is shown, with a notification. Saving replaces the version on disk (the usual question still applies when the file changes again) |
| A kept file was deleted or its drive is missing | The changes come back in a tab for that path; saving creates the file again |
| The user saves a document | Its snapshot is removed at once |
| The user closes a tab and answers "Don't Save" | Its snapshot is removed at once |
| VinaText or Windows stops unexpectedly | Changes are kept every few seconds while VinaText runs (setting below), so they come back at the next start |
| Restart, Reopen as Administrator | The unsaved changes and the open tabs go to the new process (they used to be lost) |
| Modified images | Cannot be kept: VinaText asks for each of them, as before |
| A second VinaText window (Move to New Window) | Asks whether to save when it closes, as before: only the first window keeps snapshots |

## Settings (Backup and Recovery > Closing VinaText)

| Setting | Key | Default |
|---|---|---|
| Remember unsaved changes when VinaText closes | `AutoSaveFileWhenCloseApp` | on. Off: VinaText asks whether to save, and nothing is kept |
| Back up unsaved changes every (seconds) | `SnapshotIntervalSeconds` | 7. 0: changes are kept only when VinaText closes |

Snapshots left from an earlier session still come back when the setting is off; after the user answers the save
questions at exit, every snapshot is removed.

## Files

- `<AppData>\backup\<32 hex digits>.snapshot`: the editor text of one document, UTF-8 as the editor holds it. The
  document's file encoding comes from opening the original file again.
- `<AppData>\backup\session-snapshot.json`: the list: snapshot file, original path (empty: untitled), untitled
  number, end of line mode, anchor, caret, first visible line, active document, last write time of the file.
- Files are written with `FileIO::WriteFileSafely` (temporary file, flush, replace). A periodic snapshot is
  written only for documents changed since their last snapshot; big documents at most once per second per MB.
- `.snapshot` files not listed are removed at startup. Other files of the backup folder are never touched, such as
  `<title> (autosaved)` files written by earlier versions.

## One owner

A named mutex (per AppData folder) makes one process the owner of the snapshot. Restart and Reopen as Administrator
write every snapshot and the open tabs, create a hand-over event, start the new process and release the mutex; the
new process waits up to 15 seconds for it when the hand-over event exists.

## Changed with it

- The old exit "backup" saved named files over the originals without asking, and saved untitled documents as
  `backup\<title> (autosaved)` files that reopened as ordinary saved files. Removed (`CEditorDoc::OnFileBackUp`,
  `OnFileSaveTemp`, `OnFileBackUpAll`, `AppUtils::BackupAllModifiedDocuments`).
- MFC Restart Manager autosave and recovery are off (`AFX_RESTART_MANAGER_SUPPORT_RESTART` only): its final
  autosave marked every document as saved before the windows closed. A restart by the Restart Manager now reopens
  the previous session like a normal start.
- The hidden setting `IntervalAutoSaveFileMinutes` (no effect) is replaced by `SnapshotIntervalSeconds`.
- `TemporarySettings.m_bIsClosingMainFrame` is reset when closing VinaText is cancelled.
