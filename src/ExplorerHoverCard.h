/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once
#include <vector>

// The card shown when the mouse rests on an item of the File Explorer tree: the icon, the name and the type of the
// item, then its details (location, size, dates, attributes; what a folder contains; the space of a drive).
// It never takes the focus or the mouse: the tree under it keeps receiving the mouse moves.
// The colors are the tooltip colors of the theme; the sizes are scaled for the display.
class CExplorerHoverCard : public CWnd
{
public:
	CExplorerHoverCard() = default;
	virtual ~CExplorerHoverCard();

	// shows the details of strPath next to rcItem (the item in the tree, screen coordinates)
	void ShowFor(CWnd* pTree, const CString& strPath, const CRect& rcItem);
	void Hide();
	bool IsShown() const { return m_hWnd && ::IsWindowVisible(m_hWnd); }

protected:
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC*) { return TRUE; }
	afx_msg LRESULT OnNcHitTest(CPoint) { return HTTRANSPARENT; }
	afx_msg int OnMouseActivate(CWnd*, UINT, UINT) { return MA_NOACTIVATE; }
	DECLARE_MESSAGE_MAP()

private:
	struct Row { CString label, value; bool path; };   // path: shortened in the middle when too long

	void Collect(const CString& strPath);
	void CollectDrive(const CString& strRoot);
	void Layout(CDC& dc);
	void ReleaseIcon();
	int S(int n) const { return ::MulDiv(n, m_dpi, 96); }

	CString m_title, m_subtitle;
	std::vector<Row> m_rows;
	double m_usage = -1;     // a drive: the used part, 0..1 (-1: no bar)
	HICON m_hIcon = nullptr; // a copy: the icon cache may drop its own while the card is shown
	CFont m_font, m_bold;
	int m_dpi = 96;
	// the layout (client coordinates)
	CSize m_size;
	int m_labelWidth = 0, m_headerHeight = 0, m_lineHeight = 0, m_titleHeight = 0;
};
