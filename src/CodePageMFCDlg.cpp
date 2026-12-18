/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Log.h"
#include "Resource.h"
#include "CodePageMFCDlg.h"
#include "AppUtil.h"
#include "VinaTextApp.h"
#include "EditorView.h"
#include "MainFrm.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

/////////////////////////////////////////////////////////////////////////////
// CCodePageMFCDlg dialog

CCodePageMFCDlg::CCodePageMFCDlg(CWnd* pParent /*=NULL*/)
	: CDlgBase(CCodePageMFCDlg::IDD, pParent)
{
}

void CCodePageMFCDlg::DoDataExchange(CDataExchange* pDX)
{
	CDlgBase::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_INSTALLED, m_wndInstalled);
}

BEGIN_MESSAGE_MAP(CCodePageMFCDlg, CDlgBase)

	ON_BN_CLICKED(IDOK, &CCodePageMFCDlg::OnBnClickedOk)
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// CCodePageMFCDlg message handlers

BOOL CCodePageMFCDlg::OnInitDialog()
{

	CDlgBase::OnInitDialog();

	// Initialise list controls
	CCodePage objCodePages;
	InitListControl(m_wndInstalled, objCodePages.GetInstalled());
	EnableResize({ { IDC_INSTALLED, 0, 0, 100, 100 }, { IDOK, 100, 100, 0, 0 }, { IDCANCEL, 100, 100, 0, 0 } }, _T("CodePage"));
	SetFillColumn(IDC_INSTALLED, 1);
	
	if (m_bReopen)
	{
		SetWindowText(Loc::T("editor.reopen_with_encoding", L"Reopen with Encoding"));
		GetDlgItem(IDOK)->SetWindowTextW(Loc::T("editor.reopen", L"Reopen"));
	}
	else
	{
		SetWindowText(Loc::T("editor.convert_to_encoding", L"Convert to Encoding"));
		GetDlgItem(IDOK)->SetWindowTextW(Loc::T("editor.convert", L"Convert"));
	}
	return TRUE;  // return TRUE  unless you set the focus to a control
}

void CCodePageMFCDlg::InitListControl(CListCtrl& listControl, const CCodePage::CCodePageObject& cpObject)
{
	// Full row select looks best
	listControl.SetExtendedStyle(listControl.GetExtendedStyle() | LVS_EX_FULLROWSELECT);
	// Get the control width
	CRect rect;
	listControl.GetClientRect(&rect);
	// Add columns
	listControl.InsertColumn(0, Loc::T("editor.code_page", L"Code Page"), LVCFMT_LEFT, Scale(120));
	listControl.InsertColumn(1, Loc::T("common.name", L"Name"), LVCFMT_LEFT, Scale(290));
	// Add each code page
	for (int  i = 0; i < cpObject.GetCount(); i++)
	{
		// ID
		CString strCodePageID;
		strCodePageID.Format(_T("%u"), cpObject[i]);
		int nIndex = listControl.InsertItem(i, strCodePageID);
		// Name
		CString strCodePageName = cpObject.GetName(i);
		if (cpObject[i] == 1147)
		{
			strCodePageName = Loc::F("editor.iibm_ebcdic_france_20297_euro_symbol_ibm", L"{1}  (IIBM EBCDIC France (20297 + Euro symbol); IBM EBCDIC (France-Euro))", strCodePageID);
		}
		else if (cpObject[i] == 20297)
		{
			strCodePageName = strCodePageID + _T("  (IBM EBCDIC France)");
		}
		else if (strCodePageName.IsEmpty())
		{
			strCodePageName = Loc::F("editor.unknown_code_page", L"{1}  (Unknown Code Page)", strCodePageID);
		}
		listControl.SetItemText(nIndex, 1, strCodePageName);
		// Store the code page ID as the item data ready for sorting the list
		listControl.SetItemData(nIndex, cpObject[i]);
	}
	listControl.SortItems(CompareFunc, 0);
}

int CALLBACK CCodePageMFCDlg::CompareFunc(LPARAM lParam1, LPARAM lParam2, LPARAM /*lParamSort*/)
{
	// Sort in ascending order of code page ID
	return lParam1 > lParam2;
}

void CCodePageMFCDlg::OnBnClickedOk()
{
	CDlgBase::OnOK();
	int selectedRow = m_wndInstalled.GetSelectionMark();
	if (selectedRow != -1)
	{
		// Get sub item of selectedRow at the first column
		CString strCodePageID = m_wndInstalled.GetItemText(selectedRow, 0);
		CString strCodePageName = m_wndInstalled.GetItemText(selectedRow, 1);
		int nCodePageID = AppUtils::CStringToInt(strCodePageID);
		if (nCodePageID == 0)
		{
			nCodePageID = TF_ANSI;
		}
		m_nSelectedCodePage = nCodePageID;
		if (m_bSelectOnly) return;
		// prepare new setting...
		CEditorDoc* pEditorActiveDoc = dynamic_cast<CEditorDoc*>(AppUtils::GetMDIActiveDocument());
		if (pEditorActiveDoc)
		{		
			if (m_bReopen)
			{
				CEditorView* pEditorView = pEditorActiveDoc->GetEditorView();
				if (pEditorView)
				{
					pEditorView->SetEncodingFromUser(nCodePageID);
				}
			}
			else
			{
				CEditorCtrl* pEditorCtrl = pEditorActiveDoc->GetEditorCtrl();
				if (pEditorCtrl)
				{
					pEditorCtrl->SetSaveEncoding(nCodePageID);
				}
			}
			Log::Write(Log::Level::Info, Log::Component::Encoding, AfxCStringFormat(_T("Changed the code page to %s."), (LPCTSTR)strCodePageName));
		}
	}
}
