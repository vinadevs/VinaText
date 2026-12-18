/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// Small controls of Prompt Studio: a bar of buttons, and an editable grid (lists and tables).

#include "../../DialogTheme.h"
#include "../Core/PromptField.h"
#include <functional>
#include <vector>

namespace PromptUI
{
	CString W(const std::string& utf8);
	std::string N(const CString& s);
	CString Thousands(size_t n);
	float DpiScale(CWnd* pWnd);
	// the keys of an edit box go to the edit box, not to the commands of the main window (Ctrl+C, Ctrl+V, Delete, ...)
	bool DispatchEditKey(MSG* pMsg);
}

class CPromptBar : public CWnd
{
public:
	struct Item
	{
		UINT nID = 0;                 // 0: a separator, or a text
		const char* szIcon = nullptr;
		CString text, tip;
		CRect rect;
	};
	std::function<void(UINT nID, CPoint below)> onCommand;   // below: where a menu of the button opens (screen)
	std::function<bool(UINT nID)> isEnabled, isChecked;
	bool m_bTopLine = false;

	BOOL Create(CWnd* pParent, UINT nID);
	void Set(std::vector<Item>&& items);
	void SetRight(const CString& s);
	const std::vector<Item>& Items() const { return m_items; }
protected:
	std::vector<Item> m_items;
	CString m_strRight;
	CFont m_font;
	CToolTipCtrl m_tips;
	int m_nTips = 0, m_nHot = -1;
	void Relayout();
	int HitTest(CPoint pt) const;
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnMouseMove(UINT nFlags, CPoint pt);
	afx_msg void OnMouseLeave();
	afx_msg void OnLButtonUp(UINT nFlags, CPoint pt);
	afx_msg void OnSize(UINT nType, int cx, int cy);
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	afx_msg LRESULT OnLanguageChanged(WPARAM wParam, LPARAM lParam);
	DECLARE_MESSAGE_MAP()
};

// Rows of text cells. One column: a list. The row after the last one is empty: writing in it adds a row.
// Keys: arrows; Enter, F2 or typing edits; Tab goes to the next cell; Alt+Up / Alt+Down move the row; Ctrl+Delete
// deletes it; Ctrl+C copies the row, Ctrl+V pastes rows (cells separated by tabs).
class CPromptGrid : public CWnd
{
public:
	using Rows = std::vector<std::vector<CString>>;
	std::function<void(bool typing)> onChange;
	std::function<void()> onHeight;                          // the wanted height is another one
	BOOL Create(CWnd* pParent, UINT nID, const std::vector<CString>& columns, bool bList);
	void SetRows(const Rows& rows);                          // no notification
	const Rows& GetRows() const { return m_rows; }
	int WantedHeight() const;
	void SetPalette(const DialogPalette* pPalette, CFont* pFont);
	bool IsEditing() const { return m_edit.GetSafeHwnd() && m_edit.IsWindowVisible(); }
	void DeleteRow();
	void MoveRow(int nBy);
	void InsertRow();
	int CurrentRow() const { return m_nRow; }
protected:
	std::vector<CString> m_columns;
	bool m_bList = true, m_bUpdating = false;
	Rows m_rows;
	int m_nRow = 0, m_nCol = 0, m_nTop = 0, m_nLeft = 0;     // m_nLeft: first column shown
	const DialogPalette* m_pPalette = nullptr;
	CFont* m_pFont = nullptr;
	CEdit m_edit;
	CBrush m_brush;
	int Px(int n) const;
	int RowHeight() const { return Px(26); }
	int HeaderHeight() const { return m_bList ? 0 : Px(24); }
	int ColumnWidth() const;
	int VisibleRows() const;
	CRect CellRect(int nRow, int nCol) const;
	void Go(int nRow, int nCol);
	void UpdateScroll();
	void BeginEdit(LPCTSTR szText = nullptr);
	void EndEdit();
	void Changed(bool typing, int nOldHeight);
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg void OnSize(UINT nType, int cx, int cy);
	afx_msg void OnLButtonDown(UINT nFlags, CPoint pt);
	afx_msg void OnLButtonDblClk(UINT nFlags, CPoint pt);
	afx_msg void OnContextMenu(CWnd* pWnd, CPoint pt);
	afx_msg void OnVScroll(UINT nSBCode, UINT nPos, CScrollBar* pScrollBar);
	afx_msg void OnKeyDown(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg void OnChar(UINT nChar, UINT nRepCnt, UINT nFlags);
	afx_msg void OnSetFocus(CWnd* pOld);
	afx_msg void OnKillFocus(CWnd* pNew);
	afx_msg UINT OnGetDlgCode() { return DLGC_WANTARROWS | DLGC_WANTCHARS; }
	afx_msg HBRUSH OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor);
	afx_msg void OnEditChange();
	afx_msg void OnEditKillFocus();
	virtual BOOL PreTranslateMessage(MSG* pMsg);
	DECLARE_MESSAGE_MAP()
};
