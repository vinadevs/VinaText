/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Release check of the application: Check -> Compare -> Notify -> Release resources -> the user decides.
// Asks GitHub for the latest stable release (ReleaseCheckCore), once a day and on demand (Help > Check for Updates,
// Settings Center), and tells the user when a newer version is out. Never downloads, installs or runs anything.
//   - one short-lived worker thread per check, below normal priority, at most one at a time; none between checks
//   - the main UI thread never waits for the network: the worker sets a flag, Tick (the main window's 1 s timer)
//     collects the result; the worker touches no window
//   - automatic: 5 s after start-up, then when 24 hours have passed since the last attempt (also a failed one)
//   - shutdown: the request is cancelled (its handles closed), the worker is waited for a bounded time
// See doc/dev/release_checker.md.

namespace ReleaseChecker
{
	void StartupFinished();   // InitInstance, once the main window is shown
	void Tick();              // CMainFrame::OnTimer, every second
	void CheckNow();          // Help > Check for Updates, Settings Center: feedback for every result
	bool IsChecking();
	void SettingsChanged();   // automatic checking turned off: a running automatic check is cancelled
	void Shutdown();          // CMainFrame::OnDestroy: nothing is shown and nothing is started any more

	CString CurrentVersion();          // the ProductVersion of the program ("2.2")
	CString Summary();                 // "VinaText 2.2 is installed. Last successful check: ..." (Settings Center)
	CString SkippedVersion();
	void ShowSkippedVersionAgain();

	// a window told when a check starts or ends (the Settings Center while it is open): registered message below
	void SetListener(HWND hWnd);
	UINT ChangedMessage();
}
