/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "SingleInstanceApp.h"

// When the user selects many files in Windows Explorer and opens them with VinaText,
// Explorer starts one VinaText process per file, all at nearly the same time.
// The first process owns the mutex and becomes the primary instance. The others wait
// until the primary has finished its initialization (ready event), then hand their
// file over through WM_COPYDATA and exit.

static const DWORD WAIT_PRIMARY_READY_TIMEOUT_MS = 30000;
static const UINT  SEND_FILE_TIMEOUT_MS = 10000;

CSingleInstanceApp::CSingleInstanceApp()
{
	m_hMutex = ::CreateMutex(NULL, FALSE, VINATEXT_SINGLE_INSTANCE_UID); // do early
	m_dwLastError = ::GetLastError();

	// manual-reset, non-signaled: set by the primary instance once it can receive files
	m_hReadyEvent = ::CreateEvent(NULL, TRUE, FALSE, VINATEXT_SINGLE_INSTANCE_READY_EVENT);
	if (m_hReadyEvent == NULL)
	{
		// e.g. the primary runs elevated and we only have limited access
		m_hReadyEvent = ::OpenEvent(SYNCHRONIZE, FALSE, VINATEXT_SINGLE_INSTANCE_READY_EVENT);
	}
}

CSingleInstanceApp::~CSingleInstanceApp()
{
	if (m_hReadyEvent)
	{
		DELETE_WIN32_HANDLE(m_hReadyEvent)
	}
	if (m_hMutex)
	{
		DELETE_WIN32_HANDLE(m_hMutex)
	}
}

BOOL CSingleInstanceApp::IsAppAlreadyRunning()
{
	return (ERROR_ALREADY_EXISTS == m_dwLastError || ERROR_ACCESS_DENIED == m_dwLastError);
}

void CSingleInstanceApp::NotifyInstanceReady(HWND hWnd)
{
	if (!::IsWindow(hWnd)) return;
	::SetProp(hWnd, VINATEXT_SINGLE_INSTANCE_WND_PROP, (HANDLE)1);
	// allow non-elevated instances to send files to an elevated instance
	::ChangeWindowMessageFilterEx(hWnd, WM_COPYDATA, MSGFLT_ALLOW, NULL);
	if (m_hReadyEvent)
	{
		::SetEvent(m_hReadyEvent);
	}
}

void CSingleInstanceApp::UnregisterInstanceWindow(HWND hWnd)
{
	if (::IsWindow(hWnd))
	{
		::RemoveProp(hWnd, VINATEXT_SINGLE_INSTANCE_WND_PROP);
	}
}

static BOOL CALLBACK FindInstanceWindowProc(HWND hWnd, LPARAM lParam)
{
	DWORD dwProcessId = 0;
	::GetWindowThreadProcessId(hWnd, &dwProcessId);
	if (dwProcessId != ::GetCurrentProcessId() && ::GetProp(hWnd, VINATEXT_SINGLE_INSTANCE_WND_PROP) != NULL)
	{
		*reinterpret_cast<HWND*>(lParam) = hWnd;
		return FALSE; // stop enumeration
	}
	return TRUE;
}

HWND CSingleInstanceApp::FindExistedInstanceWindow()
{
	HWND hFound = NULL;
	::EnumWindows(FindInstanceWindowProc, reinterpret_cast<LPARAM>(&hFound));
	return hFound;
}

BOOL CSingleInstanceApp::SendFilesToExistedInstance(const std::vector<CString>& vecFiles)
{
	if (m_hReadyEvent)
	{
		::WaitForSingleObject(m_hReadyEvent, WAIT_PRIMARY_READY_TIMEOUT_MS);
	}

	HWND hWnd = FindExistedInstanceWindow();
	if (hWnd == NULL)
	{
		return FALSE;
	}

	// we were started by the user, so pass the foreground right to the running instance
	DWORD dwProcessId = 0;
	::GetWindowThreadProcessId(hWnd, &dwProcessId);
	::AllowSetForegroundWindow(dwProcessId);

	BOOL bDelivered = FALSE;
	for (const auto& strFile : vecFiles)
	{
		if (strFile.IsEmpty()) continue;

		// the running instance has a different current directory, send absolute path
		CString strFullPath = strFile;
		DWORD dwLen = ::GetFullPathName(strFile, 0, NULL, NULL);
		if (dwLen > 0)
		{
			dwLen = ::GetFullPathName(strFile, dwLen, strFullPath.GetBuffer(dwLen), NULL);
			strFullPath.ReleaseBuffer(dwLen);
		}

		COPYDATASTRUCT cds = {};
		cds.dwData = VINATEXT_COPYDATA_OPEN_FILE;
		cds.cbData = (DWORD)((strFullPath.GetLength() + 1) * sizeof(TCHAR));
		cds.lpData = (PVOID)(LPCTSTR)strFullPath;
		DWORD_PTR dwResult = 0;
		if (::SendMessageTimeout(hWnd, WM_COPYDATA, 0, (LPARAM)&cds, SMTO_ABORTIFHUNG, SEND_FILE_TIMEOUT_MS, &dwResult) && dwResult)
		{
			bDelivered = TRUE;
		}
	}

	COPYDATASTRUCT cds = {};
	cds.dwData = VINATEXT_COPYDATA_ACTIVATE;
	DWORD_PTR dwResult = 0;
	if (::SendMessageTimeout(hWnd, WM_COPYDATA, 0, (LPARAM)&cds, SMTO_ABORTIFHUNG, SEND_FILE_TIMEOUT_MS, &dwResult) && dwResult)
	{
		bDelivered = TRUE;
	}
	return bDelivered;
}
