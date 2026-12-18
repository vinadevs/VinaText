/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The left panel: the details of the prompt, its sections and its context, in the order of the output. It shows rows and
// reports what the user does with them; it does not know the document.

#include "PromptControls.h"

class CPromptSectionPanel : public CWnd
{
public:
	enum class Kind { Details, Section, ContextPage, Context };
	struct Row
	{
		Kind kind = Kind::Details;
		std::string id;                  // of the section or context item
		CString text, note;
		bool checked = true;
		int state = 0;                   // 0 fine, 1 a warning, 2 an error
	};
	std::function<void()> onSelect, onContextMenu;
	std::function<void(int row, bool on)> onCheck;
	std::function<void(int row, int to)> onMove;                 // to: the row it has afterwards
	std::function<void(int row, const CString& text)> onRename;
	std::function<void(UINT nID)> onCommand;                     // keys and buttons
	std::function<bool(UINT nID)> isEnabled;
	CPoint m_ptMenu;

	BOOL Create(CWnd* pParent, UINT nID);
	void SetRows(std::vector<Row>&& rows, int nSelect);          // no notification
	const std::vector<Row>& Rows() const { return m_rows; }
	int Selected() const;
	void BeginRename();
	void FocusList() { m_list.SetFocus(); }
	bool HasFocus() const;
	bool IsRenaming() const { return m_list.GetEditControl() != nullptr; }
	void ApplyTheme();
	static bool CanMove(const Row& r) { return r.kind == Kind::Section || r.kind == Kind::Context; }
	CListCtrl m_list;
protected:
	std::vector<Row> m_rows;
	CPromptBar m_bar;
	CImageList m_checks;
	CFont m_font, m_fontBold;
	bool m_bUpdating = false;
	int m_nDrag = -1, m_nDrop = -1;      // m_nDrop: before this row
	void UpdateChecks();
	int DropTarget(CPoint pt) const;
	void EndDrag(bool bDrop);
	afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnPaint() { CPaintDC dc(this); }
	afx_msg void OnItemChanged(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnBeginLabelEdit(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnEndLabelEdit(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnBeginDrag(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnCustomDraw(NMHDR* pNMHDR, LRESULT* pResult);
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnCaptureChanged(CWnd* pWnd);
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint pt);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	DECLARE_MESSAGE_MAP()
};
