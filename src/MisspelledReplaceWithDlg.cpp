/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "resource.h"
#include "MisspelledReplaceWithDlg.h"

IMPLEMENT_DYNAMIC(MisspelledReplaceWithDlg, CDlgBase)

MisspelledReplaceWithDlg::MisspelledReplaceWithDlg(CWnd* pParent /*=NULL*/)
	: CDlgBase(IDD_DIALOG_MISSPELLED_REPLACE, pParent)
{
}

MisspelledReplaceWithDlg::~MisspelledReplaceWithDlg()
{
}

void MisspelledReplaceWithDlg::SetSuggestionList(const std::vector<CString>& suggestionList)
{
	m_suggestionList = suggestionList;
}

void MisspelledReplaceWithDlg::SetTargetWord(const CString& strTargetWord)
{
	m_strTargetWord = strTargetWord;
}

void MisspelledReplaceWithDlg::DoDataExchange(CDataExchange* pDX)
{
	CDlgBase::DoDataExchange(pDX);
	DDX_Control(pDX, IDC_LIST_MISSPELLED_REPLACE, m_ListSuggestion);
	DDX_Control(pDX, IDC_EDIT_MISSPELLED_WITH, m_EditUndoRedo);
}

BEGIN_MESSAGE_MAP(MisspelledReplaceWithDlg, CDlgBase)
	ON_LBN_SELCHANGE(IDC_LIST_MISSPELLED_REPLACE, &MisspelledReplaceWithDlg::OnSelChangeList)
	ON_LBN_DBLCLK(IDC_LIST_MISSPELLED_REPLACE, &MisspelledReplaceWithDlg::OnDblClkList)
	ON_EN_CHANGE(IDC_EDIT_MISSPELLED_WITH, &MisspelledReplaceWithDlg::OnChangeReplacement)
END_MESSAGE_MAP()

BOOL MisspelledReplaceWithDlg::OnInitDialog()
{
	m_strDlgCaption = Loc::T("app.replace_misspelled_word", L"Replace Misspelled Word");
	CDlgBase::OnInitDialog();
	SetDlgItemText(IDC_EDIT_MISSPELLED_REPLACE, m_strTargetWord);
	// the best suggestion first (the order of the spell checker)
	for (const auto& word : m_suggestionList) m_ListSuggestion.AddString(word);
	if (m_suggestionList.empty())
	{
		m_ListSuggestion.AddString(Loc::T("app.no_spelling_suggestions", L"(No spelling suggestions)"));
		m_ListSuggestion.EnableWindow(FALSE);
		SetDlgItemText(IDC_EDIT_MISSPELLED_WITH, m_strTargetWord);
	}
	else
	{
		m_ListSuggestion.SetCurSel(0);
		SetDlgItemText(IDC_EDIT_MISSPELLED_WITH, m_suggestionList[0]);
	}
	OnChangeReplacement();
	CEdit* pEdit = static_cast<CEdit*>(GetDlgItem(IDC_EDIT_MISSPELLED_WITH));
	pEdit->SetFocus();
	pEdit->SetSel(0, -1);
	return FALSE; // the focus is set
}

void MisspelledReplaceWithDlg::OnSelChangeList()
{
	const int i = m_ListSuggestion.GetCurSel();
	if (i >= 0 && i < static_cast<int>(m_suggestionList.size())) SetDlgItemText(IDC_EDIT_MISSPELLED_WITH, m_suggestionList[i]);
}

void MisspelledReplaceWithDlg::OnDblClkList()
{
	OnSelChangeList();
	OnOK();
}

void MisspelledReplaceWithDlg::OnChangeReplacement()
{
	CString s;
	GetDlgItemText(IDC_EDIT_MISSPELLED_WITH, s);
	GetDlgItem(IDOK)->EnableWindow(!s.Trim().IsEmpty() && s != m_strTargetWord);
}

void MisspelledReplaceWithDlg::OnOK()
{
	GetDlgItemText(IDC_EDIT_MISSPELLED_WITH, m_strReplacement);
	m_strReplacement.Trim();
	if (m_strReplacement.IsEmpty()) return;
	CDlgBase::OnOK();
}
