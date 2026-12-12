/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

#include "DialogBase.h"

// Searchable language mode selector (status bar language pane / Text > Change Language Mode)
class CLanguageModeDlg : public CDlgBase
{
public:
	enum class Action { None, SelectLanguage, AutoDetect, ConfigureAssociation, OpenConfiguration };

	CLanguageModeDlg(const CString& strCurrentLanguageId, const CString& strFileName, CWnd* pParent = nullptr);

	Action m_Action = Action::None;
	CString m_strSelectedId; // for SelectLanguage

protected:
	virtual BOOL OnInitDialog();
	virtual void OnOK();
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnGetMinMaxInfo(MINMAXINFO* lpMMI);
	afx_msg void OnSearchChanged();
	afx_msg void OnListDoubleClick();
	afx_msg void OnConfigureAssociation();
	afx_msg void OnOpenConfiguration();
	DECLARE_MESSAGE_MAP()

	void FillList();
	void Layout();

	struct Entry { CString label; CString id; }; // id "" = header, "*auto*" = auto detect
	std::vector<Entry> m_Entries;
	CString m_strCurrentId;
	CString m_strFileName;
	CEdit m_Search;
	CListBox m_List;
	CButton m_BtnAssociate, m_BtnConfigure, m_BtnOK, m_BtnCancel;
	CStatic m_Hint;
	CFont m_Font;
};
