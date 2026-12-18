/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "MainStatusBar.h"
#include "MainFrm.h"
#include "Resource.h"

namespace
{
	// left to right: where the caret is and what is selected (takes the room left), then what applies to the document
	const UINT g_Indicators[] =
	{
		ID_INDICATOR_CARET_INFO,      // Ln, Col, selection
		ID_INDICATOR_MATCHEDS,        // occurrences of the selected word (hidden when none)
		ID_INDICATOR_EDITOR_MODE,     // Overtype, Column Selection, Read Only (hidden when none)
		ID_INDICATOR_INDENTATION,     // Spaces: 4 / Tab Size: 4
		ID_INDICATOR_ENCODING,
		ID_INDICATOR_EDITOR_EOL,
		ID_INDICATOR_CURRENT_LANGUAGE,
	};

	// what a click does, shown as the tooltip of a pane the user can act on
	LPCTSTR TipFor(UINT nID)
	{
		switch (nID)
		{
		case ID_INDICATOR_CARET_INFO: return Loc::T("main.go_to_line_ctrl_g", L"Go to Line (Ctrl+G)");
		case ID_INDICATOR_INDENTATION: return Loc::T("main.indentation_spaces_or_tabs_tab_size", L"Indentation: spaces or tabs, tab size");
		case ID_INDICATOR_ENCODING: return Loc::T("main.encoding_reopen_or_save_with_another_encoding", L"Encoding: reopen or save with another encoding");
		case ID_INDICATOR_EDITOR_EOL: return Loc::T("main.line_endings_convert_to_cr_lf_lf_or_cr", L"Line endings: convert to CR LF, LF or CR");
		case ID_INDICATOR_CURRENT_LANGUAGE: return Loc::T("main.language_mode_syntax_highlighting_of_this", L"Language mode: syntax highlighting of this document");
		default: return _T("");
		}
	}

	CMainFrame* Frame(const CWnd* pBar) { return DYNAMIC_DOWNCAST(CMainFrame, pBar->GetParentFrame()); }
}

BEGIN_MESSAGE_MAP(CMainStatusBar, CMFCStatusBar)
	ON_WM_LBUTTONUP()
	ON_WM_SETCURSOR()
END_MESSAGE_MAP()

BOOL CMainStatusBar::CreateBar(CFrameWnd* pFrame, CFont* pFont)
{
	if (!Create(pFrame) || !SetIndicators(g_Indicators, _countof(g_Indicators))) return FALSE;
	if (pFont) SetFont(pFont);
	SetPaneStyle(0, SBPS_STRETCH | SBPS_NOBORDERS);
	for (int i = 1; i < _countof(g_Indicators); ++i) SetPaneText(i, _T(""));
	ResetWidths();
	return TRUE;
}

void CMainStatusBar::ResetWidths()
{
	m_widths.assign(_countof(g_Indicators), -1);
	m_texts.assign(_countof(g_Indicators), CString());
	m_hLastView = nullptr;
}

CRect CMainStatusBar::PaneScreenRect(UINT nID) const
{
	CRect rc;
	const int nIndex = CommandToIndex(nID);
	if (nIndex < 0) return rc;
	GetItemRect(nIndex, &rc);
	ClientToScreen(&rc);
	return rc;
}

void CMainStatusBar::OnUpdateCmdUI(CFrameWnd* pTarget, BOOL bDisableIfNoHndler)
{
	// the views set the texts (ON_UPDATE_COMMAND_UI of the indicators), then the panes take the width of their text
	CMFCStatusBar::OnUpdateCmdUI(pTarget, bDisableIfNoHndler);
	FitPanes();
}

void CMainStatusBar::FitPanes()
{
	if (m_widths.size() != static_cast<size_t>(GetCount())) ResetWidths();
	CMainFrame* pFrame = Frame(this);
	CFrameWnd* pActive = pFrame ? pFrame->GetActiveFrame() : nullptr;
	CView* pView = pActive ? pActive->GetActiveView() : nullptr;
	const HWND hView = pView ? pView->GetSafeHwnd() : nullptr;
	const bool bViewChanged = hView != m_hLastView;
	if (bViewChanged)
	{
		// another document: the panes fit its texts from scratch, and only the panes it lets the user act on have a tip
		m_widths.assign(m_widths.size(), -1);
		m_hLastView = hView;
		for (int i = 0; i < GetCount(); ++i)
		{
			const UINT nID = GetItemID(i);
			SetTipText(i, pFrame && pFrame->IsStatusBarPaneClickable(nID) ? TipFor(nID) : _T(""));
		}
	}

	CClientDC dc(this);
	HGDIOBJ hOldFont = ::SelectObject(dc.GetSafeHdc(), GetCurrentFont());
	const int dpi = dc.GetDeviceCaps(LOGPIXELSX);
	auto s = [dpi](int n) { return ::MulDiv(n, dpi, 96); };
	for (int i = 0; i < GetCount(); ++i)
	{
		const CString text = GetPaneText(i);
		if (!bViewChanged && m_widths[i] >= 0 && text == m_texts[i]) continue;
		m_texts[i] = text;
		// an empty pane takes no room and draws no border
		const bool bStretch = i == 0;
		int cx = text.IsEmpty() ? 0 : dc.GetTextExtent(text).cx + s(bStretch ? 8 : 20);
		// a pane does not shrink for a slightly shorter text (Ln 10 -> Ln 9): the panes on its right stay where they are
		if (!bStretch && m_widths[i] > 0 && cx > 0 && cx < m_widths[i] && m_widths[i] - cx < s(40)) cx = m_widths[i];
		if (cx != m_widths[i] || bViewChanged)
		{
			m_widths[i] = cx;
			const UINT nStyle = bStretch ? SBPS_STRETCH | SBPS_NOBORDERS : (cx == 0 ? SBPS_NOBORDERS : SBPS_NORMAL);
			if (GetPaneStyle(i) != nStyle) SetPaneStyle(i, nStyle);
			SetPaneWidth(i, cx); // the caret pane: at least its text, plus the room the others leave (it is the stretched one)
		}
	}
	::SelectObject(dc.GetSafeHdc(), hOldFont);
}

UINT CMainStatusBar::IndicatorAt(CPoint ptClient) const
{
	for (int i = 0; i < GetCount(); ++i)
	{
		CRect rc;
		GetItemRect(i, &rc);
		if (rc.Width() > 0 && rc.PtInRect(ptClient) && !GetPaneText(i).IsEmpty()) return GetItemID(i);
	}
	return 0;
}

void CMainStatusBar::OnLButtonUp(UINT nFlags, CPoint point)
{
	CMFCStatusBar::OnLButtonUp(nFlags, point);
	const UINT nID = IndicatorAt(point);
	CMainFrame* pFrame = Frame(this);
	if (nID && pFrame && pFrame->IsStatusBarPaneClickable(nID)) pFrame->OnStatusBarPaneClick(nID, PaneScreenRect(nID));
}

BOOL CMainStatusBar::OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message)
{
	if (nHitTest == HTCLIENT)
	{
		CPoint pt;
		::GetCursorPos(&pt);
		ScreenToClient(&pt);
		const UINT nID = IndicatorAt(pt);
		CMainFrame* pFrame = Frame(this);
		if (nID && pFrame && pFrame->IsStatusBarPaneClickable(nID))
		{
			::SetCursor(::LoadCursor(nullptr, IDC_HAND));
			return TRUE;
		}
	}
	return CMFCStatusBar::OnSetCursor(pWnd, nHitTest, message);
}
