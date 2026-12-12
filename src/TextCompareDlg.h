/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "Resource.h"
#include "DialogBase.h"
#include "TextCompare.h"

// Compare Files: the original and the modified text (a file, or an open document with its unsaved changes),
// the comparison options, Swap. Nothing is compared until Compare; nothing is ever written.
class CCompareFilesDlg : public CDlgBase
{
public:
	explicit CCompareFilesDlg(CWnd* pParent = nullptr);
	enum { IDD = IDD_COMPARE_FILES };

	TextCompare::Source m_original, m_modified;   // in: preselected (optional); out: the choice
	TextDiff::Options m_options;

protected:
	virtual BOOL OnInitDialog();
	virtual void OnOK();
	afx_msg void OnBrowseOriginal();
	afx_msg void OnBrowseModified();
	afx_msg void OnSwap();
	afx_msg void OnEditChange();

	void FillCombo(CComboBox& combo, const TextCompare::Source& preset);
	bool ReadSide(CComboBox& combo, TextCompare::Source& out, LPCTSTR side);
	void Browse(CComboBox& combo);
	void ShowError(const CString& s);

	CComboBox m_comboOriginal, m_comboModified;
	CStatic m_error;
	std::vector<CEditorDoc*> m_docs;
	std::vector<CString> m_docLabels;
	DECLARE_MESSAGE_MAP()
};
