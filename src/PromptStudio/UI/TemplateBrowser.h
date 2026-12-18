/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The template library: find a template by category, words or tag, see what it asks for, start a prompt with it, and
// manage the user's own templates.

#include "../../DialogBase.h"
#include "../Storage/TemplateRepository.h"

class CTemplateBrowser : public CDlgBase
{
public:
	explicit CTemplateBrowser(CWnd* pParent);
	std::string m_strChosen;                          // after IDOK
	virtual BOOL PreTranslateMessage(MSG* pMsg);
protected:
	CListCtrl m_groups, m_list;
	CEdit m_search, m_preview;
	CComboBox m_tag;
	CStatic m_status;
	CFont m_font;
	std::vector<Prompt::LibraryFilter> m_filters;     // of the rows of m_groups
	std::vector<Prompt::EntryPtr> m_found;
	std::string m_selected;
	bool m_bUpdating = false, m_bPosted = false;

	virtual BOOL OnInitDialog();
	virtual void DoDataExchange(CDataExchange* pDX);
	virtual void OnOK();
	void FillGroups();                                // with counts; keeps the selected one
	void FillTags();
	void FillList();
	void ShowPreview();
	const Prompt::Template* Selected() const;
	bool IsCustom() const;
	void Design(bool bNew);
	afx_msg void OnGroupChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnListChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnListDblClk(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnSearch() { if (!m_bUpdating) FillList(); }
	afx_msg void OnBlank() { EndDialog(ID_PROMPT_NEW); }
	afx_msg void OnFavorite();
	afx_msg void OnImport();
	afx_msg void OnExport();
	afx_msg void OnNew();
	afx_msg void OnEdit() { Design(false); }
	afx_msg void OnCopy() { Design(true); }
	afx_msg void OnDelete();
	afx_msg LRESULT OnShowPreview(WPARAM, LPARAM) { m_bPosted = false; ShowPreview(); return 0; }
	afx_msg LRESULT OnTestQuery(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};
