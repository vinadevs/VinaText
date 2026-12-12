/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include <vector>

class CEditorDoc;

// Session snapshot: unsaved changes of text documents are kept outside the files, so VinaText can close
// without asking and reopen them, still unsaved, the next time it starts (like Notepad++).
//
// - Each modified editor document has a snapshot: the editor text (UTF-8, as the editor holds it) in
//   <AppData>\backup\<id>.snapshot. The file being edited is never written; it changes only when the user saves.
// - <AppData>\backup\session-snapshot.json lists the snapshots: original path (empty for an untitled document),
//   untitled number, end of line mode, selection and scroll position.
// - Snapshots are written when VinaText closes and, while it runs, every few seconds for documents changed since
//   their last snapshot, so the changes also survive a crash or a power cut.
// - A document saved, or closed by the user without saving, loses its snapshot at once.
// - Only one VinaText process owns the snapshot (a named mutex). Other instances ask whether to save when they
//   close, as before. Restarting VinaText (also as an administrator) hands the snapshot over to the new process.
namespace SessionSnapshot
{
	// Called once at startup, before any document opens. Waits a moment when another process is handing the
	// snapshot over to this one (restart, reopen as administrator).
	void Startup();
	bool IsOwner();

	// Reopens the documents listed in the snapshot with their unsaved changes (after the session's documents
	// were opened). An empty untitled document opened at startup is closed when it is no longer needed.
	void Restore();

	// Periodic snapshot (main frame timer, about once a second; the interval is a setting).
	void Tick();

	// VinaText is closing and keeps unsaved changes: writes every snapshot now. Returns the titles of the
	// documents whose changes could not be kept (empty when everything is kept).
	std::vector<CString> SaveForExit();
	// The close was cancelled after SaveForExit: snapshots are taken and dropped normally again.
	void CancelExit();
	bool IsExiting();

	// The document's changes no longer need to be kept (saved, or closed without saving).
	void Forget(CEditorDoc* pDoc);

	// Removes every snapshot (VinaText closed after the user answered the save questions).
	void Clear();

	// Another VinaText process takes over (restart, reopen as administrator): keeps every unsaved change of text
	// documents, saves the open tabs, and returns false if a change could not be kept and the user cancels.
	bool PrepareHandOver();
	// The other process could not be started: this process keeps the snapshot.
	void CancelHandOver();
	// The other process started: the snapshot is released to it, this process writes nothing more.
	void CompleteHandOver();
}
