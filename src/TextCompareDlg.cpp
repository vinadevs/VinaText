/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "Resource.h"
#include "TextCompareDlg.h"
#include "EditorDoc.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

namespace
{
	struct OptionBox { UINT id; bool TextDiff::Options::* member; };
	const OptionBox kOptions[] =
	{
		{ IDC_COMPARE_IGNORE_LEADING, &TextDiff::Options::ignoreLeadingWhitespace },
		{ IDC_COMPARE_IGNORE_TRAILING, &TextDiff::Options::ignoreTrailingWhitespace },
		{ IDC_COMPARE_IGNORE_WS_CHANGES, &TextDiff::Options::ignoreWhitespaceChanges },
		{ IDC_COMPARE_IGNORE_ALL_WS, &TextDiff::Options::ignoreAllWhitespace },
		{ IDC_COMPARE_IGNORE_BLANK, &TextDiff::Options::ignoreBlankLines },
		{ IDC_COMPARE_IGNORE_CASE, &TextDiff::Options::ignoreCase },
		{ IDC_COMPARE_IGNORE_EOL, &TextDiff::Options::ignoreLineEndings },
	};
	inline LPCTSTR DocumentPrefix() { return Loc::T("compare.open_document", L"Open document: "); }
}

CCompareFilesDlg::CCompareFilesDlg(CWnd* pParent) : CDlgBase(IDD, pParent) {}

BEGIN_MESSAGE_MAP(CCompareFilesDlg, CDlgBase)
	ON_BN_CLICKED(IDC_COMPARE_ORIGINAL_BROWSE, &CCompareFilesDlg::OnBrowseOriginal)
	ON_BN_CLICKED(IDC_COMPARE_MODIFIED_BROWSE, &CCompareFilesDlg::OnBrowseModified)
	ON_BN_CLICKED(IDC_COMPARE_SWAP, &CCompareFilesDlg::OnSwap)
	ON_CBN_EDITCHANGE(IDC_COMPARE_ORIGINAL, &CCompareFilesDlg::OnEditChange)
	ON_CBN_EDITCHANGE(IDC_COMPARE_MODIFIED, &CCompareFilesDlg::OnEditChange)
	ON_CBN_SELCHANGE(IDC_COMPARE_ORIGINAL, &CCompareFilesDlg::OnEditChange)
	ON_CBN_SELCHANGE(IDC_COMPARE_MODIFIED, &CCompareFilesDlg::OnEditChange)
END_MESSAGE_MAP()

BOOL CCompareFilesDlg::OnInitDialog()
{
	CDlgBase::OnInitDialog();
	m_comboOriginal.SubclassDlgItem(IDC_COMPARE_ORIGINAL, this);
	m_comboModified.SubclassDlgItem(IDC_COMPARE_MODIFIED, this);
	m_error.SubclassDlgItem(IDC_COMPARE_ERROR, this);
	m_docs = TextCompare::OpenTextDocuments();
	for (CEditorDoc* d : m_docs)
	{
		TextCompare::Source s = TextCompare::FromDocument(d);
		CString label = DocumentPrefix() + s.DisplayName();
		if (!s.strLabel.IsEmpty()) label += _T(" ") + s.strLabel;
		if (!s.strPath.IsEmpty()) label += _T("  \x2014  ") + s.strPath;
		m_docLabels.push_back(label);
	}
	FillCombo(m_comboOriginal, m_original);
	FillCombo(m_comboModified, m_modified);
	for (const OptionBox& o : kOptions) CheckDlgButton(o.id, (m_options.*o.member) ? BST_CHECKED : BST_UNCHECKED);
	EnableResize({ { IDC_COMPARE_ORIGINAL, 0, 0, 100, 0 }, { IDC_COMPARE_MODIFIED, 0, 0, 100, 0 }, { IDC_COMPARE_ORIGINAL_BROWSE, 100, 0, 0, 0 },
		{ IDC_COMPARE_MODIFIED_BROWSE, 100, 0, 0, 0 }, { IDC_COMPARE_SWAP, 100, 0, 0, 0 }, { IDC_COMPARE_OPTIONS_GROUP, 0, 0, 100, 0 },
		{ IDC_COMPARE_HINT, 0, 0, 100, 0 }, { IDC_COMPARE_ERROR, 0, 0, 100, 0 }, { IDOK, 100, 100, 0, 0 }, { IDCANCEL, 100, 100, 0, 0 } }, _T("CompareFiles"));
	ShowError(CString());
	m_comboOriginal.SetFocus();
	return FALSE;
}

void CCompareFilesDlg::FillCombo(CComboBox& combo, const TextCompare::Source& preset)
{
	combo.ResetContent();
	for (size_t i = 0; i < m_docs.size(); ++i)
	{
		const int item = combo.AddString(m_docLabels[i]);
		combo.SetItemData(item, i);
	}
	if (preset.kind == TextCompare::Source::Kind::Document && preset.pDoc)
	{
		for (size_t i = 0; i < m_docs.size(); ++i)
			if (m_docs[i] == preset.pDoc) { for (int k = 0; k < combo.GetCount(); ++k) if (combo.GetItemData(k) == i) combo.SetCurSel(k); }
	}
	else if (!preset.strPath.IsEmpty()) combo.SetWindowText(preset.strPath);
}

bool CCompareFilesDlg::ReadSide(CComboBox& combo, TextCompare::Source& out, LPCTSTR side)
{
	CString text;
	combo.GetWindowText(text);
	text.Trim();
	// an open document chosen from the list
	for (size_t i = 0; i < m_docs.size(); ++i)
	{
		if (text == m_docLabels[i])
		{
			if (!TextCompare::IsAliveEditorDocument(m_docs[i])) { ShowError(Loc::F("compare.the_document_was_closed", L"{1}: the document was closed.", CString(side))); return false; }
			out = TextCompare::FromDocument(m_docs[i]);
			return true;
		}
	}
	text.Trim(_T("\""));
	if (text.IsEmpty()) { ShowError(Loc::F("compare.choose_the_file_or_document", L"Choose the {1} file or document.", side)); return false; }
	TCHAR full[MAX_PATH * 4] = {};
	if (::GetFullPathName(text, _countof(full), full, nullptr)) text = full;
	const CString why = TextCompare::CheckFile(text);
	if (!why.IsEmpty()) { ShowError(CString(side) + _T(": ") + why); return false; }
	out = TextCompare::FromFile(text);
	return true;
}

void CCompareFilesDlg::OnOK()
{
	TextCompare::Source a, b;
	if (!ReadSide(m_comboOriginal, a, Loc::T("common.original", L"Original")) || !ReadSide(m_comboModified, b, Loc::T("compare.modified_side", L"Modified"))) return;
	if (a.Identity() == b.Identity()) { ShowError(Loc::T("compare.the_original_and_the_modified_text_are_the", L"The original and the modified text are the same source: choose two different ones.")); return; }
	m_original = a;
	m_modified = b;
	for (const OptionBox& o : kOptions) m_options.*o.member = IsDlgButtonChecked(o.id) == BST_CHECKED;
	CDlgBase::OnOK();
}

void CCompareFilesDlg::Browse(CComboBox& combo)
{
	CString current;
	combo.GetWindowText(current);
	CFileDialog dlg(TRUE, nullptr, nullptr, OFN_FILEMUSTEXIST | OFN_ENABLESIZING | OFN_HIDEREADONLY, Loc::T("compare.all_files", L"All Files (*.*)|*.*||"), this);
	CString folder;
	if (!current.IsEmpty() && current.Find(DocumentPrefix()) != 0)
	{
		folder = current;
		::PathRemoveFileSpec(folder.GetBuffer());
		folder.ReleaseBuffer();
		dlg.m_ofn.lpstrInitialDir = folder;
	}
	if (dlg.DoModal() != IDOK) return;
	combo.SetCurSel(-1);
	combo.SetWindowText(dlg.GetPathName());
	ShowError(CString());
}

void CCompareFilesDlg::OnBrowseOriginal() { Browse(m_comboOriginal); }
void CCompareFilesDlg::OnBrowseModified() { Browse(m_comboModified); }

void CCompareFilesDlg::OnSwap()
{
	CString a, b;
	m_comboOriginal.GetWindowText(a);
	m_comboModified.GetWindowText(b);
	m_comboOriginal.SetCurSel(-1);
	m_comboModified.SetCurSel(-1);
	m_comboOriginal.SetWindowText(b);
	m_comboModified.SetWindowText(a);
	ShowError(CString());
}

void CCompareFilesDlg::OnEditChange() { ShowError(CString()); }

void CCompareFilesDlg::ShowError(const CString& s)
{
	if (!m_error.GetSafeHwnd()) return;
	m_error.SetWindowText(s);
	m_error.ShowWindow(s.IsEmpty() ? SW_HIDE : SW_SHOW);
}
