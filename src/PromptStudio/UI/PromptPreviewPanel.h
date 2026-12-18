/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The right panel: the finished prompt in one of its three forms (read-only, with syntax colors), its size, and the
// list of problems.

#include "PromptControls.h"
#include "../../Editor.h"
#include "../Core/PromptValidator.h"
#include "../Core/TokenEstimator.h"

class CPromptPreviewPanel : public CWnd
{
public:
	std::function<void(UINT nID, CPoint below)> onCommand;
	std::function<bool(UINT nID)> isEnabled, isChecked;
	std::function<void(size_t issue)> onIssue;                   // an entry of the list was chosen

	BOOL Create(CWnd* pParent, UINT nID);
	void Show(const std::string& output, Prompt::Format format, const Prompt::TextCounts& counts, const std::vector<Prompt::Issue>& issues);
	void SetBusy(bool bBusy);
	void ApplyTheme();
	void UpdateBar() { if (m_bar.GetSafeHwnd()) m_bar.Invalidate(FALSE); }
	CString CountsText() const { return m_strCounts; }
	bool HasText() const { return m_nBytes > 0; }
	CString SelectedText();
	CEditorCtrl m_editor;
	CListCtrl m_list;
protected:
	CPromptBar m_bar, m_status;
	CFont m_font;
	std::vector<Prompt::Issue> m_issues;
	CString m_strCounts;
	Prompt::Format m_format = Prompt::Format::Markdown;
	bool m_bStyled = false, m_bLarge = false, m_bBusy = false;
	size_t m_nBytes = 0;
	void SetupEditor();
	void Relayout();
	void UpdateStatus();
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnPaint();
	afx_msg void OnItemActivate(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnCustomDraw(NMHDR* pNMHDR, LRESULT* pResult);
	DECLARE_MESSAGE_MAP()
};
