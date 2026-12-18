/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Messages.h"
#include "Log.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "HostDoc.h"
#include "HostView.h"
#include "ChildFrm.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "AppTheme.h"
#include "TemporarySettings.h"
#include "TerminalCtrl.h"

using namespace HostManager;

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

/////////////////////////////////////////////////////////////////////////////
// CHostView

IMPLEMENT_DYNCREATE(CHostView, CView)

CHostView::CHostView()
{
}

CHostView::~CHostView()
{
	TerminateHostProcess();
}

BEGIN_MESSAGE_MAP(CHostView, CView)
	ON_WM_CREATE()
	ON_WM_SIZE()
	ON_WM_ERASEBKGND()
	ON_WM_SETFOCUS()
	// nothing to save in this tab (also Ctrl+S)
	ON_COMMAND(ID_FILE_SAVE, &CHostView::OnNothingToSave)
	ON_COMMAND(ID_FILE_SAVE_AS, &CHostView::OnNothingToSave)
	ON_COMMAND(ID_FILE_SAVE_A_COPY_AS, &CHostView::OnNothingToSave)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE, &CHostView::OnUpdateNothingToSave)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_AS, &CHostView::OnUpdateNothingToSave)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_A_COPY_AS, &CHostView::OnUpdateNothingToSave)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT_PREVIEW, OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT, OnDisableUpdate)
	// Edit menu and toolbar: the terminal's selection and the clipboard
	ON_COMMAND(ID_EDIT_COPY, &CHostView::OnEditCopy)
	ON_UPDATE_COMMAND_UI(ID_EDIT_COPY, &CHostView::OnUpdateEditCopy)
	ON_COMMAND(ID_EDIT_PASTE, &CHostView::OnEditPaste)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PASTE, &CHostView::OnUpdateEditPaste)
	ON_COMMAND(ID_EDIT_SELECT_ALL, &CHostView::OnEditSelectAll)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SELECT_ALL, &CHostView::OnUpdateEditSelectAll)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CUT, &CHostView::OnDisableUpdate) // terminal output cannot be cut (Ctrl+X goes to the shell)
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// CHostView diagnostics

#ifdef _DEBUG
void CHostView::AssertValid() const
{
	CView::AssertValid();
}

void CHostView::Dump(CDumpContext& dc) const
{
	CView::Dump(dc);
}
#endif //_DEBUG

/////////////////////////////////////////////////////////////////////////////
// CHostView message handlers

namespace
{
	int CALLBACK EnumWindowsProc(HWND hwnd, LPARAM lParam)
	{
		return reinterpret_cast<CHostView*>(lParam)->CheckThreadID(hwnd);
	}

	CString ErrorText(DWORD error)
	{
		LPWSTR buffer = nullptr;
		const DWORD n = ::FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
			nullptr, error, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
		CString text = n ? CString(buffer, static_cast<int>(n)) : CString();
		if (buffer) ::LocalFree(buffer);
		text.Trim();
		if (text.IsEmpty()) text = Loc::F("host.error", L"Error {1}", error);
		return text;
	}

	// the full path of a shell given by its file name ("cmd.exe"): the system folder, never the current folder
	CString ResolveShell(const CString& strProgram)
	{
		if (strProgram.FindOneOf(_T("\\/:")) >= 0) return strProgram;  // already a path
		const std::wstring path = Terminal::Session::SystemProgram(std::wstring(strProgram.GetString()));
		return path.empty() ? CString() : CString(path.c_str());
	}
}

void CHostView::OnInitialUpdate()
{
	CView::OnInitialUpdate();
	const STHostAppInfo& info = AppUtils::GetVinaTextApp()->m_STHostAppInfo;
	const CString strAppPathToHost = info.m_strAppPathToHost;
	const CString strAppArguments = info.m_strAppArguments;
	const CString strAppName = info.m_strAppName;
	if (strAppPathToHost.IsEmpty() || strAppName.IsEmpty())
	{
		Msg::Show("Host.Start.Failed", { { L"app", strAppName } });
		return;
	}
	m_pDocument->SetTitle(strAppName);
	if (info.m_nAppIconID != static_cast<UINT>(-1))
	{
		HICON hIcon = AfxGetApp()->LoadIcon(info.m_nAppIconID);
		this->GetParentFrame()->SetIcon(hIcon, FALSE);
		if (CChildFrame* pChildFrame = dynamic_cast<CChildFrame*>(GetParentFrame()))
		{
			pChildFrame->UpdateTabIcon(TRUE); // themed terminal icon (keeps the legacy icon with the classic theme)
		}
	}
	if (CTerminalCtrl::IsSupported())
	{
		StartTerminal(strAppPathToHost, strAppArguments, info.m_strWorkingDir);
		return;
	}
	// legacy (Windows before 10 1809): the console window of the shell in the tab
	m_hJob = CreateWin32ProcessJob();
	m_hProcess = CreateWin32ProcessWithHWND(ResolveShell(strAppPathToHost), strAppArguments, info.m_bOpenFileMode, info.m_nWaitTime, info.m_bSilentStartup, info.m_HostMethod, info.m_strClassAppName);
	if (m_hWWND != NULL && ::SetParent(m_hWWND, this->m_hWnd)) // check for child app window handle and set parent of child app to CHostView
	{
		if (info.m_bRemoveTitleBarWindow)
		{
			SetWindowLong(m_hWWND, GWL_STYLE, WS_VISIBLE); // eraze title of child app window.
		}
		TemporarySettings.m_hLatestHostWND = m_hWWND; // for global control
		CRect rc;
		GetClientRect(rc);
		::MoveWindow(m_hWWND, 0, 0, rc.Width(), rc.Height(), TRUE);
		Log::Writef(Log::Level::Info, Log::Component::Application, _T("Created the host document for %s."), strAppName.GetString());
	}
	else // no child window for our process
	{
		Msg::Show("Host.Embed.Failed", { { L"app", strAppName } });
	}
}

BOOL CHostView::StartTerminal(const CString& strAppPathToHost, const CString& strAppArguments, const CString& strWorkingDir)
{
	m_pTerminal.reset(new CTerminalCtrl());
	if (!m_pTerminal->Create(this, AFX_IDW_PANE_FIRST + 1))
	{
		m_pTerminal.reset();
		Msg::Show("Host.Start.Failed", { { L"app", m_pDocument->GetTitle() } });
		return FALSE;
	}
	CRect rc;
	GetClientRect(rc);
	m_pTerminal->MoveWindow(rc);
	const CString strProgram = ResolveShell(strAppPathToHost);
	const DWORD error = strProgram.IsEmpty() ? ERROR_FILE_NOT_FOUND
		: m_pTerminal->Start(std::wstring(strProgram.GetString()), std::wstring(strAppArguments.GetString()), std::wstring(strWorkingDir.GetString()));
	if (error)
	{
		Msg::Show("Terminal.Start.Failed", { { L"app", m_pDocument->GetTitle() }, { L"error", ErrorText(error) } });
		return FALSE;
	}
	m_pTerminal->SetFocus();
	return TRUE;
}

BOOL CHostView::TypeText(const CString& strText)
{
	if (!m_pTerminal) return FALSE;
	m_pTerminal->TypeText(strText);
	return TRUE;
}

HANDLE CHostView::CreateWin32ProcessWithHWND(const CString& strAppPathToHost, const CString& strAppArguments, BOOL bOpenFileMode, int nWaitTime, BOOL bSilentStartup, HOST_METHOD HostMethod, const CString& strClassName)
{
	if (strAppPathToHost.IsEmpty()) return NULL;
	// the second parameter of CreateProcess should point to writable memory else it will raise access violation
	CString strCMD;
	if (bOpenFileMode)
	{
		strCMD = ESCAPSE_STRING_WITH_QUOTE(strAppPathToHost) + CSTRING_SPACE + ESCAPSE_STRING_WITH_QUOTE(strAppArguments);
	}
	else
	{
		strCMD = ESCAPSE_STRING_WITH_QUOTE(strAppPathToHost) + CSTRING_SPACE + strAppArguments;
	}
	PROCESS_INFORMATION processInfo = {};
	STARTUPINFO startupInfo = {};
	startupInfo.cb = sizeof(STARTUPINFO);
	startupInfo.dwFlags = STARTF_USESHOWWINDOW;
	startupInfo.wShowWindow = bSilentStartup ? SW_HIDE : SW_SHOWMAXIMIZED;

	// the program is given with its full path: the current folder is not searched for it
	LPTSTR szCmdline = strCMD.GetBuffer(strCMD.GetLength() + 1);
	const BOOL bCreated = ::CreateProcessW(strAppPathToHost, szCmdline, NULL, NULL, FALSE,
		CREATE_SUSPENDED, // into the job before it runs
		NULL, NULL, &startupInfo, &processInfo);
	strCMD.ReleaseBuffer();
	if (!bCreated)
	{
		Log::Writef(Log::Level::Error, Log::Component::Application, _T("Failed to start %s (error %lu)."), strAppPathToHost.GetString(), ::GetLastError());
		return NULL;
	}
	if (m_hJob && !::AssignProcessToJobObject(m_hJob, processInfo.hProcess))
	{
		Log::Write(Log::Level::Error, Log::Component::Application, _T("Failed to assign the application process to the host job."));
	}
	::ResumeThread(processInfo.hThread);
	::CloseHandle(processInfo.hThread);
	::WaitForInputIdle(processInfo.hProcess, nWaitTime);
	if (HostMethod == HOST_METHOD::USE_ENUMWINDOWS)
	{
		m_dwThreadId = processInfo.dwThreadId;
		// the console window can take a moment: look for it a few times (at most nWaitTime)
		for (int waited = 0; m_hWWND == NULL && waited <= nWaitTime; waited += 50)
		{
			::EnumWindows(&EnumWindowsProc, reinterpret_cast<LPARAM>(this)); // Iterate all windows to look up host application
			if (m_hWWND == NULL) Sleep(50);
		}
	}
	else if (HostMethod == HOST_METHOD::USE_FINDWINDOWS)
	{
		m_hWWND = ::FindWindow(strClassName, NULL); // Find window normal
	}
	else if (HostMethod == HOST_METHOD::USE_FOREGROUNDWINDOWS)
	{
		m_hWWND = ::GetForegroundWindow(); // Top most window is our target!
	}
	return processInfo.hProcess;
}

HANDLE CHostView::CreateWin32ProcessJob()
{
	HANDLE hJob = CreateJobObject(NULL, NULL); // all child processes are grouped (an unnamed job: no name clash)
	if (hJob == NULL)
	{
		Msg::Show("Host.Job.CreateFailed", { { L"name", m_pDocument ? m_pDocument->GetTitle() : CString() } });
		return NULL;
	}
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli = {};
	// Configure all child processes associated with the job to terminate when the main process terminated.
	jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	if (!SetInformationJobObject(hJob, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli)))
	{
		Msg::Show("Host.Job.ConfigureFailed");
	}
	return hJob;
}

int CHostView::CheckThreadID(HWND hwnd)
{
	DWORD pID;
	DWORD threadID = GetWindowThreadProcessId(hwnd, &pID); //get process id
	if (threadID == m_dwThreadId)
	{
		m_hWWND = hwnd; // hwnd is the window handle
		return 0;
	}
	return 1;
}

void CHostView::TerminateHostProcess()
{
	if (m_pTerminal)
	{
		m_pTerminal->Stop();
		return;
	}
	if (m_hJob)
	{
		if (!TerminateJobObject(m_hJob, EXIT_CODE_TERMINATE))
		{
			Log::Write(Log::Level::Warning, Log::Component::Application, _T("Unable to stop the hosted application job."));
		}
		DELETE_WIN32_HANDLE(m_hJob);
	}
	if (m_hProcess)
	{
		TerminateProcess(m_hProcess, EXIT_CODE_TERMINATE);
		DELETE_WIN32_HANDLE(m_hProcess);
	}
	m_hWWND = NULL; // the window belonged to the ended process
}

void CHostView::OnDraw(CDC * pDC)
{
	if (m_pTerminal) return; // the terminal covers the view
	// draw background
	CRect rect; GetClientRect(rect);
	HBRUSH hBrush = ::CreateSolidBrush(THEME_COLOR(PanelBackground));
	::FillRect(pDC->m_hDC, rect, hBrush);
	DeleteObject(hBrush);
}

BOOL CHostView::OnEraseBkgnd(CDC* pDC)
{
	if (m_pTerminal) return TRUE;
	return CView::OnEraseBkgnd(pDC);
}

int CHostView::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CView::OnCreate(lpCreateStruct) == -1)
		return -1;
	return 0;
}

void CHostView::OnSize(UINT nType, int cx, int cy)
{
	CView::OnSize(nType, cx, cy);
	if (m_pTerminal && m_pTerminal->GetSafeHwnd())
	{
		m_pTerminal->MoveWindow(0, 0, cx, cy);
	}
	else if (m_hWWND)
	{
		::MoveWindow(m_hWWND, 0, 0, cx, cy, TRUE);
	}
}

void CHostView::OnSetFocus(CWnd* pOldWnd)
{
	CView::OnSetFocus(pOldWnd);
	// the keyboard goes to the terminal (or to the embedded console)
	if (m_pTerminal && m_pTerminal->GetSafeHwnd()) m_pTerminal->SetFocus();
	else if (m_hWWND && ::IsWindow(m_hWWND)) ::SetFocus(m_hWWND);
}

void CHostView::OnEditCopy()
{
	if (m_pTerminal) m_pTerminal->Copy();
}

void CHostView::OnUpdateEditCopy(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(m_pTerminal && m_pTerminal->CanCopy());
}

void CHostView::OnEditPaste()
{
	if (m_pTerminal) m_pTerminal->PasteClipboard();
}

void CHostView::OnUpdateEditPaste(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(m_pTerminal && m_pTerminal->CanPaste());
}

void CHostView::OnEditSelectAll()
{
	if (m_pTerminal) m_pTerminal->SelectAll();
}

void CHostView::OnUpdateEditSelectAll(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(m_pTerminal != nullptr);
}

void CHostView::OnDisableUpdate(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(FALSE);
}
