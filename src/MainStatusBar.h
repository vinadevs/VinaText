/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

// The status bar of the main window. Its panes size themselves to their text (the caret pane takes the room left),
// an empty pane takes no room, and the panes the active view lets the user act on show a hand cursor and a tooltip;
// a click is handed to the main frame (CMainFrame::OnStatusBarPaneClick).
class CMainStatusBar : public CMFCStatusBar
{
public:
	BOOL CreateBar(CFrameWnd* pFrame, CFont* pFont);
	// the pane of an indicator in screen coordinates (empty if it is not shown)
	CRect PaneScreenRect(UINT nID) const;
	// the panes are fitted again with the next update (another view became active, font changed)
	void ResetWidths();

protected:
	virtual void OnUpdateCmdUI(CFrameWnd* pTarget, BOOL bDisableIfNoHndler);
	void FitPanes();
	UINT IndicatorAt(CPoint ptClient) const;

	std::vector<int> m_widths;           // the width given to each pane, by index
	std::vector<CString> m_texts;        // the text that width was measured for
	HWND m_hLastView = nullptr;          // the panes are fitted from scratch when the active view changes

	afx_msg void OnLButtonUp(UINT nFlags, CPoint point);
	afx_msg BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
	DECLARE_MESSAGE_MAP()
};
