/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#define VINATEXT_SINGLE_INSTANCE_UID         _T("VinaText-{05CA3573-B449-4e0b-83F5-7FD612E378E9}")
#define VINATEXT_SINGLE_INSTANCE_WND_PROP    VINATEXT_SINGLE_INSTANCE_UID _T("-MainFrame")
#define VINATEXT_SINGLE_INSTANCE_READY_EVENT VINATEXT_SINGLE_INSTANCE_UID _T("-Ready")

// WM_COPYDATA identifiers used between VinaText instances
#define VINATEXT_COPYDATA_OPEN_FILE  0x56540001 // lpData = null terminated full path
#define VINATEXT_COPYDATA_ACTIVATE   0x56540002 // bring the running instance to front

class CSingleInstanceApp
{
protected:
	DWORD  m_dwLastError = 0;
	HANDLE m_hMutex = NULL;
	HANDLE m_hReadyEvent = NULL;

public:
	CSingleInstanceApp();
	~CSingleInstanceApp();
	BOOL IsAppAlreadyRunning();

	// Secondary instance: forward files to the running instance (waits until it is ready).
	// Returns FALSE if the running instance could not be reached.
	BOOL SendFilesToExistedInstance(const std::vector<CString>& vecFiles);

	// Primary instance: mark hWnd as the receiver of forwarded files and signal ready.
	void NotifyInstanceReady(HWND hWnd);
	static void UnregisterInstanceWindow(HWND hWnd);

protected:
	HWND FindExistedInstanceWindow();
};
