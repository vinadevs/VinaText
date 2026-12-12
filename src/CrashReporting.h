/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Crash reporting of VinaText.exe (doc/crash_reporting.md):
// - Google Crashpad captures fatal crashes into a local database; crashpad_handler.exe writes the dump from outside
// - VinaTextCrashReporter.exe watches this process (--monitor) and shows the crash warning after a crash; it also
//   manages the stored reports (--manage)
// - nothing is uploaded: no upload URL, uploads disabled in the database settings
// Crash reporting never stops VinaText from starting: every failure is logged and ignored.

namespace CrashReporting
{
	// as early as possible in InitInstance (after the settings are loaded, before the main window)
	void Start();
	bool IsActive();                 // Crashpad's handler was started for this process

	// high-level state captured in a crash dump (UI thread only)
	void SetPhase(const char* phase);           // "startup", "running", "shutdown"
	void AddEvent(const char* event);           // short identifier, never a path or user text
	void StartupFinished();                     // end of InitInstance
	void ThemeChanged();                        // the application theme changed: the crash reporter's colors follow
	void Tick();                                // once a second from the main frame (component, deferred checks)
	void Shutdown();                            // ExitInstance

	// Help menu and Settings Center
	void OpenManager(bool chooseToReport);
	void OpenFolder();
	int DeleteAllReports();                     // count deleted
	CString DatabaseDirectory();
	void OpenBugReportPage();

	// VINATEXT_CRASH_TEST=<kind>[@startup|@running|@shutdown]: crashes on purpose for tests/crash (never in a menu)
	void RunCrashTest(const char* when);
}
