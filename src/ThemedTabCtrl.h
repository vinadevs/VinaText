#pragma once
/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

// A tab control (CTabCtrl) that draws its tabs in the application theme colors.
//
// The Windows tab control always paints a light strip, even in a dark theme: the system has no dark style for it.
// This one paints the whole control itself (double-buffered, so it does not flicker): the strip, each tab, the
// selected tab's accent line and the tab icons. The pages stay child windows of the control, as before; they are
// not painted over (WS_CLIPCHILDREN).
//
// Colors come from DialogPalette, so they match the pages below the tabs: a pane palette for a docked window
// (Search Text Window) or the dialog palette (Quick Search). In Windows high contrast mode the system colors are used.

#include <string>
#include <vector>

class CThemedTabCtrl : public CTabCtrl
{
public:
	// bPane: the tabs are in a docked pane (pane background) rather than a dialog
	explicit CThemedTabCtrl(bool bPane = false) : m_bPane(bPane) {}
	virtual ~CThemedTabCtrl();

	void SetPane(bool bPane) { m_bPane = bPane; Invalidate(); }
	// themed icons, by icon id, one per tab: made again for the current theme colors when they change (so they
	// stand out on the tab background). Without ids, the control uses the image list set with SetImageList.
	void SetThemedIcons(const std::vector<std::string>& ids, int logicalSize = 16);

	// the area below the tabs, in this control's coordinates (where the pages go)
	CRect PageRect();

protected:
	bool m_bPane = false;
	std::vector<std::string> m_iconIds;
	int m_nIconSize = 16;
	CImageList m_themedIcons;
	COLORREF m_iconBack = CLR_INVALID;   // the background the themed icons were made for
	int m_nHot = -1;                     // the tab under the mouse
	bool m_bTracking = false;

	void EnsureIcons(COLORREF back);
	int HitTab(CPoint point);

	virtual void PreSubclassWindow();
	DECLARE_MESSAGE_MAP()
	afx_msg void OnPaint();
	afx_msg BOOL OnEraseBkgnd(CDC* pDC);
	afx_msg void OnMouseMove(UINT nFlags, CPoint point);
	afx_msg LRESULT OnMouseLeave(WPARAM, LPARAM);
	afx_msg LRESULT OnThemeChanged(WPARAM, LPARAM);
	afx_msg LRESULT OnAppThemeChanged(WPARAM, LPARAM);
	afx_msg void OnDestroy();
	afx_msg void OnSysColorChange();
};
