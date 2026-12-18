/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Messages.h"
#include "Resource.h"
#include "VinaTextApp.h"
#include "SearchNavigatePathDlg.h"
#include "afxdialogex.h"
#include "AppUtil.h"
#include "MainFrm.h"
#include "AppSettings.h"
#include "TreeHelper.h"
#include "FindPathWorker.h"
#include "SearchProgressDlg.h"
#include "SearchFileText.h"
#include "Log.h"

// CSearchNavigatePathDlg dialog

IMPLEMENT_DYNAMIC(CSearchNavigatePathDlg, CDlgBase)

CSearchNavigatePathDlg::CSearchNavigatePathDlg(const CString& strFolder, CWnd* pParent /*=NULL*/)
	: CDlgBase(IDD_DIALOG_SEARCH_FILE, pParent)
{
	m_strFolder = strFolder;
	m_bMatchCase = FALSE;
	m_bSearchFileOnly = FALSE;
	m_bAddResultToEditor = FALSE;
	m_bAddResultToDockWindow = TRUE;
	m_bSearchWithSize = FALSE;
	m_bSearchWitheModifiedDate = FALSE;
	m_bSearchWitheCreatedDate = FALSE;
	m_bSearchInSubdirectory = TRUE;
	m_bSearchWithoutMatchName = FALSE;
	m_nRelaceResult = 0;
}

CSearchNavigatePathDlg::~CSearchNavigatePathDlg()
{
	*m_pAliveToken = false;   // a search waiting in OnBnClickedOk must not touch this window any more
}

void CSearchNavigatePathDlg::SetSearchFolder(const CString & strFolder)
{
	m_strFolder = strFolder;
	UpdateData(FALSE);
}

void CSearchNavigatePathDlg::SetForcusOnEditFileName()
{
	m_EditUndoRedo.SetFocus();
}

void CSearchNavigatePathDlg::DoDataExchange(CDataExchange* pDX)
{
	CDlgBase::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_EDIT_FILE_NAME, m_EditUndoRedo);
	DDX_Control(pDX, IDC_EDIT_SEARCH_ON_PATH, m_EditFilePath);
	DDX_Control(pDX, IDC_EDIT_PATH_FILTER, m_EditUndoRedo2);
	DDX_Text(pDX, IDC_EDIT_SEARCH_ON_PATH, m_strFolder);
	DDX_Check(pDX, IDC_CHECK_SERACH_FILE_MATCH_CASE, m_bMatchCase);
	DDX_Check(pDX, IDC_CHECK_SERACH_FILE_ONLY, m_bSearchFileOnly);
	DDX_Check(pDX, IDC_CHECK_ADD_TO_EDITOR, m_bAddResultToEditor);
	DDX_Check(pDX, IDC_CHECK_SERACH_IN_SUBDIRECTORY, m_bSearchInSubdirectory);
	DDX_Check(pDX, IDC_CHECK_SERACH_FILE_SIZE, m_bSearchWithSize);
	DDX_Check(pDX, IDC_CHECK_DATE_MODIFIED_BETWEEN, m_bSearchWitheModifiedDate);
	DDX_Check(pDX, IDC_CHECK_DATE_CREATED_BETWEEN, m_bSearchWitheCreatedDate);
	DDX_Check(pDX, IDC_CHECK_SEARCH_WITHOUT_MATCH_NAME, m_bSearchWithoutMatchName);
	DDX_Control(pDX, IDC_DATETIMEPICKER_START, m_StartModifiedDatePicker);
	DDX_Control(pDX, IDC_DATETIMEPICKER_END, m_EndModifiedDatePicker);
	DDX_Check(pDX, IDC_CHECK_ADD_TO_SEARCH_FILE_RESULT_WINDOW, m_bAddResultToDockWindow);
	DDX_Radio(pDX, IDC_RADIO_SEARCH_RESULT_REPLACE, m_nRelaceResult);
	DDX_Control(pDX, IDC_DATETIMEPICKER_START_CREATED, m_StartCreatedDatePicker);
	DDX_Control(pDX, IDC_DATETIMEPICKER_END_CREATED, m_EndCreatedDatePicker);
}

BOOL CSearchNavigatePathDlg::OnInitDialog()
{

	CDlgBase::OnInitDialog();

	// dialog translation
	//SetDlgItemText(IDC_CHECK_ADD_TO_EDITOR, _T("Add Result To New Editor"));

	// enable the browse button and put the control in file browse mode
	m_EditFilePath.EnableFolderBrowse();
	m_EditFilePath.SetCueBanner(Loc::T("search.search_path", L"Search path..."));
	m_EditUndoRedo.SetCueBanner(Loc::T("search.search_name", L"Search name..."));
	m_EditUndoRedo2.SetWindowText(_T("*.*;"));
	// file size in megabytes (decimals allowed); an empty box is no limit
	SetDlgItemText(IDC_EDIT_MIN_FILE_SIZE, _T("0"));
	SetDlgItemText(IDC_EDIT_MAX_FILE_SIZE, _T(""));
	static_cast<CEdit*>(GetDlgItem(IDC_EDIT_MIN_FILE_SIZE))->SetCueBanner(Loc::T("search.no_minimum", L"No minimum"));
	static_cast<CEdit*>(GetDlgItem(IDC_EDIT_MAX_FILE_SIZE))->SetCueBanner(Loc::T("search.no_maximum", L"No maximum"));

	OnBnClickedCheckSerachFileSize();
	OnBnClickedCheckDateCreatedBetween();
	OnBnClickedCheckDateModifiedBetween();

	::DragAcceptFiles(m_hWnd, TRUE);

	return TRUE;  // return TRUE  unless you set the focus to a control
}

void CSearchNavigatePathDlg::PostNcDestroy()
{
	/*Close & Delete a modeless Dialogs.
	A proper Way is : Override PostNcDestroy, OnOk() and OnCancel() for the Modeless Dialogs*/
	CDlgBase::PostNcDestroy();
	delete this;
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	ASSERT(pFrame);
	if (!pFrame) return;
	pFrame->GetFileExplorerCtrl().ReleaseSearchFileDlg();
}

void CSearchNavigatePathDlg::OnCancel()
{
	// a search that still runs (only when the window is closed by VinaText itself: the progress window keeps the
	// user away from this one) is asked to stop; its thread ends on its own
	if (m_pActiveFinder) m_pActiveFinder->RequestCancel();
	CDlgBase::DestroyWindow();
}

BOOL CSearchNavigatePathDlg::PreTranslateMessage(MSG * pMsg)
{
	switch (pMsg->message)
	{
		case WM_KEYDOWN:
		{
			switch (pMsg->wParam)
			{
			case VK_RETURN:
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000))
				{
					CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
					ASSERT(pFrame);
					if (pFrame)
					{
						pFrame->GetFileExplorerCtrl().OpenSelectedPath();
						m_EditUndoRedo.SetFocus();
					}
					return TRUE;
				}
				break;
			}
			case 'Q':
			{
				if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
				{
					CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
					ASSERT(pFrame);
					if (pFrame)
					{
						pFrame->GetFileExplorerCtrl().SetFocus();
					}
					return TRUE;
				}
				break;
			}
			break;
			}
		}
	}
	return CDlgBase::PreTranslateMessage(pMsg);
}

BEGIN_MESSAGE_MAP(CSearchNavigatePathDlg, CDlgBase)
	ON_WM_DROPFILES()
	ON_BN_CLICKED(IDOK, &CSearchNavigatePathDlg::OnBnClickedOk)
	ON_EN_CHANGE(IDC_EDIT_FILE_NAME, &CSearchNavigatePathDlg::OnEnChangeEditSearchName)
	ON_EN_CHANGE(IDC_EDIT_PATH_FILTER, &CSearchNavigatePathDlg::OnEnChangeEditFilter)
	ON_BN_CLICKED(IDC_BUTTON_SEARCH_PATH_NEXT_MATCH, &CSearchNavigatePathDlg::OnBnClickedButtonSearchPathNextMatch)
	ON_BN_CLICKED(IDC_CHECK_SERACH_FILE_SIZE, &CSearchNavigatePathDlg::OnBnClickedCheckSerachFileSize)
	ON_BN_CLICKED(IDC_CHECK_DATE_CREATED_BETWEEN, &CSearchNavigatePathDlg::OnBnClickedCheckDateCreatedBetween)
	ON_BN_CLICKED(IDC_CHECK_DATE_MODIFIED_BETWEEN, &CSearchNavigatePathDlg::OnBnClickedCheckDateModifiedBetween)
	ON_BN_CLICKED(IDC_CHECK_SEARCH_WITHOUT_MATCH_NAME, &CSearchNavigatePathDlg::OnBnClickedCheckSearchAllPath)
	ON_BN_CLICKED(IDC_BUTTON_REVEAL_SEARCH_FOLDER, &CSearchNavigatePathDlg::OnBnClickedButtonRevealSearchFolder)
END_MESSAGE_MAP()

// CSearchNavigatePathDlg message handlers

UINT CSearchNavigatePathDlg::FindBackgroundThreadProc(LPVOID pParam)
{
	CFindPathWorker* pFinder = reinterpret_cast<CFindPathWorker*>(pParam);
	if (pFinder == NULL)
	{
		return 1;
	}
	pFinder->FindPathWithCondition();
	return 0; // thread completed successfully
}

// a size box in megabytes; an empty box: no limit (returns true with dValue < 0)
static bool ReadSizeMB(CWnd* pDlg, UINT nId, double& dValue)
{
	CString strText;
	pDlg->GetDlgItemText(nId, strText);
	strText.Trim();
	strText.Replace(_T(','), _T('.'));
	if (strText.IsEmpty()) { dValue = -1; return true; }
	LPTSTR pEnd = nullptr;
	dValue = _tcstod(strText, &pEnd);
	return pEnd && *pEnd == 0 && dValue >= 0 && dValue <= 1024.0 * 1024.0 * 1024.0;   // up to 1 PB
}

// the date of a picker with the time of day given (the pickers show dates only)
static CTime DayTime(CDateTimeCtrl& picker, int nHour, int nMinute, int nSecond)
{
	CTime t;
	picker.GetTime(t);
	return CTime(t.GetYear(), t.GetMonth(), t.GetDay(), nHour, nMinute, nSecond);
}

void CSearchNavigatePathDlg::OnBnClickedOk()
{
	if (m_pActiveFinder) return;   // a search runs already
	UpdateData();

	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	ASSERT(pFrame);
	if (!pFrame) return;

	CString strSearchTarget;
	GetDlgItem(IDC_EDIT_FILE_NAME)->GetWindowTextW(strSearchTarget);
	int nIndex = strSearchTarget.ReverseFind(':'); // after : search target will reset
	if (nIndex != -1)
	{
		strSearchTarget = strSearchTarget.Right(strSearchTarget.GetLength() - nIndex - 1).Trim();
		if (strSearchTarget.IsEmpty() && !m_bSearchWithoutMatchName)
		{
			Msg::Show("Search.Navigate.EmptyAfterColon");
			return;
		}
	}
	if (strSearchTarget.IsEmpty() && !m_bSearchWithoutMatchName)
	{
		Msg::Show("Search.Navigate.InvalidText");
		return;
	}
	m_strFolder.Trim();
	if (m_strFolder.IsEmpty() || !PathFileExists(m_strFolder) || !PathUtils::IsDirectory(m_strFolder))
	{
		Msg::Show("Search.Path.NotFound", { { L"path", m_strFolder } });
		return;
	}

	// sizes in megabytes; an empty box is no limit
	double dMinMB = -1, dMaxMB = -1;
	if (m_bSearchWithSize)
	{
		if (!ReadSizeMB(this, IDC_EDIT_MIN_FILE_SIZE, dMinMB) || !ReadSizeMB(this, IDC_EDIT_MAX_FILE_SIZE, dMaxMB))
		{
			Msg::Show("Search.Navigate.SizeInvalid");
			return;
		}
		if (dMinMB >= 0 && dMaxMB >= 0 && dMinMB > dMaxMB)
		{
			Msg::Show("Search.Navigate.SizeRange");
			return;
		}
	}
	const double dMinBytes = dMinMB < 0 ? 0.0 : dMinMB * 1024.0 * 1024.0;
	const double dMaxBytes = dMaxMB < 0 ? -1.0 : dMaxMB * 1024.0 * 1024.0;

	// whole days: from the start of the first day to the end of the last one
	CTime StartModifiedDate, EndModifiedDate, StartCreatedDate, EndCreatedDate;
	if (m_bSearchWitheModifiedDate)
	{
		StartModifiedDate = DayTime(m_StartModifiedDatePicker, 0, 0, 0);
		EndModifiedDate = DayTime(m_EndModifiedDatePicker, 23, 59, 59);
		if (StartModifiedDate > EndModifiedDate) { Msg::Show("Search.Navigate.DateRange"); return; }
	}
	if (m_bSearchWitheCreatedDate)
	{
		StartCreatedDate = DayTime(m_StartCreatedDatePicker, 0, 0, 0);
		EndCreatedDate = DayTime(m_EndCreatedDatePicker, 23, 59, 59);
		if (StartCreatedDate > EndCreatedDate) { Msg::Show("Search.Navigate.DateRange"); return; }
	}

	const BOOL bAppendResult = m_nRelaceResult != 0;
	if (!bAppendResult)
	{
		pFrame->ClearDataOnDockPane(DOCKABLE_PANE_TYPE::PATH_RESULT_PANE);
	}

	CString strSearchFilter;
	GetDlgItem(IDC_EDIT_PATH_FILTER)->GetWindowTextW(strSearchFilter);

	auto startMeasureTime = OSUtils::StartBenchmark();
	std::unique_ptr<CFindPathWorker> pFinder = std::make_unique<CFindPathWorker>(m_strFolder,
		strSearchTarget,
		strSearchFilter,
		m_bMatchCase,
		m_bSearchFileOnly,
		m_bSearchWithSize,
		m_bSearchWitheModifiedDate,
		m_bSearchWitheCreatedDate,
		m_bSearchInSubdirectory,
		m_bSearchWithoutMatchName,
		dMinBytes,
		dMaxBytes,
		StartModifiedDate,
		EndModifiedDate,
		StartCreatedDate,
		EndCreatedDate);

	// on a worker thread, with the progress window: its Stop button ends the search (the paths found so far are kept)
	const std::shared_ptr<bool> pAlive = m_pAliveToken;
	CWinThread* pThread = ::AfxBeginThread(FindBackgroundThreadProc, (LPVOID)pFinder.get(), THREAD_PRIORITY_NORMAL, 0, CREATE_SUSPENDED, NULL);
	if (!pThread) return;
	pThread->m_bAutoDelete = FALSE;   // the handle stays valid until the wait is over
	m_pActiveFinder = pFinder.get();
	{
		CFindPathWorker* pWorker = pFinder.get();
		CSearchProgressDlg progress(Loc::T("search.search_all", L"Search All"),
			m_bSearchWithoutMatchName ? SearchProgressHeading(SearchActivity::List, CString(), m_strFolder) : SearchProgressHeading(SearchActivity::Find, strSearchTarget, m_strFolder),
			[pWorker]() { pWorker->RequestCancel(); }, this);
		pThread->ResumeThread();
		SearchFileText::WaitForThread(pThread->m_hThread, [&]()
		{
			CString strDetail;
			strDetail = Loc::F("search.checked_found", L"{1} checked, {2} found", pWorker->GetCheckedCount(), pWorker->GetFoundCount());
			progress.Update(pWorker->GetCurrentFindProgress(), pWorker->GetCurrentPath(), strDetail);
		});
	}
	delete pThread;
	if (!*pAlive) return;   // the window was closed meanwhile
	m_pActiveFinder = nullptr;
	if (pFinder->IsCancelled())
	{
		Log::Write(Log::Level::Info, Log::Component::Search, _T("Stopped by the user; the results are incomplete."));
	}

	if (m_bAddResultToDockWindow) // send data to dock window
	{
		pFrame->AddPathResultDataToPane(pFinder->m_pathResultDataList, strSearchTarget, pFinder->m_nTotalSearch, OSUtils::StopBenchmark(startMeasureTime), bAppendResult, m_bSearchWithoutMatchName);
	}

	if (m_bAddResultToEditor) // send data to editor window
	{
		CString strResultSearch;
		for (const auto& data : pFinder->m_pathResultDataList)
		{
			strResultSearch += data._strPathName + _T(" | ")
				+ data._strLocation + _T(" | ")
				+ data._strPathType + _T(" | ")
				+ data._strPathSize + _T(" | ")
				+ data._strReadOnly + _T(" | ")
				+ data._strPathCreatedTime + _T(" | ")
				+ data._strPathModifiedTime + EDITOR_NEW_LINE;
		}
		AppUtils::CreateNewEditorWithText(Loc::T("search.search_path_result", L"Search Path Result"), strResultSearch);
	}
}

void CSearchNavigatePathDlg::OnEnChangeEditSearchName()
{
	if (AppSettingMgr.m_bEnablePathNavigation)
	{
		CString strSearchWhat;
		m_EditUndoRedo.GetWindowText(strSearchWhat);
		CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
		ASSERT(pFrame);
		if (!pFrame) return;
		if (strSearchWhat.IsEmpty())
		{
			pFrame->RevealInExplorerWindow(m_strFolder);
			m_ListPathIgnore.clear();
		}
		else
		{
			int nIndex = strSearchWhat.ReverseFind(':'); // after : search target will reset
			if (nIndex != -1)
			{
				strSearchWhat = strSearchWhat.Right(strSearchWhat.GetLength() - nIndex - 1).Trim();
				if (strSearchWhat.IsEmpty())
				{
					m_ListPathIgnore.clear();
					return;
				}
			}
			CString strMatchedPath = pFrame->GetFileExplorerCtrl().GetPathNavigation(strSearchWhat.MakeLower());
			pFrame->RevealInExplorerWindow(strMatchedPath);
			if (PathFileExists(strMatchedPath))
			{
				m_ListPathIgnore.push_back(strMatchedPath);
			}
		}
		m_EditUndoRedo.SetFocus();
	}
}

void CSearchNavigatePathDlg::OnEnChangeEditFilter()
{
	CString strSearchFilter;
	m_EditUndoRedo2.GetWindowText(strSearchFilter);
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	ASSERT(pFrame);
	if (!pFrame) return;
	if (strSearchFilter.IsEmpty())
	{
		m_EditUndoRedo2.SetWindowText(_T("*.*;"));
		m_EditUndoRedo2.SetFocusEx();
	}
}

void CSearchNavigatePathDlg::OnBnClickedButtonSearchPathNextMatch()
{
	CString strSearchWhat;
	m_EditUndoRedo.GetWindowText(strSearchWhat);
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	ASSERT(pFrame);
	if (!pFrame) return;
	if (PathFileExists(m_strFolder) && !strSearchWhat.IsEmpty())
	{
		int nIndex = strSearchWhat.ReverseFind(':'); // after : search target will reset
		if (nIndex != -1)
		{
			strSearchWhat = strSearchWhat.Right(strSearchWhat.GetLength() - nIndex - 1).Trim();
			if (strSearchWhat.IsEmpty())
			{
				m_ListPathIgnore.clear();
				return;
			}
		}
		CString strMatchedPath = pFrame->GetFileExplorerCtrl().GetPathNavigationIgnore(strSearchWhat.MakeLower(), m_ListPathIgnore);
		if (PathFileExists(strMatchedPath))
		{
			if (pFrame->GetFileExplorerCtrl().GetSelectedPath() == strMatchedPath)
			{
				if (m_ListPathIgnore.empty())
				{
					m_ListPathIgnore.push_back(strMatchedPath);
				}
				strMatchedPath = pFrame->GetFileExplorerCtrl().GetPathNavigationIgnore(strSearchWhat.MakeLower(), m_ListPathIgnore);
				pFrame->RevealInExplorerWindow(strMatchedPath);
				m_ListPathIgnore.push_back(strMatchedPath);
			}
			else
			{
				pFrame->RevealInExplorerWindow(strMatchedPath);
				m_ListPathIgnore.push_back(strMatchedPath);
			}
		}
		else
		{
			if (!m_ListPathIgnore.empty())
			{
				for (auto const& path : m_ListPathIgnore)
				{
					CString strTempPath = path;
					if (PathUtils::GetLastLevelPath(strTempPath).MakeLower().Find(strSearchWhat.MakeLower()) != -1)
					{
						pFrame->RevealInExplorerWindow(path);
						break;
					}
				}
				m_ListPathIgnore.clear();
			}
		}
	}
	else
	{
		Msg::Show("Search.Navigate.InvalidText");
	}
	m_EditUndoRedo.SetFocus();
}

void CSearchNavigatePathDlg::OnBnClickedCheckSerachFileSize()
{
	UpdateData();
	if (m_bSearchWithSize)
	{
		GetDlgItem(IDC_EDIT_MIN_FILE_SIZE)->EnableWindow(TRUE);
		GetDlgItem(IDC_EDIT_MAX_FILE_SIZE)->EnableWindow(TRUE);
	}
	else
	{
		GetDlgItem(IDC_EDIT_MIN_FILE_SIZE)->EnableWindow(FALSE);
		GetDlgItem(IDC_EDIT_MAX_FILE_SIZE)->EnableWindow(FALSE);
	}
}


void CSearchNavigatePathDlg::OnBnClickedCheckDateCreatedBetween()
{
	UpdateData();
	if (m_bSearchWitheCreatedDate)
	{
		GetDlgItem(IDC_DATETIMEPICKER_START_CREATED)->EnableWindow(TRUE);
		GetDlgItem(IDC_DATETIMEPICKER_END_CREATED)->EnableWindow(TRUE);
	}
	else
	{
		GetDlgItem(IDC_DATETIMEPICKER_START_CREATED)->EnableWindow(FALSE);
		GetDlgItem(IDC_DATETIMEPICKER_END_CREATED)->EnableWindow(FALSE);
	}
}

void CSearchNavigatePathDlg::OnBnClickedCheckDateModifiedBetween()
{
	UpdateData();
	if (m_bSearchWitheModifiedDate)
	{
		GetDlgItem(IDC_DATETIMEPICKER_START)->EnableWindow(TRUE);
		GetDlgItem(IDC_DATETIMEPICKER_END)->EnableWindow(TRUE);
	}
	else
	{
		GetDlgItem(IDC_DATETIMEPICKER_START)->EnableWindow(FALSE);
		GetDlgItem(IDC_DATETIMEPICKER_END)->EnableWindow(FALSE);
	}
}

void CSearchNavigatePathDlg::OnBnClickedCheckSearchAllPath()
{
	UpdateData();
	if (m_bSearchWithoutMatchName)
	{
		GetDlgItem(IDC_EDIT_FILE_NAME)->EnableWindow(FALSE);
		GetDlgItem(IDC_CHECK_SERACH_FILE_MATCH_CASE)->EnableWindow(FALSE);
	}
	else
	{
		GetDlgItem(IDC_EDIT_FILE_NAME)->EnableWindow(TRUE);
		GetDlgItem(IDC_CHECK_SERACH_FILE_MATCH_CASE)->EnableWindow(TRUE);
	}
}

void CSearchNavigatePathDlg::OnDropFiles(HDROP hDropInfo)
{
	CDlgBase::OnDropFiles(hDropInfo);
	int nCntFiles = DragQueryFile(hDropInfo, -1, 0, 0);
	if (nCntFiles == 1)
	{
		CEdit* pEdit = (CEdit*)GetDlgItem(IDC_EDIT_SEARCH_ON_PATH);
		if (pEdit)
		{
			TCHAR szPath[_MAX_PATH];
			szPath[0] = 0;
			::DragQueryFile(hDropInfo, 0, szPath, _MAX_PATH);
			if (PathUtils::IsDirectory(szPath))
			{
				pEdit->SetWindowTextW(szPath);
			}
			else
			{
				pEdit->SetWindowTextW(PathUtils::GetContainerPath(szPath));
			}
		}
	}
	DragFinish(hDropInfo);
}

void CSearchNavigatePathDlg::OnBnClickedButtonRevealSearchFolder()
{
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	ASSERT(pFrame); if (!pFrame) return;
	pFrame->RevealInExplorerWindow(m_strFolder);
}
