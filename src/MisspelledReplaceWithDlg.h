/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "afxwin.h"
#include "DialogBase.h"

// Replace Misspelled Word: pick a suggestion or type the replacement. The caller makes the replacement.
class MisspelledReplaceWithDlg : public CDlgBase
{
	DECLARE_DYNAMIC(MisspelledReplaceWithDlg)

public:
	MisspelledReplaceWithDlg(CWnd* pParent = NULL);
	virtual ~MisspelledReplaceWithDlg();
	void SetSuggestionList(const std::vector<CString>& suggestionList);
	void SetTargetWord(const CString& strTargetWord);
	const CString& GetReplacement() const { return m_strReplacement; }

#ifdef AFX_DESIGN_TIME
	enum { IDD = IDD_DIALOG_MISSPELLED_REPLACE };
#endif

protected:
	virtual void DoDataExchange(CDataExchange* pDX);
	virtual BOOL OnInitDialog();
	virtual void OnOK();
	afx_msg void OnSelChangeList();
	afx_msg void OnDblClkList();
	afx_msg void OnChangeReplacement();
	DECLARE_MESSAGE_MAP()

	CListBox m_ListSuggestion;
	std::vector<CString> m_suggestionList;
	CString m_strTargetWord;
	CString m_strReplacement;
};
