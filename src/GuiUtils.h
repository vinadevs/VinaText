/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#pragma once

//////////////////////////////////
// UI utils

namespace GuiUtils
{
	void ShowToolTipOnScreen(HWND hwndTT, TOOLINFO ti, BOOL bShow, const CString& strText, int x, int y);
	HICON LoadIconWithSize(HINSTANCE hInstance, LPCWSTR lpIconName, int iconWidth, int iconHeight);
	std::unique_ptr<UINT[]> HIconToImageByte(HICON hIcon);
	HTREEITEM FindTreeCtrlItem(const CString & name, CTreeCtrl & tree, HTREEITEM hRoot);
	CSize GetTextSize(const CString& strText);
	BOOL PushFileObjectToClipboard(const CString& strFilePath);
	void ResizeControlsHorizontally(
		CWnd* parentDialog,
		const std::vector<int>& controlIDs,
		int cx, int cy, int padding = 10,
		int spacing = 10,
		int bolderOffsetLeft = 15,
		int bolderOffsetRight = 13);
	// Lays out buttons in rows across a column (parent client coordinates), starting at the first button's top.
	// As many buttons share a row as fit with their whole label; the others go on the next rows.
	// Returns the bottom of the last row.
	int LayoutButtonRows(CWnd* parent, const std::vector<int>& buttonIDs, int left, int right);
	// Check boxes, radio buttons and labels inside a group box end at its inner right edge (they stuck out
	// over the border when a narrow pane shrank the group box)
	void FitControlsInGroupBox(CWnd* parent, int groupBoxID);
	inline void ForceRedrawCWnd(CWnd * pWnd)
	{
		if (pWnd) 
		{
			pWnd->RedrawWindow(NULL, NULL, RDW_ALLCHILDREN | RDW_INVALIDATE | RDW_UPDATENOW | RDW_ERASE);
		}
	}
}
