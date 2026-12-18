/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "IconManager.h"
#include "resource.h"
#include "QuickSearchDialog.h"
#include "afxdialogex.h"
#include "MainFrm.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "AppUtil.h"
#include "RAIIUtils.h"
#include "AppSettings.h"

// CQuickSearchDialog dialog

IMPLEMENT_DYNAMIC(CQuickSearchDialog, CDialogEx)

CQuickSearchDialog::CQuickSearchDialog(CWnd* pParent /*=NULL*/)
	: CDlgBase(IDD_DIALOG_QUICK_SEARCH_AND_REPLACE, pParent)
{
	m_pImglist = NULL;
	m_pFont = NULL;
	m_pCurrentTabShow = NULL;
	m_pEditorView = NULL;
	m_uiActiveTab = TABACTIVE::FIND_TAB;
}

CQuickSearchDialog::~CQuickSearchDialog()
{
	DELETE_POINTER_CPP(m_pImglist);
	DELETE_POINTER_CPP(m_pFont);
	m_pEditorView = NULL;
	RenderIndicatorWordsAndCount(_T(""), 0);
}

void CQuickSearchDialog::DoDataExchange(CDataExchange* pDX)
{
	CDlgBase::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_TAB_QUICK_SEARCH, m_CTabCtrl);
}

BEGIN_MESSAGE_MAP(CQuickSearchDialog, CDlgBase)
	ON_WM_MOVING()
	ON_WM_SIZE()
	ON_NOTIFY(TCN_SELCHANGE, IDC_TAB_QUICK_SEARCH, &CQuickSearchDialog::OnTcnSelchangeTab)
END_MESSAGE_MAP()

// CQuickSearchDialog message handlers

void CQuickSearchDialog::PostNcDestroy()
{
	/*Close & Delete a modeless Dialogs.
	A proper Way is : Override PostNcDestroy, OnOk() and OnCancel() for the Modeless Dialogs*/
	CDlgBase::PostNcDestroy();
	delete this;
	CMainFrame* pFrame = DYNAMIC_DOWNCAST(CMainFrame, AfxGetMainWnd());
	ASSERT(pFrame);
	if (!pFrame) return;
	pFrame->ReleaseQuickSearchDialog();
}

void CQuickSearchDialog::OnCancel()
{
	SaveDialogState();
	CDlgBase::DestroyWindow();
}

void CQuickSearchDialog::SetParentView(CEditorView* pEditorView)
{
	if (m_pEditorView)
	{
		m_pEditorView->RenderIndicatorWordsAndCount(_T(""), 0, FALSE);
	}
	m_pEditorView = pEditorView;
}

void CQuickSearchDialog::InitSearchReplaceFromEditor(const CString & strSearchWhat, SEARCH_REPLACE_GOTO_DLG_TYPE searchType)
{
	if (m_pCurrentTabShow != NULL)
	{
		m_pCurrentTabShow->ShowWindow(SW_HIDE);
		m_pCurrentTabShow = NULL;
	}

	if (searchType == SEARCH_REPLACE_GOTO_DLG_TYPE::SEARCH)
	{
		if (m_FindDlg.m_hWnd != NULL)
		{
			m_CTabCtrl.SetCurSel(0);
			m_uiActiveTab = TABACTIVE::FIND_TAB;
			m_FindDlg.ShowWindow(SW_SHOW);
			m_FindDlg.UpdateData(FALSE);
			m_FindDlg.SetFocus();
			m_pCurrentTabShow = &m_FindDlg;
			m_FindDlg.InitSearchReplaceFromEditor(strSearchWhat);
			m_FindAndReplaceDlg.InitSearchReplaceFromEditor(strSearchWhat);
			m_FindDlg.SetFocusComboSearchWhat();
		}
	}
	else if (searchType == SEARCH_REPLACE_GOTO_DLG_TYPE::REPLACE)
	{
		if (m_FindAndReplaceDlg.m_hWnd != NULL)
		{
			m_CTabCtrl.SetCurSel(1);
			m_uiActiveTab = TABACTIVE::REPLACE_TAB;
			m_FindAndReplaceDlg.ShowWindow(SW_SHOW);
			m_FindAndReplaceDlg.UpdateData(FALSE);
			m_FindAndReplaceDlg.SetFocus();
			m_pCurrentTabShow = &m_FindAndReplaceDlg;
			m_FindDlg.InitSearchReplaceFromEditor(strSearchWhat);
			m_FindAndReplaceDlg.InitSearchReplaceFromEditor(strSearchWhat);
		}
	}

	UpdateData(FALSE);
}

CString CQuickSearchDialog::GetSearchWhat()
{
	auto tabIndex = m_CTabCtrl.GetCurSel();
	CString strSearchWhat;
	switch (tabIndex)
	{
	case 0:
		strSearchWhat = m_FindDlg.GetSearchWhat();
		break;
	case 1:
		strSearchWhat = m_FindAndReplaceDlg.GetSearchWhat();
		break;
	}
	return strSearchWhat;
}

unsigned int CQuickSearchDialog::GetSearchOption()
{
	auto tabIndex = m_CTabCtrl.GetCurSel();
	unsigned int uiSearchOption;
	switch (tabIndex)
	{
	case 0:
		uiSearchOption = m_FindDlg.GetSearchOption();
		break;
	case 1:
		uiSearchOption = m_FindAndReplaceDlg.GetSearchOption();
		break;
	}
	return uiSearchOption;
}

void CQuickSearchDialog::SaveDialogState()
{
	m_FindDlg.SaveDialogState();
	m_FindAndReplaceDlg.SaveDialogState();
}

BOOL CQuickSearchDialog::OnInitDialog()
{
	// set initial position as active editor
	CEditorDoc* pEditorActiveDoc = dynamic_cast<CEditorDoc*>(AppUtils::GetMDIActiveDocument());
	if (pEditorActiveDoc)
	{
		CEditorCtrl* pEditor = pEditorActiveDoc->GetEditorCtrl();
		if (pEditor)
		{
			CRect rect;
			GetWindowRect(rect);
			int dx = rect.Width();
			int dy = rect.Height();
			pEditor->GetWindowRect(rect);
			int wEditor = rect.Width();
			int hEditor = rect.Height();
			if (pEditor->IsVerticalScrollBarVisible())
			{
				rect.right = rect.right - MARGIN_EDITOR_SCROLLBAR;
			}
			rect.left = rect.right - dx;
			rect.bottom = rect.top + dy;
			MoveWindow(rect);
		}
	}

	CDlgBase::OnInitDialog();

	GetClientRect(&m_SaveRect);

	UINT nMenuf = (MF_BYCOMMAND | MF_GRAYED | MF_DISABLED);
	CMenu* pSysMenu = GetSystemMenu(FALSE);
	if (pSysMenu)
	{
		pSysMenu->EnableMenuItem(SC_CLOSE, nMenuf);
	}

	m_pImglist = new CImageList();
	if (IconMgr.IsClassic())
	{
		m_pImglist->Create(16, 16, ILC_COLOR32 | ILC_MASK, 0, 2);
		m_pImglist->Add(AfxGetApp()->LoadIcon(IDR_SEARCH));
		m_pImglist->Add(AfxGetApp()->LoadIcon(IDR_REPLACE));
	}
	m_CTabCtrl.SetImageList(m_pImglist);
	// themed icons: made for the tab background of the current theme (and again when it changes)
	if (!IconMgr.IsClassic()) m_CTabCtrl.SetThemedIcons({ "search.find", "search.replace" }, 16);

	// the tabs use the dialog font (Segoe UI); the page dialogs fill the area below the tabs
	m_CTabCtrl.SetPadding(CSize(Scale(8), Scale(3)));
	m_CTabCtrl.InsertItem(0, Loc::T("search.search", L"Search"), 0);
	m_CTabCtrl.InsertItem(1, Loc::T("search.replace", L"Replace"), 1);

	const CRect rect = TabPageRect();

	// find dialog
	m_FindDlg.Create(IDD_DLG_QUICK_SEARCH, &m_CTabCtrl);
	m_FindDlg.SetWindowPos(NULL, rect.left, rect.top, rect.Width(), rect.Height(), SWP_SHOWWINDOW | SWP_NOZORDER);
	m_FindDlg.ShowWindow(SW_SHOW);
	m_pCurrentTabShow = &m_FindDlg;

	// replace dialog
	m_FindAndReplaceDlg.Create(IDD_DIALOG_QUICK_REPLACE, &m_CTabCtrl);
	m_FindAndReplaceDlg.SetWindowPos(NULL, rect.left, rect.top, rect.Width(), rect.Height(), SWP_SHOWWINDOW | SWP_NOZORDER);
	m_FindAndReplaceDlg.ShowWindow(SW_HIDE);

	PlaceCloseButton();
	UpdateData(FALSE);
	//attemted an unsupported operation
	return TRUE;  // return TRUE unless you set the focus to a control 
				  // EXCEPTION: OCX Property Pages should return FALSE 
}

void CQuickSearchDialog::OnTcnSelchangeTab(NMHDR * pNMHDR, LRESULT * pResult)
{
	if (m_pCurrentTabShow != NULL)
	{
		m_pCurrentTabShow->ShowWindow(SW_HIDE);
		m_pCurrentTabShow = NULL;
	}

	auto tabIndex = m_CTabCtrl.GetCurSel();

	switch (tabIndex)
	{
	case 0:
		m_uiActiveTab = TABACTIVE::FIND_TAB;
		m_FindDlg.ShowWindow(SW_SHOW);
		m_FindDlg.UpdateData(FALSE);
		m_FindDlg.SetFocus();
		m_pCurrentTabShow = &m_FindDlg;
		m_FindDlg.InitSearchReplaceFromEditor(m_FindAndReplaceDlg.GetSearchWhat());
		m_FindDlg.InitComboSearchOption(m_FindAndReplaceDlg.GetComboSearchOption());
		RenderIndicatorWordsAndCount(m_FindDlg.GetSearchWhat(), m_FindDlg.GetSearchOption());
		break;
	case 1:
		m_uiActiveTab = TABACTIVE::REPLACE_TAB;
		m_FindAndReplaceDlg.ShowWindow(SW_SHOW);
		m_FindAndReplaceDlg.UpdateData(FALSE);
		m_FindAndReplaceDlg.SetFocus();
		m_pCurrentTabShow = &m_FindAndReplaceDlg;
		m_FindAndReplaceDlg.InitSearchReplaceFromEditor(m_FindDlg.GetSearchWhat());
		m_FindAndReplaceDlg.InitComboSearchOption(m_FindDlg.GetComboSearchOption());
		RenderIndicatorWordsAndCount(m_FindAndReplaceDlg.GetSearchWhat(), m_FindAndReplaceDlg.GetSearchOption());
		break;
	}
	*pResult = 0;

	UpdateData(FALSE);
}

void CQuickSearchDialog::OnMoving(UINT nSide, LPRECT lpRect)
{
	CDlgBase::OnMoving(nSide, lpRect);
	// Find Current location of the dialog
	CRect CurRect;
	GetWindowRect(&CurRect);
	// Set current location as the moving location
	lpRect->left = CurRect.left;
	lpRect->top = CurRect.top;
	lpRect->right = CurRect.right;
	lpRect->bottom = CurRect.bottom;
}

static void OffsetChildWindow(CWnd* child, int dx, int dy, int dw, int dh)
{
	if (!child) return;
	if (!child->GetParent()) return;
	if (!IsWindow(child->m_hWnd)) return;
	// Find child window's coordinates relative to top-left of parent
	CRect cRec;
	child->GetWindowRect(&cRec);
	CPoint cPoint(0, 0);
	ScreenToClient(child->GetParent()->GetSafeHwnd(), &cPoint);
	cRec.OffsetRect(cPoint);
	// Prevent negative size
	if ((cRec.Width() + dw) < 0) dw = -cRec.Width();
	if ((cRec.Height() + dh) < 0) dh = -cRec.Height();
	child->SetWindowPos(0, cRec.left + dx, cRec.top + dy, cRec.Width() + dw, cRec.Height() + dh, SWP_NOZORDER);
	child->Invalidate(FALSE);
}

void CQuickSearchDialog::PlaceCloseButton()
{
	// the dialog template gives the X a fixed size: at 150 % scaling it hung below the tab strip
	CWnd* pClose = GetDlgItem(IDCANCEL);
	if (!pClose || !m_CTabCtrl.GetSafeHwnd()) return;
	CRect client;
	GetClientRect(&client);
	const int margin = Scale(2);
	const int size = (std::max)(Scale(12), static_cast<int>(TabPageRect().top) - Scale(1) - margin * 2);
	// wider than tall: themed buttons keep room on both sides of their text
	const int width = size + Scale(12);
	pClose->SetWindowPos(&CWnd::wndTop, client.right - width - margin, margin, width, size, SWP_NOACTIVATE);
}

CRect CQuickSearchDialog::TabPageRect()
{
	// the area of the tab control below its tabs (tab control coordinates: the pages are its children)
	return m_CTabCtrl.PageRect();
}

void CQuickSearchDialog::OnSize(UINT nType, int cx, int cy)
{
	CDlgBase::OnSize(nType, cx, cy);
	if (!cx || !cy) return;
	int dx = cx - m_SaveRect.right;
	int dy = cy - m_SaveRect.bottom;
	CLockCtrlRedraw locker(this);
	OffsetChildWindow(GetDlgItem(IDC_TAB_QUICK_SEARCH), 0, cy, dx, dy);
	if (m_CTabCtrl.m_hWnd != NULL)
	{
		m_CTabCtrl.MoveWindow(0, 0, cx, cy);
	}
	const CRect page = TabPageRect();
	PlaceCloseButton();
	if (m_FindDlg.m_hWnd != NULL)
	{
		m_FindDlg.MoveWindow(page);
	}
	if (m_FindAndReplaceDlg.m_hWnd != NULL)
	{
		m_FindAndReplaceDlg.MoveWindow(page);
	}
	GetClientRect(&m_SaveRect);
}

void CQuickSearchDialog::RenderIndicatorWordsAndCount(const CString& strSearchWhat, int nSearchOption)
{
	CEditorView* pView = dynamic_cast<CEditorView*>(AppUtils::GetMDIActiveView());
	if (pView)
	{
		pView->RenderIndicatorWordsAndCount(strSearchWhat, nSearchOption);
	}
}