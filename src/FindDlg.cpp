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
#include "FindDlg.h"
#include "afxdialogex.h"
#include "AppUtil.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "Editor.h"
#include "ScrollHelper.h"
#include "ComboboxRegexHelper.h"
#include "MainFrm.h"
#include "SearchProgressDlg.h"
#include "AppSettings.h"
#include "FileUtil.h"
#include "GuiUtils.h"
#include "SearchAndReplaceDlg.h"

#pragma warning(disable : 4244)

IMPLEMENT_DYNAMIC(CFindDlg, CDialogEx)

CFindDlg::CFindDlg(CWnd* pParent /*=NULL*/)
	: CDlgBase(CFindDlg::IDD, pParent)
{
	SetPaneDialog(TRUE);
	m_bMatchcase = FALSE;
	m_bMatchregex = FALSE;
	m_bMatchwords = FALSE;
	m_bAppendResult = FALSE;
	m_bShowFileNameOnly = FALSE;
	m_bExcludeSubFolder = FALSE;
	m_strFileFilter = _T("*.*;");
	m_pScrollHelper = std::make_unique<CScrollHelper>();
	m_pScrollHelper->AttachWnd(this);
	m_pScrollHelper->SetDisplaySize(200, 560);
}

CFindDlg::~CFindDlg()
{
	*m_pAliveToken = false;
	if (m_pActiveFinder) m_pActiveFinder->RequestCancel();
}

UINT CFindDlg::FindBackgroundThreadProc(LPVOID pParam)
{
	CFindTextWorker* pFinder = reinterpret_cast<CFindTextWorker*>(pParam);
	if (pFinder == NULL)
	{
		return 1;
	}
	pFinder->FindInFolder();
	return 0; // thread completed successfully
}

void CFindDlg::DoDataExchange(CDataExchange* pDX)
{
	CDlgBase::DoDataExchange(pDX);
	DDX_Control(pDX, ID_EDITOR_SEARCH_FILE_FILTER_EDIT, m_EditFilter);
	DDX_Control(pDX, ID_EDITOR_SEARCH_PATH_SPECIFIC_EDIT, m_EditSpecialPath);
	DDX_Control(pDX, ID_EDITOR_SEARCH_COMBO, m_comboSearchWhat);
	DDX_Control(pDX, ID_EDITOR_SEARCH_SCOPE_COMBO, m_comboSearchScope);
	DDX_Check(pDX, ID_EDITOR_SEARCH_CHECK_MATCH_CASE, m_bMatchcase);
	DDX_Check(pDX, ID_EDITOR_SEARCH_CHECK_REGEX, m_bMatchregex);
	DDX_Check(pDX, ID_EDITOR_SEARCH_CHECK_MATCH_WHOLE, m_bMatchwords);	
	DDX_Check(pDX, ID_EDITOR_SEARCH_CHECK_APPEND_SEACH_RESULT, m_bAppendResult);
	DDX_Check(pDX, ID_EDITOR_SEARCH_CHECK_SHOW_FILE_NAME, m_bShowFileNameOnly);
	DDX_Check(pDX, ID_EDITOR_SEARCH_CHECK_EXCLUDE_SUB_FOLDER, m_bExcludeSubFolder);
	DDX_Text(pDX, ID_EDITOR_SEARCH_FILE_FILTER_EDIT, m_strFileFilter);
	DDX_Text(pDX, ID_EDITOR_SEARCH_PATH_SPECIFIC_EDIT, m_strSpecificPath);
	DDX_Control(pDX, ID_EDITOR_SEARCH_REGEX_COMBO, m_combRegexPattern);
}

BEGIN_MESSAGE_MAP(CFindDlg, CDlgBase)
	ON_CBN_EDITCHANGE(ID_EDITOR_SEARCH_COMBO, OnSearchEditChange)
	ON_EN_CHANGE(ID_EDITOR_SEARCH_FILE_FILTER_EDIT, OnFilterEditChange)
	ON_BN_CLICKED(ID_EDITOR_SEARCH_NEXT, OnSearchNext)
	ON_BN_CLICKED(ID_EDITOR_SEARCH_PREVIOUS, OnSeachPrevious)
	ON_BN_CLICKED(ID_EDITOR_SEARCH_ALL, OnSearchAll)
	ON_BN_CLICKED(ID_EDITOR_SEARCH_CHECK_REGEX, OnClickCheckBoxRegex)
	ON_CBN_SELCHANGE(ID_EDITOR_SEARCH_COMBO, OnCbnSelchangeSearchEditCombo)
	ON_CBN_SELCHANGE(ID_EDITOR_SEARCH_SCOPE_COMBO, OnCbnSelchangeSearchScope)
	ON_CBN_SELCHANGE(ID_EDITOR_SEARCH_REGEX_COMBO, OnCbnSelchangeRegexPattern)
	ON_WM_HSCROLL()
	ON_WM_VSCROLL()
	ON_WM_MOUSEWHEEL()
	ON_WM_SIZE()
	ON_WM_DROPFILES()
END_MESSAGE_MAP()

BOOL CFindDlg::OnInitDialog()
{
	CDlgBase::OnInitDialog();

	InitComboSearchScope();
	InitComboRegexPattern();

	
	OnCbnSelchangeSearchScope();

	// enable the browse button and put the control in file browse mode
	m_EditSpecialPath.EnableFolderBrowse();

	m_comboSearchWhat.SetCueBanner(Loc::T("search.target", L"target..."));

	OnClickCheckBoxRegex();

	LoadDialogState();

	OnSearchEditChange();

	UpdateData(FALSE);

	::DragAcceptFiles(m_hWnd, TRUE);

	RegisterResizingControls();

	return TRUE;
}

BOOL CFindDlg::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message == WM_KEYDOWN)
	{
		if (pMsg->wParam == VK_ESCAPE)
		{
			auto pActiveDoc = dynamic_cast<CEditorDoc*>(AppUtils::GetMDIActiveDocument());
			if (pActiveDoc && pActiveDoc->GetEditorCtrl())
			{
				pActiveDoc->GetEditorCtrl()->SetFocus();
			}
			return TRUE;
		}
		else if (pMsg->wParam == 'H')
		{
			if ((GetKeyState(VK_CONTROL) & 0x8000) && (GetKeyState(VK_SHIFT) & 0x8000))
			{
				auto const pParent = GetParent()->GetParent();
				auto const pQSDialog = dynamic_cast<CSearchAndReplaceWindowDlg*>(pParent);
				if (pQSDialog)
				{
					CString strSearchWhat;
					m_comboSearchWhat.GetWindowText(strSearchWhat);
					pQSDialog->InitSearchReplaceFromEditor(strSearchWhat, SEARCH_REPLACE_GOTO_DLG_TYPE::REPLACE);
					return TRUE;
				}
			}
		}
	}
	return CDlgBase::PreTranslateMessage(pMsg);
}

void CFindDlg::InitSearchReplaceFromEditor(const CString& strSearchWhat, BOOL bSelectEditbox)
{
	m_comboSearchWhat.SetWindowTextW(strSearchWhat);
	if (bSelectEditbox)
		m_comboSearchWhat.SetFocus();
	else
		m_comboSearchWhat.SetFocusEx();
	OnCbnSelchangeSearchScope();
	SaveSearchString(strSearchWhat);
	if (strSearchWhat.IsEmpty())
	{
		EnableButtons(FALSE);
	}
	else
	{
		EnableButtons(TRUE);
	}
}

void CFindDlg::SearchFromEditor(const CString& strSearchWhat, SEARCH_TYPE searchType,
	BOOL bSeacrhNext, BOOL bHideMessageBox, BOOL bSaveSearchWord)
{
	// reset flags
	m_bMatchcase = FALSE;
	m_bMatchregex = FALSE;
	m_bMatchwords = FALSE;

	if (searchType == SEARCH_TYPE::MACTCH_CASE)
	{
		m_bMatchcase = TRUE;
	}
	else if (searchType == SEARCH_TYPE::MACTCH_WORD)
	{
		m_bMatchwords = TRUE;
	}
	else if (searchType == SEARCH_TYPE::REGEX)
	{
		m_bMatchregex = TRUE;
	}

	if (bSeacrhNext)
	{
		DoSearchNext(strSearchWhat, bHideMessageBox, bSaveSearchWord);
	}
	else
	{
		DoSeachPrevious(strSearchWhat);
	}
}

void CFindDlg::SetFocusComboSearchWhat()
{
	m_comboSearchWhat.SetFocus();
}

void CFindDlg::InitSearchReplaceFromExplorer(const CString& strFolderPath)
{
	m_comboSearchScope.SetCurSel(3);
	OnCbnSelchangeSearchScope();
	m_strSpecificPath = strFolderPath;
	m_comboSearchWhat.SetFocus();
	UpdateData(FALSE);
}

void CFindDlg::OnSearchNext()
{
	UpdateData(TRUE);
	CString strSearchWhat;
	m_comboSearchWhat.GetWindowText(strSearchWhat);
	DoSearchNext(strSearchWhat, FALSE);
}

void CFindDlg::DoSearchNext(CString strSearchWhat, BOOL bHideMessageBox, BOOL bSaveSearchWord)
{
	if (strSearchWhat.IsEmpty()) return;
	UpdateSearchOptions();
	auto const pView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
	if (pView)
	{
		auto pEditor = pView->GetEditorCtrl();
		if (pEditor != NULL)
		{
			if (bSaveSearchWord)
			{
				SaveSearchString(strSearchWhat);
			}
			CFindTextWorker::SearchForwardOnEditor(pEditor, strSearchWhat, m_nSearchOptions, bHideMessageBox);
		}
	}
}

void CFindDlg::DoSeachPrevious(CString strSearchWhat)
{
	if (strSearchWhat.IsEmpty()) return;
	UpdateSearchOptions();
	auto const pView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
	if (pView)
	{
		auto pEditor = pView->GetEditorCtrl();
		if (pEditor != NULL)
		{
			SaveSearchString(strSearchWhat);
			CFindTextWorker::SearchBackwardOnEditor(pEditor, strSearchWhat, m_nSearchOptions);
		}
	}
	m_comboSearchWhat.SetFocusEx();
}

void CFindDlg::OnSeachPrevious()
{
	UpdateData(TRUE);
	CString strSearchWhat;
	m_comboSearchWhat.GetWindowText(strSearchWhat);
	DoSeachPrevious(strSearchWhat);
}

void CFindDlg::SearchAllInDocument(CDocument* pDoc,
	TEXT_RESULT_SEARCH_REPLACE_DATA& ResultSearchData,
	const CString& strSearchWhat,
	unsigned int nSearchOptions)
{
	auto const pEditorDoc = dynamic_cast<CEditorDoc*>(pDoc);
	if (pEditorDoc)
	{
		auto pEditor = pEditorDoc->GetEditorCtrl();
		if (pEditor != NULL)
		{
			CString strFilePath = pEditorDoc->GetPathName();
			if (strFilePath.IsEmpty())
			{
				strFilePath = pEditorDoc->GetTitle();
			}
			if (CFindTextWorker::SearchAllInEditor(strFilePath, pEditor, ResultSearchData, strSearchWhat, nSearchOptions))
			{
				ResultSearchData._nMatchedFiles++;
			}
		}
	}
}

void CFindDlg::RegisterResizingControls()
{
	BOOL bOk = FALSE;
	bOk = m_resizer.Hook(this);
	ASSERT(bOk);

	bOk = m_resizer.SetAnchor(ID_EDITOR_SEARCH_FILE_FILTER_EDIT, ANCHOR_HORIZONTALLY);
	ASSERT(bOk);
	bOk = m_resizer.SetAnchor(ID_EDITOR_SEARCH_PATH_SPECIFIC_EDIT, ANCHOR_HORIZONTALLY);
	ASSERT(bOk);
	bOk = m_resizer.SetAnchor(ID_EDITOR_SEARCH_REGEX_COMBO, ANCHOR_HORIZONTALLY);
	ASSERT(bOk);
	bOk = m_resizer.SetAnchor(ID_EDITOR_SEARCH_COMBO, ANCHOR_HORIZONTALLY);
	ASSERT(bOk);
	bOk = m_resizer.SetAnchor(ID_EDITOR_SEARCH_SCOPE_COMBO, ANCHOR_HORIZONTALLY);
	ASSERT(bOk);
	bOk = m_resizer.SetAnchor(ID_EDITOR_SEARCH_GROUPBOX, ANCHOR_HORIZONTALLY);
	ASSERT(bOk);
}

void CFindDlg::OnSearchAll()
{
	UpdateData(TRUE);

	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	ASSERT(pFrame);
	if (!pFrame) return;
	if (m_hThreadFindBackground) // a search runs already (its progress window has the Stop button)
	{
		if (m_pActiveFinder) m_pActiveFinder->RequestCancel();
		return; // the running OnSearchAll shows what was found until then
	}
	if (m_bAppendResult == FALSE)
	{
		pFrame->ClearDataOnDockPane(DOCKABLE_PANE_TYPE::SEARCH_RESULT_PANE);
	}

	UpdateSearchOptions();

	TEXT_RESULT_SEARCH_REPLACE_DATA ResultSearchData;
	
	auto startMeasure = OSUtils::StartBenchmark();

	CString strSearchWhat;
	m_comboSearchWhat.GetWindowText(strSearchWhat);
	if (strSearchWhat.IsEmpty()) return;

	SaveSearchString(strSearchWhat);

	CString strSearchScope;
	m_comboSearchScope.GetWindowText(strSearchScope);
	if (strSearchScope == Loc::T("search.current_file", L"Current File"))
	{
		ResultSearchData._nTotalSearchFile = 1;
		SearchAllInDocument(AppUtils::GetMDIActiveDocument(), ResultSearchData, strSearchWhat, m_nSearchOptions);
	}
	else if (strSearchScope == Loc::T("search.all_opened_files", L"All Opened Files"))
	{
		auto vecDocs = AppUtils::GetAllDocuments();
		ResultSearchData._nTotalSearchFile = (unsigned int)vecDocs.size();
		for (auto const& doc : vecDocs)
		{
			SearchAllInDocument(doc, ResultSearchData, strSearchWhat, m_nSearchOptions);
		}
	}
	else if (strSearchScope == Loc::T("search.container_folder", L"Container Folder"))
	{
		auto const pDoc = AppUtils::GetMDIActiveDocument();
		if (pDoc)
		{
			CString strFilePath = pDoc->GetPathName();
			if (PathFileExists(strFilePath))
			{
				CString strContainerFoler = PathUtils::GetContainerPath(strFilePath);
				if (!RunFolderSearch(strContainerFoler, strSearchWhat, ResultSearchData)) return; // dialog destroyed while searching
			}
			else
			{
				Msg::Show("Search.Container.NoPath");
				return;
			}
		}
	}
	else if (strSearchScope == Loc::T("search.specific_path", L"Specific Path"))
	{
		if (m_strSpecificPath.IsEmpty())
		{
			Msg::Show("Search.Path.Empty");
			return;
		}
		if (PathFileExists(m_strSpecificPath))
		{
			if (!PathUtils::IsDirectory(m_strSpecificPath))
			{
				CFindTextWorker finder;
				finder.SetSearchWhat(strSearchWhat);
				finder.SetSearchOptions(m_nSearchOptions);
				finder.SetFileFilter(m_strFileFilter);
				finder.SetOpenDocumentTexts(OpenDocuments::CollectTexts());
				finder.FindInFile(m_strSpecificPath);
				ResultSearchData = finder.m_ResultSearchData;
				ReportSkippedFiles(finder.m_listSkippedFiles);
			}
			else
			{
				if (!RunFolderSearch(m_strSpecificPath, strSearchWhat, ResultSearchData)) return; // dialog destroyed while searching
			}
		}
		else
		{
			Msg::Show("Search.Path.NotFound", { { L"path", m_strSpecificPath } });
			return;
		}
	}
	ResultSearchData._TimeMeasured = OSUtils::StopBenchmark(startMeasure);
	ResultSearchData._strSearchWhat = strSearchWhat;
	ResultSearchData._bAppendResult = m_bAppendResult;
	ResultSearchData._bShowFileNameOnly = m_bShowFileNameOnly;
	ResultSearchData._strScope = strSearchScope;
	// send data to log window
	pFrame->AddSearchResultDataToPane(ResultSearchData);
	m_comboSearchWhat.SetFocusEx();
}

// Searches a folder on a worker thread while a progress window (CSearchProgressDlg) shows how far it is; its Stop
// button ends the search early (the results found so far are kept).
// Returns false when the dialog was destroyed meanwhile (the caller must return without touching members).
bool CFindDlg::RunFolderSearch(const CString& strFolder, const CString& strSearchWhat, TEXT_RESULT_SEARCH_REPLACE_DATA& ResultSearchData)
{
	const std::shared_ptr<bool> pAlive = m_pAliveToken;
	std::unique_ptr<CFindTextWorker> pFinder = std::make_unique<CFindTextWorker>();
	pFinder->SetTargetSearchFolder(strFolder);
	pFinder->SetSearchWhat(strSearchWhat);
	pFinder->SetSearchOptions(m_nSearchOptions);
	pFinder->SetIncludeSubFolder(!m_bExcludeSubFolder);
	pFinder->SetFileFilter(m_strFileFilter);
	pFinder->SetOpenDocumentTexts(OpenDocuments::CollectTexts());
	CWinThread* pThread = ::AfxBeginThread(FindBackgroundThreadProc, (LPVOID)pFinder.get(), THREAD_PRIORITY_NORMAL, 0, CREATE_SUSPENDED, NULL);
	if (pThread)
	{
		pThread->m_bAutoDelete = FALSE; // keeps the thread handle valid until the wait is over
		m_hThreadFindBackground = pThread->m_hThread;
		m_pActiveFinder = pFinder.get();
		{
			CFindTextWorker* pWorker = pFinder.get();
			CSearchProgressDlg progress(Loc::T("search.search_all", L"Search All"), SearchProgressHeading(SearchActivity::Find, strSearchWhat, strFolder),
				[pWorker]() { pWorker->RequestCancel(); }, this);
			pThread->ResumeThread();
			SearchFileText::WaitForThread(pThread->m_hThread, [&]()
			{
				progress.Update(pWorker->GetCurrentFindProgress(), pWorker->GetCurrentSearchPath());
			});
		}
		delete pThread;
		if (!*pAlive) return false;
		m_pActiveFinder = nullptr;
		m_hThreadFindBackground = NULL;
	}
	ResultSearchData = pFinder->m_ResultSearchData;
	if (pFinder->IsCancelled())
	{
		Log::Write(Log::Level::Info, Log::Component::Search, _T("Stopped by the user; the results are incomplete."));
	}
	ReportSkippedFiles(pFinder->m_listSkippedFiles);
	return true;
}

void CFindDlg::ReportSkippedFiles(const std::vector<SKIPPED_SEARCH_FILE>& skipped)
{
	if (skipped.empty()) return;
	CString strLog;
	for (auto const& file : skipped)
	{
		strLog += file._strPath + _T(" - ") + file._strReason + EDITOR_NEW_LINE_LF;
	}
	Log::Write(Log::Level::Info, Log::Component::Search, AfxCStringFormat(skipped.size() == 1 ? _T("%d file was not searched:") : _T("%d files were not searched:"), static_cast<int>(skipped.size())));
	Log::Write(Log::Level::Info, Log::Component::Search, strLog);
}

void CFindDlg::OnClickCheckBoxRegex()
{
	UpdateData(TRUE);
	if (m_bMatchregex)
	{
		GetDlgItem(ID_EDITOR_SEARCH_REGEX_COMBO)->EnableWindow(TRUE);
		if (GetSearchWhat().IsEmpty())
		{
			OnCbnSelchangeRegexPattern();
		}
	}
	else
	{
		GetDlgItem(ID_EDITOR_SEARCH_REGEX_COMBO)->EnableWindow(FALSE);
	}
}

void CFindDlg::OnCbnSelchangeSearchScope()
{
	int iSel = m_comboSearchScope.GetCurSel();
	if (iSel == 3)
	{
		GetDlgItem(ID_EDITOR_SEARCH_PATH_SPECIFIC_EDIT)->EnableWindow(TRUE);
		GetDlgItem(ID_EDITOR_SEARCH_PATH_SPECIFIC_EDIT)->SetFocus();
	}
	else
	{
		GetDlgItem(ID_EDITOR_SEARCH_PATH_SPECIFIC_EDIT)->EnableWindow(FALSE);
	}

	if (iSel != 0)
	{
		GetDlgItem(ID_EDITOR_SEARCH_FILE_FILTER_EDIT)->EnableWindow(TRUE);
	}
	else
	{
		GetDlgItem(ID_EDITOR_SEARCH_FILE_FILTER_EDIT)->EnableWindow(FALSE);
	}
}

void CFindDlg::OnCbnSelchangeRegexPattern()
{
	ComboboxRegexHelper::SetSearchFields(m_comboSearchWhat, m_combRegexPattern);
	OnSearchEditChange();
}

void CFindDlg::SaveSearchString(const CString& strSearch)
{
	if (strSearch.IsEmpty()) return;
	for (int i = 0; i < m_strSearchWhats.GetSize(); i++)
	{
		if (m_strSearchWhats.GetAt(i) == strSearch) return;
	}
	m_strSearchWhats.Add(strSearch);
	m_comboSearchWhat.InsertString(0, strSearch);
}

void CFindDlg::InitComboSearchScope()
{
	m_comboSearchScope.ResetContent();
	m_comboSearchScope.AddString(Loc::T("search.current_file", L"Current File"));
	m_comboSearchScope.AddString(Loc::T("search.all_opened_files", L"All Opened Files"));
	m_comboSearchScope.AddString(Loc::T("search.container_folder", L"Container Folder"));
	m_comboSearchScope.AddString(Loc::T("search.specific_path", L"Specific Path"));
	//m_comboSearchScope.AddString(_T("Current Project"));
	m_comboSearchScope.SetCurSel(0);
}

void CFindDlg::InitComboRegexPattern()
{
	ComboboxRegexHelper::PopulateRegexFields(m_combRegexPattern);
}

// for scrolling //////////////////////////////////////////////////////////////

void CFindDlg::OnHScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
{
	m_pScrollHelper->OnHScroll(nSBCode, nPos, pScrollBar);
}

void CFindDlg::OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar)
{
	m_pScrollHelper->OnVScroll(nSBCode, nPos, pScrollBar);
}

BOOL CFindDlg::OnMouseWheel(UINT nFlags, short zDelta, CPoint pt)
{
	BOOL wasScrolled = m_pScrollHelper->OnMouseWheel(nFlags, zDelta, pt);

	return wasScrolled;
}

void CFindDlg::OnSize(UINT nType, int cx, int cy)
{
	CDlgBase::OnSize(nType, cx, cy);

	m_pScrollHelper->OnSize(nType, cx, cy);

	// the buttons line up with the options box above them; on a narrow pane they wrap instead of cutting their labels
	if (CWnd* pGroup = GetDlgItem(ID_EDITOR_SEARCH_GROUPBOX))
	{
		CRect group;
		pGroup->GetWindowRect(&group);
		ScreenToClient(&group);
		GuiUtils::FitControlsInGroupBox(this, ID_EDITOR_SEARCH_GROUPBOX);
		GuiUtils::LayoutButtonRows(this, { ID_EDITOR_SEARCH_NEXT, ID_EDITOR_SEARCH_PREVIOUS, ID_EDITOR_SEARCH_ALL }, group.left, group.right);
	}
}

void CFindDlg::OnFilterEditChange()
{
	CString strSearchFilter;
	m_EditFilter.GetWindowText(strSearchFilter);
	if (strSearchFilter.IsEmpty())
	{
		m_EditFilter.SetWindowText(_T("*.*;"));
		m_EditFilter.SetFocusEx();
	}
}

void CFindDlg::SaveDialogState()
{
	CString strJsonFilePath = PathUtils::GetVinaTextAppDataPath() + _T("advancesearch-dialog-state.json");
	JSonWriter jsonWriter(strJsonFilePath, "VinaText Advance Search Text Dialog Saved States");
	int nLimitData = 0;
	CString strSearchCBData;
	for (int i = 0; i < m_comboSearchWhat.GetCount(); ++i)
	{
		if (nLimitData > AppSettingMgr.m_nDialogComboboxLimitSave) break;
		CString strCurText;
		m_comboSearchWhat.GetLBText(i, strCurText);
		strSearchCBData += strCurText + SAPERATOR_JSON_DATA;
		nLimitData++;
	}
	jsonWriter.AddValue("combobox-search-data", AppUtils::CStringToStd(strSearchCBData));
	jsonWriter.SaveFile();
}

void CFindDlg::LoadDialogState()
{
	CString strJsonFilePath = PathUtils::GetVinaTextAppDataPath() + _T("advancesearch-dialog-state.json");
	if (!PathFileExists(strJsonFilePath))
	{
		return;
	}
	JSonReader jsonReader(strJsonFilePath, "VinaText Advance Search Text Dialog Saved States");
	if (!jsonReader.LoadFile()) return;
	CString strSearchCBData;
	jsonReader.ReadCString("combobox-search-data", strSearchCBData);
	m_comboSearchWhat.ResetContent();
	CStringArray arrLine;
	AppUtils::SplitCString(strSearchCBData, SAPERATOR_JSON_DATA, arrLine);
	for (int i = arrLine.GetSize() - 1; i >= 0; --i)
	{
		CString strText = arrLine[i];
		if (strText.IsEmpty()) continue;
		if (m_comboSearchWhat.FindString(0, strText) < 0)
		{
			m_comboSearchWhat.InsertString(0, strText);
		}
	}
}

void CFindDlg::ClearAll()
{
	m_comboSearchWhat.ResetContent();
}

void CFindDlg::UpdateSearchOptions()
{
	UpdateData(TRUE);
	m_nSearchOptions = 0;
	if (m_bMatchwords)
		m_nSearchOptions |= SCFIND_WHOLEWORD;
	if (m_bMatchcase)
		m_nSearchOptions |= SCFIND_MATCHCASE;
	if (m_bMatchregex)
		m_nSearchOptions |= SCFIND_REGEXP;
}

CString CFindDlg::GetSearchWhat()
{
	CString strSearchWhat;
	m_comboSearchWhat.GetWindowText(strSearchWhat);
	return strSearchWhat;
}

unsigned int CFindDlg::GetSearchOption()
{
	UpdateSearchOptions();
	return m_nSearchOptions;
}

void CFindDlg::EnableButtons(BOOL bEnable)
{
	GetDlgItem(ID_EDITOR_SEARCH_NEXT)->EnableWindow(bEnable);
	GetDlgItem(ID_EDITOR_SEARCH_PREVIOUS)->EnableWindow(bEnable);
	GetDlgItem(ID_EDITOR_SEARCH_ALL)->EnableWindow(bEnable);
}

ADVANCED_SEARCH_DATA CFindDlg::GetSycnFindReplaceSettings()
{
	UpdateData(TRUE);
	CString strSearchWhat;
	m_comboSearchWhat.GetWindowText(strSearchWhat);
	ADVANCED_SEARCH_DATA dataSync;
	dataSync._strSearchWhat = strSearchWhat;
	dataSync._strSpecificPath = m_strSpecificPath;
	dataSync._bAppendResult = m_bAppendResult;
	dataSync._bExcludeSubFolder = m_bExcludeSubFolder;
	dataSync._bMacthregex = m_bMatchregex;
	dataSync._bMatchcase = m_bMatchcase;
	dataSync._bMatchwords = m_bMatchwords;
	dataSync._bShowFileNameOnly = m_bShowFileNameOnly;
	dataSync._strFileFilter = m_strFileFilter;
	dataSync._nRegexPattern = m_combRegexPattern.GetCurSel();
	dataSync._nSearchScope = m_comboSearchScope.GetCurSel();
	return dataSync;
}

void CFindDlg::SyncSearchReplaceSettings(const ADVANCED_SEARCH_DATA & settings)
{
	m_comboSearchWhat.SetWindowTextW(settings._strSearchWhat);
	m_comboSearchWhat.SetFocusEx();
	m_comboSearchScope.SetCurSel(settings._nSearchScope);
	m_combRegexPattern.SetCurSel(settings._nRegexPattern);
	OnCbnSelchangeSearchScope();
	SaveSearchString(settings._strSearchWhat);
	m_strSpecificPath = settings._strSpecificPath;
	m_bAppendResult = settings._bAppendResult;
	m_bExcludeSubFolder = settings._bExcludeSubFolder;
	m_bMatchregex = settings._bMacthregex;
	m_bMatchcase = settings._bMatchcase;
	m_bMatchwords = settings._bMatchwords;
	m_bShowFileNameOnly = settings._bShowFileNameOnly;
	m_strFileFilter = settings._strFileFilter;
	if (settings._strSearchWhat.IsEmpty())
	{
		EnableButtons(FALSE);
	}
	else
	{
		EnableButtons(TRUE);
	}
	UpdateData(FALSE);
	OnClickCheckBoxRegex();
}

void CFindDlg::UpdateUIVisual()
{
	GuiUtils::ForceRedrawCWnd(this);
}

void CFindDlg::OnSearchEditChange()
{
	UpdateData(TRUE);
	CString strSearchWhat;
	m_comboSearchWhat.GetWindowText(strSearchWhat);
	if (strSearchWhat.IsEmpty())
	{
		EnableButtons(FALSE);
	}
	else
	{
		if (AppSettingMgr.m_bEnableAutoSearchWhenTyping)
		{
			DoSearchNext(strSearchWhat, TRUE, FALSE);
		}
		EnableButtons(TRUE);
	}
}

void CFindDlg::OnDropFiles(HDROP hDropInfo)
{
	CDlgBase::OnDropFiles(hDropInfo);
	int nCntFiles = DragQueryFile(hDropInfo, -1, 0, 0);
	if (nCntFiles == 1)
	{
		TCHAR szPath[_MAX_PATH];
		szPath[0] = 0;
		::DragQueryFile(hDropInfo, 0, szPath, _MAX_PATH);
		if (PathUtils::IsDirectory(szPath))
		{
			InitSearchReplaceFromExplorer(szPath);
		}
		else
		{
			InitSearchReplaceFromExplorer(PathUtils::GetContainerPath(szPath));
		}
	}
	DragFinish(hDropInfo);
}

void CFindDlg::OnCbnSelchangeSearchEditCombo()
{
	UpdateData(TRUE);
	CString strSearchWhat;
	int index = m_comboSearchWhat.GetCurSel();
	if (index != CB_ERR)
	{
		m_comboSearchWhat.GetLBText(index, strSearchWhat);
	}
	if (strSearchWhat.IsEmpty())
	{
		EnableButtons(FALSE);
	}
	else
	{
		CEditorView* pView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
		if (AppSettingMgr.m_bEnableAutoSearchWhenTyping)
		{
			DoSearchNext(strSearchWhat, TRUE, FALSE);
		}
		EnableButtons(TRUE);
	}
}