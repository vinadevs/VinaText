/*#*******************************************************************************
# COPYRIGHT NOTES
# ---------------
# This is a part of VinaText Project
# Copyright(C) - free open source - vinadevs
# This source code can be used, distributed or modified under MIT license
#*******************************************************************************/

#include "stdafx.h"
#include "LanguageUI.h"
#include "Messages.h"
#include "Log.h"
#include "VinaTextApp.h"
#include "MainFrm.h"
#include "TextCompareDoc.h"
#include "TextCompareView.h"
#include "EditorDoc.h"
#include "EditorView.h"
#include "EditorDatabase.h"
#include "AppUtil.h"
#include "AppSettings.h"
#include "AppTheme.h"
#include "IconManager.h"
#include "SearchFileText.h"

#include <algorithm>
#include <chrono>

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

using namespace TextDiff;

namespace
{
	constexpr UINT TIMER_CHECK = 1;          // sources changed on disk or in their editor
	constexpr UINT TIMER_AUTO_REFRESH = 2;   // compare again after a change (Refresh automatically)
	constexpr UINT TIMER_BUSY = 3;           // a long comparison: show it
	constexpr int TOOLBAR_ICON = 20;
	constexpr UINT TB_LINES_MENU = 0xE101;   // toolbar drop-down: unchanged lines
	enum { IDC_PANE_LEFT = 1001, IDC_PANE_RIGHT, IDC_PANE_UNIFIED, IDC_SOURCE_A, IDC_SOURCE_B, IDC_TOOLBAR, IDC_FINDBAR, IDC_OVERVIEW };
	enum { IDC_FIND_EDIT = 101, IDC_FIND_PREV, IDC_FIND_NEXT, IDC_FIND_CASE, IDC_FIND_WORD, IDC_FIND_REGEX, IDC_FIND_SCOPE, IDC_FIND_CLOSE, IDC_FIND_STATUS, IDC_FIND_LABEL };

	// markers of the panes
	enum { MK_ADD = 0, MK_DEL, MK_PLACEHOLDER, MK_GAP, MK_HUNK, MK_PLUS, MK_MINUS, MK_CURRENT };
	// indicators
	enum { IND_DEL_INLINE = 20, IND_ADD_INLINE = 21, IND_FIND = 22, IND_FIND_CURRENT = 23 };
	// styles of the rows that are not source text
	constexpr int STYLE_GAP = 250, STYLE_HUNK = 251, STYLE_EOL_NOTE = 252, STYLE_PLAIN = 0;
	constexpr size_t MAX_MATCHES = 10000;

	bool IsDark() { return ThemeMgr.IsDark(); }
	COLORREF BarBackground() { return IsDark() ? RGB(45, 45, 48) : RGB(249, 249, 250); }
	COLORREF BarText() { return IsDark() ? RGB(230, 230, 230) : RGB(32, 32, 32); }
	COLORREF BarSecondaryText() { return IsDark() ? RGB(170, 170, 170) : RGB(96, 96, 96); }
	COLORREF BarHot() { return IsDark() ? RGB(66, 66, 70) : RGB(222, 226, 233); }
	COLORREF BarChecked() { return IsDark() ? RGB(30, 82, 140) : RGB(204, 224, 247); }
	COLORREF BarLine() { return IsDark() ? RGB(70, 70, 74) : RGB(218, 218, 222); }
	COLORREF Mix(COLORREF a, COLORREF b, int percentB) { return AppTheme::Mix(a, b, percentB); }
	int Luminance(COLORREF c) { return (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000; }

	CString FromUtf8(const char* p, size_t n)
	{
		if (n == 0) return CString();
		const int w = ::MultiByteToWideChar(CP_UTF8, 0, p, static_cast<int>(n), nullptr, 0);
		CString s;
		if (w > 0)
		{
			::MultiByteToWideChar(CP_UTF8, 0, p, static_cast<int>(n), s.GetBuffer(w), w);
			s.ReleaseBuffer(w);
		}
		return s;
	}
	CString FromUtf8(const std::string& s) { return FromUtf8(s.data(), s.size()); }
	std::string ToUtf8(const CString& s)
	{
		if (s.IsEmpty()) return std::string();
		const int n = ::WideCharToMultiByte(CP_UTF8, 0, s, s.GetLength(), nullptr, 0, nullptr, nullptr);
		std::string out(static_cast<size_t>(n > 0 ? n : 0), '\0');
		if (n > 0) ::WideCharToMultiByte(CP_UTF8, 0, s, s.GetLength(), &out[0], n, nullptr, nullptr);
		return out;
	}

	CString EolName(const Text& t)
	{
		const size_t crlf = t.CountCRLF(), lf = t.CountLF(), cr = t.CountCR();
		const int kinds = (crlf ? 1 : 0) + (lf ? 1 : 0) + (cr ? 1 : 0);
		if (kinds == 0) return Loc::T("compare.no_line_endings", L"No line endings");
		if (kinds > 1) return Loc::T("compare.mixed", L"Mixed");
		return crlf ? _T("CRLF") : (lf ? _T("LF") : _T("CR"));
	}

	CString EndingName(Span e)
	{
		if (e.n == 0) return Loc::T("compare.no_line_ending", L"no line ending");
		if (e.n == 2) return _T("CRLF");
		return e.p[0] == '\r' ? _T("CR") : _T("LF");
	}

	int Digits(size_t n) { int d = 1; while (n >= 10) { n /= 10; ++d; } return d; }
}

// ================================================================================================== toolbar

BEGIN_MESSAGE_MAP(CCompareToolbar, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_MOUSEMOVE()
	ON_WM_MOUSELEAVE()
	ON_WM_LBUTTONUP()
	ON_WM_SIZE()
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CCompareToolbar::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT CCompareToolbar::OnLanguageChanged(WPARAM, LPARAM)
{
	LanguageUI::RetextItems(m_items);
	Relayout();
	return 0;
}

void CCompareToolbar::Build()
{
	m_items =
	{
		{ ID_COMPARE_REFRESH, "file.reload", nullptr, Loc::T("compare.refresh_read_the_sources_and_compare_again_f5", L"Refresh: read the sources and compare again (F5)"), 0 },
		{ ID_COMPARE_SWAP, nullptr, Loc::T("compare.swap", L"Swap"), Loc::T("compare.swap_sides_the_original_becomes_the_modified", L"Swap Sides: the original becomes the modified text"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_COMPARE_FIRST, "nav.first", nullptr, Loc::T("compare.first_difference", L"First Difference"), 0 },
		{ ID_COMPARE_PREVIOUS, "selection.moveLineUp", nullptr, Loc::T("compare.previous_difference_shift_f7", L"Previous Difference (Shift+F7)"), 0 },
		{ ID_COMPARE_NEXT, "selection.moveLineDown", nullptr, Loc::T("compare.next_difference_f7", L"Next Difference (F7)"), 0 },
		{ ID_COMPARE_LAST, "nav.last", nullptr, Loc::T("compare.last_difference", L"Last Difference"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_COMPARE_SIDE_BY_SIDE, "window.splitVertical", nullptr, Loc::T("compare.side_by_side", L"Side by Side"), 0 },
		{ ID_COMPARE_UNIFIED, "window.splitHorizontal", nullptr, Loc::T("compare.unified_one_pane_with_and_lines", L"Unified (one pane with - and + lines)"), 0 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ TB_LINES_MENU, nullptr, nullptr, Loc::T("compare.unchanged_lines_show_all_changes_with_context", L"Unchanged Lines: show all, changes with context or changes only"), 4 },
		{ ID_COMPARE_OPTIONS, nullptr, nullptr, Loc::T("compare.comparison_options_what_the_comparison", L"Comparison Options: what the comparison ignores"), 4 },
		{ 0, nullptr, nullptr, nullptr, 1 },
		{ ID_COMPARE_FIND, "search.find", nullptr, Loc::T("compare.find_ctrl_f", L"Find (Ctrl+F)"), 0 },
		{ ID_COMPARE_OVERVIEW, "view.minimap", nullptr, Loc::T("compare.difference_ruler", L"Difference Ruler"), 0 },
		{ ID_COMPARE_SUMMARY, "file.info", nullptr, Loc::T("compare.summary_statistics_of_the_comparison", L"Summary: statistics of the comparison"), 0 },
		{ 0, nullptr, nullptr, nullptr, 3 },
	};
	m_font.CreatePointFont(90, _T("Segoe UI"));
	m_tips.Create(this, TTS_ALWAYSTIP);
	Relayout();
}

CString CCompareToolbar::ItemText(const Item& item) const
{
	if (item.nKind != 4) return item.szText ? CString(item.szText) : CString();
	CString s;
	if (item.nID == TB_LINES_MENU && m_pView)
	{
		switch (m_pView->m_collapse)
		{
		case CTextCompareView::Collapse::All: s = Loc::T("compare.all_lines", L"All Lines"); break;
		case CTextCompareView::Collapse::Changes: s = Loc::T("compare.changes_only", L"Changes Only"); break;
		default: s = Loc::F("compare.context", L"Context: {1}", m_pView->m_nContext); break;
		}
	}
	else if (item.nID == ID_COMPARE_OPTIONS && m_pView)
	{
		const TextDiff::Options& o = m_pView->m_resultOptions;
		const int n = (o.ignoreLeadingWhitespace ? 1 : 0) + (o.ignoreTrailingWhitespace ? 1 : 0) + (o.ignoreWhitespaceChanges ? 1 : 0) + (o.ignoreAllWhitespace ? 1 : 0)
			+ (o.ignoreBlankLines ? 1 : 0) + (o.ignoreCase ? 1 : 0) + (o.ignoreLineEndings ? 1 : 0);
		if (n) s = Loc::F("compare.options_ignored", L"Options ({1} ignored)", n);
		else s = Loc::T("compare.options_exact", L"Options: Exact");
	}
	return s + _T(" \x25BE");
}

CRect CCompareToolbar::ItemRect(UINT nID) const
{
	for (const Item& item : m_items) if (item.nID == nID) return item.rect;
	return CRect();
}

void CCompareToolbar::Relayout()
{
	CClientDC dc(this);
	CFont* pOld = dc.SelectObject(&m_font);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	m_nHeight = static_cast<int>(34 * k);
	const int button = static_cast<int>(28 * k);
	const int top = (m_nHeight - button) / 2;
	CRect rcClient;
	GetClientRect(&rcClient);
	int x = static_cast<int>(6 * k);
	for (size_t i = 0; i < m_items.size(); ++i) m_tips.DelTool(this, static_cast<UINT_PTR>(i + 1));
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		Item& item = m_items[i];
		int w = button;
		if (item.nKind == 1) w = static_cast<int>(9 * k);
		else if (item.nKind == 3) w = (std::max)(0, static_cast<int>(rcClient.right) - x - static_cast<int>(8 * k));
		else if (item.nKind == 4)
		{
			// wide enough for every text it can show
			const CString widest = CString(item.nID == TB_LINES_MENU ? Loc::F("compare.context", L"Context: {1}", 99) : Loc::F("compare.options_ignored", L"Options ({1} ignored)", 7)) + _T(" \x25BE");
			w = dc.GetTextExtent(widest).cx + static_cast<int>(16 * k);
		}
		else if (item.szText) w = dc.GetTextExtent(item.szText).cx + static_cast<int>(16 * k);
		item.rect = CRect(x, top, x + w, top + button);
		if (item.szTip) m_tips.AddTool(this, item.szTip, item.rect, static_cast<UINT_PTR>(i + 1));
		x += w + static_cast<int>(2 * k);
	}
	dc.SelectObject(pOld);
	Invalidate(FALSE);
}

void CCompareToolbar::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (!m_items.empty()) Relayout();
}

void CCompareToolbar::OnPaint()
{
	CPaintDC paint(this);
	CRect rc;
	GetClientRect(&rc);
	if (rc.IsRectEmpty()) return;
	CDC dc;
	dc.CreateCompatibleDC(&paint);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&paint, rc.Width(), rc.Height());
	CBitmap* pOldBmp = dc.SelectObject(&bmp);
	dc.FillSolidRect(&rc, BarBackground());
	dc.FillSolidRect(rc.left, rc.bottom - 1, rc.Width(), 1, BarLine());
	CFont* pOldFont = dc.SelectObject(&m_font);
	dc.SetBkMode(TRANSPARENT);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int iconPx = static_cast<int>(TOOLBAR_ICON * k);
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		const Item& item = m_items[i];
		if (item.nKind == 1)
		{
			dc.FillSolidRect(item.rect.CenterPoint().x, item.rect.top + 4, 1, item.rect.Height() - 8, BarLine());
			continue;
		}
		if (item.nKind == 3)
		{
			dc.SetTextColor(BarSecondaryText());
			dc.DrawText(m_strStatus, CRect(item.rect), DT_SINGLELINE | DT_VCENTER | DT_RIGHT | DT_END_ELLIPSIS | DT_NOPREFIX);
			continue;
		}
		const bool bEnabled = m_pView && m_pView->IsCommandEnabled(item.nID);
		const bool bChecked = m_pView && m_pView->IsCommandChecked(item.nID);
		const bool bHot = static_cast<int>(i) == m_nHot && bEnabled;
		if (bChecked || bHot)
		{
			CBrush brush(bChecked ? BarChecked() : BarHot());
			CBrush* pOldBrush = dc.SelectObject(&brush);
			CPen pen(PS_SOLID, 1, bChecked ? BarChecked() : BarHot());
			CPen* pOldPen = dc.SelectObject(&pen);
			dc.RoundRect(item.rect, CPoint(static_cast<int>(6 * k), static_cast<int>(6 * k)));
			dc.SelectObject(pOldPen);
			dc.SelectObject(pOldBrush);
		}
		dc.SetTextColor(bEnabled ? BarText() : BarLine());
		if (item.szIcon)
		{
			HICON hIcon = IconMgr.GetIcon(item.szIcon, iconPx, bChecked ? BarChecked() : (bHot ? BarHot() : BarBackground()));
			if (hIcon) ::DrawIconEx(dc.GetSafeHdc(), item.rect.CenterPoint().x - iconPx / 2, item.rect.CenterPoint().y - iconPx / 2, hIcon, iconPx, iconPx, 0, nullptr, DI_NORMAL);
		}
		else
		{
			dc.DrawText(ItemText(item), CRect(item.rect), DT_SINGLELINE | DT_VCENTER | DT_CENTER | DT_NOPREFIX);
		}
	}
	dc.SelectObject(pOldFont);
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOldBmp);
}

void CCompareToolbar::OnMouseMove(UINT nFlags, CPoint pt)
{
	int nHot = -1;
	for (size_t i = 0; i < m_items.size(); ++i)
	{
		if ((m_items[i].nKind == 0 || m_items[i].nKind == 4) && m_items[i].rect.PtInRect(pt)) nHot = static_cast<int>(i);
	}
	if (nHot != m_nHot)
	{
		m_nHot = nHot;
		Invalidate(FALSE);
		TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, m_hWnd, 0 };
		::TrackMouseEvent(&tme);
	}
	CWnd::OnMouseMove(nFlags, pt);
}

void CCompareToolbar::OnMouseLeave()
{
	m_nHot = -1;
	Invalidate(FALSE);
}

void CCompareToolbar::OnLButtonUp(UINT nFlags, CPoint pt)
{
	for (const Item& item : m_items)
	{
		if ((item.nKind != 0 && item.nKind != 4) || !item.rect.PtInRect(pt)) continue;
		if (m_pView && m_pView->IsCommandEnabled(item.nID)) m_pView->Execute(item.nID);
		break;
	}
	CWnd::OnLButtonUp(nFlags, pt);
}

BOOL CCompareToolbar::PreTranslateMessage(MSG* pMsg)
{
	if (m_tips.GetSafeHwnd()) m_tips.RelayEvent(pMsg);
	return CWnd::PreTranslateMessage(pMsg);
}

// ================================================================================================= find bar

BEGIN_MESSAGE_MAP(CCompareFindBar, CWnd)
	ON_WM_PAINT()
	ON_WM_SIZE()
	ON_WM_CTLCOLOR()
END_MESSAGE_MAP()

int CCompareFindBar::Scope() const
{
	const int i = m_scope.GetSafeHwnd() ? m_scope.GetCurSel() : 0;
	return i < 0 ? 0 : i;
}

void CCompareFindBar::SetMode(bool bGoTo)
{
	m_bGoTo = bGoTo;
	m_scope.ResetContent();
	if (bGoTo)
	{
		m_label.SetWindowText(Loc::T("compare.go_to_line", L"Go to line:"));
		m_scope.AddString(Loc::T("common.original", L"Original"));
		m_scope.AddString(Loc::T("compare.modified_side", L"Modified"));
		m_scope.SetCurSel(1);
	}
	else
	{
		m_label.SetWindowText(Loc::T("compare.find", L"Find:"));
		m_scope.AddString(Loc::T("compare.both_sides", L"Both sides"));
		m_scope.AddString(Loc::T("common.original", L"Original"));
		m_scope.AddString(Loc::T("compare.modified_side", L"Modified"));
		m_scope.SetCurSel(0);
	}
	const int show = bGoTo ? SW_HIDE : SW_SHOW;
	m_prev.ShowWindow(show);
	m_case.ShowWindow(show);
	m_word.ShowWindow(show);
	m_regex.ShowWindow(show);
	m_next.SetWindowText(bGoTo ? Loc::T("compare.go", L"Go") : _T("\x25BC"));
	m_status.SetWindowText(_T(""));
	m_edit.SetWindowText(_T(""));
	Relayout();
}

void CCompareFindBar::Relayout()
{
	CRect rc;
	GetClientRect(&rc);
	CClientDC dc(this);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int h = static_cast<int>(24 * k), top = (rc.Height() - h) / 2, b = static_cast<int>(28 * k);
	int x = static_cast<int>(8 * k);
	const int labelW = static_cast<int>(66 * k), statusW = static_cast<int>(150 * k), scopeW = static_cast<int>(104 * k);
	m_label.MoveWindow(x, top + static_cast<int>(4 * k), labelW, h - static_cast<int>(4 * k)); x += labelW;
	const int editW = (std::max)(static_cast<int>(80 * k), (std::min)(static_cast<int>(320 * k), rc.Width() - x - statusW - scopeW - 6 * b - static_cast<int>(40 * k)));
	m_edit.MoveWindow(x, top, editW, h); x += editW + 4;
	if (!m_bGoTo) { m_prev.MoveWindow(x, top, b, h); x += b + 2; }
	m_next.MoveWindow(x, top, m_bGoTo ? b + static_cast<int>(8 * k) : b, h); x += (m_bGoTo ? b + static_cast<int>(8 * k) : b) + 6;
	if (!m_bGoTo)
	{
		m_case.MoveWindow(x, top, b, h); x += b + 2;
		m_word.MoveWindow(x, top, b, h); x += b + 2;
		m_regex.MoveWindow(x, top, b, h); x += b + 6;
	}
	m_scope.MoveWindow(x, top, scopeW, h * 8); x += scopeW + 8;
	m_status.MoveWindow(x, top + static_cast<int>(4 * k), statusW, h - static_cast<int>(4 * k));
	m_close.MoveWindow(rc.right - b - static_cast<int>(8 * k), top, b, h);
}

void CCompareFindBar::OnSize(UINT nType, int cx, int cy)
{
	CWnd::OnSize(nType, cx, cy);
	if (m_edit.GetSafeHwnd()) Relayout();
}

void CCompareFindBar::OnPaint()
{
	CPaintDC dc(this);
	CRect rc;
	GetClientRect(&rc);
	dc.FillSolidRect(&rc, BarBackground());
	dc.FillSolidRect(rc.left, rc.bottom - 1, rc.Width(), 1, BarLine());
}

HBRUSH CCompareFindBar::OnCtlColor(CDC* pDC, CWnd* pWnd, UINT nCtlColor)
{
	if (nCtlColor == CTLCOLOR_STATIC)
	{
		static CBrush brush;
		static COLORREF last = CLR_INVALID;
		if (last != BarBackground()) { brush.DeleteObject(); brush.CreateSolidBrush(BarBackground()); last = BarBackground(); }
		pDC->SetBkColor(BarBackground());
		pDC->SetTextColor(BarText());
		return brush;
	}
	return CWnd::OnCtlColor(pDC, pWnd, nCtlColor);
}

BOOL CCompareFindBar::PreTranslateMessage(MSG* pMsg)
{
	if (pMsg->message == WM_KEYDOWN && pMsg->hwnd == m_edit.GetSafeHwnd())
	{
		const bool bShift = ::GetKeyState(VK_SHIFT) < 0;
		if (pMsg->wParam == VK_RETURN) { OnCommand(MAKEWPARAM(m_bGoTo ? IDC_FIND_NEXT : (bShift ? IDC_FIND_PREV : IDC_FIND_NEXT), BN_CLICKED), 0); return TRUE; }
		if (pMsg->wParam == VK_ESCAPE) { m_pView->ShowFindBar(false); return TRUE; }
	}
	return CWnd::PreTranslateMessage(pMsg);
}

BOOL CCompareFindBar::OnCommand(WPARAM wParam, LPARAM lParam)
{
	CString s;
	m_edit.GetWindowText(s);
	const bool bCase = m_case.GetCheck() == BST_CHECKED, bWord = m_word.GetCheck() == BST_CHECKED, bRegex = m_regex.GetCheck() == BST_CHECKED;
	switch (LOWORD(wParam))
	{
	case IDC_FIND_EDIT:
		if (HIWORD(wParam) == EN_CHANGE && !m_bGoTo) m_pView->Find(s, bCase, bWord, bRegex, Scope(), 0);
		return TRUE;
	case IDC_FIND_PREV: m_pView->Find(s, bCase, bWord, bRegex, Scope(), -1); return TRUE;
	case IDC_FIND_NEXT:
		if (m_bGoTo)
		{
			const int nLine = _ttoi(s);
			if (nLine <= 0 || !m_pView->GoToLine(nLine, Scope() + 1)) { m_status.SetWindowText(Loc::T("compare.no_such_line", L"No such line")); return TRUE; }
			m_status.SetWindowText(_T(""));
			m_pView->ShowFindBar(false);
		}
		else m_pView->Find(s, bCase, bWord, bRegex, Scope(), 1);
		return TRUE;
	case IDC_FIND_CASE:
	case IDC_FIND_WORD:
	case IDC_FIND_REGEX:
		m_pView->Find(s, bCase, bWord, bRegex, Scope(), 0);
		m_edit.SetFocus();
		return TRUE;
	case IDC_FIND_SCOPE:
		if (HIWORD(wParam) == CBN_SELCHANGE && !m_bGoTo) m_pView->Find(s, bCase, bWord, bRegex, Scope(), 0);
		return TRUE;
	case IDC_FIND_CLOSE: m_pView->ShowFindBar(false); return TRUE;
	}
	return CWnd::OnCommand(wParam, lParam);
}

// ================================================================================================= overview

BEGIN_MESSAGE_MAP(CCompareOverview, CWnd)
	ON_WM_PAINT()
	ON_WM_ERASEBKGND()
	ON_WM_LBUTTONDOWN()
	ON_WM_MOUSEMOVE()
	ON_WM_LBUTTONUP()
END_MESSAGE_MAP()

void CCompareOverview::OnPaint()
{
	CPaintDC paint(this);
	CRect rc;
	GetClientRect(&rc);
	if (rc.IsRectEmpty() || !m_pView) return;
	CDC dc;
	dc.CreateCompatibleDC(&paint);
	CBitmap bmp;
	bmp.CreateCompatibleBitmap(&paint, rc.Width(), rc.Height());
	CBitmap* pOld = dc.SelectObject(&bmp);
	const COLORREF back = m_pView->EditorBack(), fore = m_pView->EditorFore();
	dc.FillSolidRect(&rc, Mix(back, fore, 4));
	dc.FillSolidRect(rc.left, rc.top, 1, rc.Height(), Mix(back, fore, 14));
	const size_t total = m_pView->m_display.size();
	if (total > 0 && m_pView->m_result)
	{
		const bool dark = Luminance(back) < 128;
		const COLORREF add = dark ? RGB(80, 170, 90) : RGB(60, 160, 80), del = dark ? RGB(220, 90, 90) : RGB(210, 70, 70), both = dark ? RGB(90, 150, 230) : RGB(50, 120, 210);
		const int h = rc.Height();
		const auto& changes = m_pView->m_result->changes;
		for (size_t c = 0; c < changes.size(); ++c)
		{
			const int first = m_pView->DisplayLineOfRow(m_pView->m_changeFirstRow[c]);
			if (first < 0) continue;
			int last = first;
			while (static_cast<size_t>(last + 1) < total && m_pView->m_display[last + 1].kind == CTextCompareView::ROW_SOURCE
				&& m_pView->m_rows[m_pView->m_display[last + 1].index].change == c) ++last;
			int y0 = static_cast<int>(static_cast<long long>(first) * h / static_cast<long long>(total));
			int y1 = static_cast<int>(static_cast<long long>(last + 1) * h / static_cast<long long>(total));
			if (y1 - y0 < 2) y1 = y0 + 2;
			const COLORREF color = changes[c].deleted && changes[c].inserted ? both : (changes[c].inserted ? add : del);
			dc.FillSolidRect(rc.left + 3, y0, rc.Width() - 5, y1 - y0, static_cast<int>(c) == m_pView->m_nCurrent ? Mix(color, fore, 35) : color);
		}
		// what is on screen
		CEditorCtrl& pane = m_pView->m_layout == CTextCompareView::Layout::Unified ? m_pView->m_unified : m_pView->m_left;
		if (pane.GetSafeHwnd())
		{
			const long long first = pane.DoCommand(SCI_GETFIRSTVISIBLELINE), lines = pane.DoCommand(SCI_LINESONSCREEN);
			const int y0 = static_cast<int>(first * h / static_cast<long long>(total));
			const int y1 = (std::max)(y0 + 4, static_cast<int>((std::min)(static_cast<long long>(total), first + lines) * h / static_cast<long long>(total)));
			CBrush brush(Mix(back, fore, 30));
			dc.FrameRect(CRect(rc.left + 1, y0, rc.right, (std::min)(y1, static_cast<int>(rc.bottom))), &brush);
		}
	}
	paint.BitBlt(0, 0, rc.Width(), rc.Height(), &dc, 0, 0, SRCCOPY);
	dc.SelectObject(pOld);
}

void CCompareOverview::ScrollToPoint(CPoint pt)
{
	CRect rc;
	GetClientRect(&rc);
	if (!m_pView || rc.Height() <= 0 || m_pView->m_display.empty()) return;
	const long long total = static_cast<long long>(m_pView->m_display.size());
	const long long line = (std::max)(0LL, (std::min)(total - 1, static_cast<long long>(pt.y) * total / rc.Height()));
	CEditorCtrl& pane = m_pView->m_layout == CTextCompareView::Layout::Unified ? m_pView->m_unified : m_pView->m_left;
	const long long lines = pane.DoCommand(SCI_LINESONSCREEN);
	pane.DoCommand(SCI_SETFIRSTVISIBLELINE, static_cast<WPARAM>((std::max)(0LL, line - lines / 2)));
	m_pView->SyncScroll(m_pView->m_layout == CTextCompareView::Layout::Unified ? 2 : 0);
	Invalidate(FALSE);
}

void CCompareOverview::OnLButtonDown(UINT nFlags, CPoint pt)
{
	SetCapture();
	ScrollToPoint(pt);
	CWnd::OnLButtonDown(nFlags, pt);
}

void CCompareOverview::OnMouseMove(UINT nFlags, CPoint pt)
{
	if (GetCapture() == this && (nFlags & MK_LBUTTON)) ScrollToPoint(pt);
	CWnd::OnMouseMove(nFlags, pt);
}

void CCompareOverview::OnLButtonUp(UINT nFlags, CPoint pt)
{
	if (GetCapture() == this) ::ReleaseCapture();
	CWnd::OnLButtonUp(nFlags, pt);
}

// ===================================================================================================== view

struct CTextCompareView::Job
{
	HWND hWnd = nullptr;
	unsigned generation = 0;
	std::atomic<bool> cancel{ false };
	std::atomic<bool> done{ false };
	TextCompare::Source srcA, srcB;
	TextCompare::Snapshot snapA, snapB;   // filled: kept (document, or not reloaded); empty text: read the file
	TextDiff::Options options;
	Algorithm algorithm = Algorithm::Patience;
	InlineMode inlineMode = InlineMode::Words;
	Limits limits;
	ULONGLONG maxBytes = SearchFileText::DEFAULT_MAX_FILE_BYTES;
	std::unique_ptr<Result> result;
	CString error;
	double loadMs = 0;
};

namespace
{
	CString EncodingName(const SearchFileText::FileText& f)
	{
		switch (f.encoding)
		{
		case SearchFileText::TextEncoding::Utf8: return _T("UTF-8");
		case SearchFileText::TextEncoding::Utf8Bom: return _T("UTF-8 BOM");
		case SearchFileText::TextEncoding::Utf16LE: return _T("UTF-16 LE BOM");
		case SearchFileText::TextEncoding::Utf16BE: return _T("UTF-16 BE BOM");
		default:
		{
			CString s;
			if (f.codePage >= 1250 && f.codePage <= 1258) s.Format(_T("Windows-%u"), f.codePage);
			else s = Loc::F("compare.code_page", L"Code page {1}", f.codePage);
			return s;
		}
		}
	}

	// worker thread: reads what must be read, then compares
	void RunJob(std::shared_ptr<CTextCompareView::Job> job)
	{
		auto t0 = std::chrono::steady_clock::now();
		auto load = [&](const TextCompare::Source& src, TextCompare::Snapshot& snap, LPCTSTR side) -> bool
		{
			if (snap.text) return true;
			SearchFileText::FileText file;
			const SearchFileText::LoadStatus status = SearchFileText::Load(src.strPath, file, job->maxBytes, true);
			if (status != SearchFileText::LoadStatus::Ok)
			{
				CString why = SearchFileText::Describe(status);
				if (status == SearchFileText::LoadStatus::TooLarge)
				{
					CString limit;
					limit = Loc::F("compare.the_limit_is_mb_settings_text_compare", L" (the limit is {1} MB: Settings > Text Compare)", job->maxBytes / (1024 * 1024));
					why += limit;
				}
				job->error = Loc::F("compare.the_file_cannot_be_compared", L"The {1} file \"{2}\" cannot be compared: {3}", side, (LPCTSTR)src.strPath, (LPCTSTR)why);
				return false;
			}
			snap.strEncoding = EncodingName(file);
			snap.nFileSize = file.size;
			snap.ftWrite = file.lastWrite;
			snap.bFileStamp = true;
			snap.text = std::make_shared<const Text>(std::move(file.utf8));
			return true;
		};
		if (load(job->srcA, job->snapA, _T("original")) && !job->cancel && load(job->srcB, job->snapB, _T("modified")))
		{
			job->loadMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
			if (!job->cancel) job->result = Compare(*job->snapA.text, *job->snapB.text, job->options, job->algorithm, job->inlineMode, job->limits, &job->cancel);
		}
		job->done = true;
		if (!job->cancel) ::PostMessage(job->hWnd, TextCompare::WM_COMPARE_DONE, job->generation, 0);
	}
}

IMPLEMENT_DYNCREATE(CTextCompareView, CViewBase)

BEGIN_MESSAGE_MAP(CTextCompareView, CViewBase)
	ON_WM_CREATE()
	ON_WM_DESTROY()
	ON_WM_SIZE()
	ON_WM_SETFOCUS()
	ON_WM_ERASEBKGND()
	ON_WM_PAINT()
	ON_WM_TIMER()
	ON_WM_CONTEXTMENU()
	ON_WM_LBUTTONUP()
	ON_MESSAGE(TextCompare::WM_COMPARE_DONE, &CTextCompareView::OnCompareDone)
	ON_MESSAGE(TextCompare::WM_COMPARE_READONLY, &CTextCompareView::OnReadOnlyAttempt)
	ON_COMMAND_RANGE(ID_COMPARE_NEXT, ID_COMPARE_SETTINGS, &CTextCompareView::OnCommandRange)
	ON_UPDATE_COMMAND_UI_RANGE(ID_COMPARE_NEXT, ID_COMPARE_SETTINGS, &CTextCompareView::OnUpdateCommandRange)
	// a comparison is read-only: no command of the application changes, saves or prints it
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE, &CTextCompareView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_AS, &CTextCompareView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_SAVE_A_COPY_AS, &CTextCompareView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT, &CTextCompareView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_FILE_PRINT_PREVIEW, &CTextCompareView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CUT, &CTextCompareView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_PASTE, &CTextCompareView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_UNDO, &CTextCompareView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_REDO, &CTextCompareView::OnDisableUpdate)
	ON_UPDATE_COMMAND_UI(ID_EDIT_CLEAR, &CTextCompareView::OnDisableUpdate)
	ON_COMMAND(ID_EDIT_COPY, &CTextCompareView::OnEditCopy)
	ON_UPDATE_COMMAND_UI(ID_EDIT_COPY, &CTextCompareView::OnUpdateEnabled)
	ON_COMMAND(ID_EDIT_SELECT_ALL, &CTextCompareView::OnEditSelectAll)
	ON_UPDATE_COMMAND_UI(ID_EDIT_SELECT_ALL, &CTextCompareView::OnUpdateEnabled)
	ON_COMMAND(ID_QUICK_SEARCH, &CTextCompareView::OnQuickSearch)
	ON_UPDATE_COMMAND_UI(ID_QUICK_SEARCH, &CTextCompareView::OnUpdateEnabled)
	ON_COMMAND_EX(ID_VIEW_ZOOM_IN, &CTextCompareView::OnViewZoom)
	ON_COMMAND_EX(ID_VIEW_ZOOM_OUT, &CTextCompareView::OnViewZoom)
	ON_COMMAND_EX(ID_VIEW_ZOOM_RESET, &CTextCompareView::OnViewZoom)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_IN, &CTextCompareView::OnUpdateEnabled)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_OUT, &CTextCompareView::OnUpdateEnabled)
	ON_UPDATE_COMMAND_UI(ID_VIEW_ZOOM_RESET, &CTextCompareView::OnUpdateEnabled)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_ENCODING, &CTextCompareView::OnUpdateIndicatorEncoding)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CURRENT_LANGUAGE, &CTextCompareView::OnUpdateIndicatorLanguage)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_CARET_INFO, &CTextCompareView::OnUpdateIndicatorCaret)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_EOL, &CTextCompareView::OnUpdateIndicatorEol)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_EDITOR_MODE, &CTextCompareView::OnUpdateIndicatorMode)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_MATCHEDS, &CTextCompareView::OnUpdateIndicatorEmpty)
	ON_UPDATE_COMMAND_UI(ID_INDICATOR_INDENTATION, &CTextCompareView::OnUpdateIndicatorEmpty)
	ON_REGISTERED_MESSAGE(LanguageUI::WM_CHANGED, &CTextCompareView::OnLanguageChanged)
END_MESSAGE_MAP()

LRESULT CTextCompareView::OnLanguageChanged(WPARAM, LPARAM)
{
	if (!m_left.GetSafeHwnd()) return 0;
	if (m_result) BuildDisplay(); // the lines that stand for unchanged text
	m_toolbar.SetStatus(StatusText());
	RecalcLayout();
	return 0;
}

#ifdef _DEBUG
void CTextCompareView::AssertValid() const { CViewBase::AssertValid(); }
void CTextCompareView::Dump(CDumpContext& dc) const { CViewBase::Dump(dc); }
#endif

CTextCompareView::CTextCompareView() {}

CTextCompareView::~CTextCompareView() {}

CTextCompareDoc* CTextCompareView::GetCompareDocument() const
{
	return dynamic_cast<CTextCompareDoc*>(m_pDocument);
}

int CTextCompareView::OnCreate(LPCREATESTRUCT lpCreateStruct)
{
	if (CViewBase::OnCreate(lpCreateStruct) == -1) return -1;
	ModifyStyle(0, WS_CLIPCHILDREN);
	const CAppSettings& s = AppSettingMgr;
	m_layout = s.m_nCompareLayout == 1 ? Layout::Unified : Layout::SideBySide;
	m_collapse = s.m_nCompareUnchanged == 0 ? Collapse::All : (s.m_nCompareUnchanged == 2 ? Collapse::Changes : Collapse::Context);
	m_nContext = (std::max)(0, (std::min)(99, s.m_nCompareContextLines));
	m_bOverview = s.m_bCompareOverview != FALSE;
	m_inlineMode = TextCompare::CurrentInlineMode();

	m_toolbar.m_pView = this;
	m_toolbar.Create(nullptr, nullptr, WS_CHILD | WS_VISIBLE, CRect(0, 0, 0, 0), this, IDC_TOOLBAR);
	m_toolbar.Build();

	m_findBar.m_pView = this;
	m_findBar.Create(nullptr, nullptr, WS_CHILD | WS_CLIPCHILDREN, CRect(0, 0, 0, 0), this, IDC_FINDBAR);
	m_findBar.m_font.CreatePointFont(90, _T("Segoe UI"));
	m_findBar.m_label.Create(Loc::T("compare.find", L"Find:"), WS_CHILD | WS_VISIBLE | SS_RIGHT, CRect(), &m_findBar, IDC_FIND_LABEL);
	m_findBar.m_edit.Create(WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, CRect(), &m_findBar, IDC_FIND_EDIT);
	m_findBar.m_prev.Create(_T("\x25B2"), WS_CHILD | WS_VISIBLE | WS_TABSTOP, CRect(), &m_findBar, IDC_FIND_PREV);
	m_findBar.m_next.Create(_T("\x25BC"), WS_CHILD | WS_VISIBLE | WS_TABSTOP, CRect(), &m_findBar, IDC_FIND_NEXT);
	m_findBar.m_case.Create(_T("Aa"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX | BS_PUSHLIKE, CRect(), &m_findBar, IDC_FIND_CASE);
	m_findBar.m_word.Create(_T("W"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX | BS_PUSHLIKE, CRect(), &m_findBar, IDC_FIND_WORD);
	m_findBar.m_regex.Create(_T(".*"), WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX | BS_PUSHLIKE, CRect(), &m_findBar, IDC_FIND_REGEX);
	m_findBar.m_scope.Create(WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, CRect(), &m_findBar, IDC_FIND_SCOPE);
	m_findBar.m_status.Create(_T(""), WS_CHILD | WS_VISIBLE, CRect(), &m_findBar, IDC_FIND_STATUS);
	m_findBar.m_close.Create(_T("\x2715"), WS_CHILD | WS_VISIBLE | WS_TABSTOP, CRect(), &m_findBar, IDC_FIND_CLOSE);
	for (CWnd* p : std::initializer_list<CWnd*>{ &m_findBar.m_label, &m_findBar.m_edit, &m_findBar.m_prev, &m_findBar.m_next, &m_findBar.m_case, &m_findBar.m_word,
		&m_findBar.m_regex, &m_findBar.m_scope, &m_findBar.m_status, &m_findBar.m_close })
		p->SetFont(&m_findBar.m_font);
	m_findBar.SetMode(false);

	m_overview.m_pView = this;
	m_overview.Create(nullptr, nullptr, WS_CHILD | WS_VISIBLE, CRect(0, 0, 0, 0), this, IDC_OVERVIEW);

	auto createPane = [this](CEditorCtrl& pane, UINT id, bool bVisible) -> bool
	{
		if (!pane.Create(_T("Compare"), WS_CHILD | WS_CLIPSIBLINGS | (bVisible ? WS_VISIBLE : 0), CRect(0, 0, 0, 0), this, id)) return false;
		pane.ModifyStyleEx(WS_EX_CLIENTEDGE, 0, SWP_FRAMECHANGED);
		pane.DoCommand(SCI_SETCODEPAGE, SC_CP_UTF8);
		pane.DoCommand(SCI_SETUNDOCOLLECTION, 0);
		pane.DoCommand(SCI_SETREADONLY, 1);
		pane.DoCommand(SCI_USEPOPUP, SC_POPUP_NEVER);
		pane.DoCommand(SCI_SETMODEVENTMASK, 0);
		return true;
	};
	if (!createPane(m_left, IDC_PANE_LEFT, true) || !createPane(m_right, IDC_PANE_RIGHT, true) || !createPane(m_unified, IDC_PANE_UNIFIED, false)
		|| !createPane(m_srcA, IDC_SOURCE_A, false) || !createPane(m_srcB, IDC_SOURCE_B, false))
		return -1;
	// the hidden source controls never draw: no idle styling, nothing on screen
	m_srcA.DoCommand(SCI_SETIDLESTYLING, SC_IDLESTYLING_NONE);
	m_srcB.DoCommand(SCI_SETIDLESTYLING, SC_IDLESTYLING_NONE);

	m_fontHeader.CreatePointFont(90, _T("Segoe UI"));
	SetTimer(TIMER_CHECK, 1500, nullptr);
	return 0;
}

void CTextCompareView::OnInitialUpdate()
{
	CViewBase::OnInitialUpdate();
	CTextCompareDoc* pDoc = GetCompareDocument();
	if (pDoc) m_resultOptions = pDoc->Options();
	ApplyThemeColors();
	RecalcLayout();
	StartJob(true);
}

void CTextCompareView::OnDestroy()
{
	KillTimer(TIMER_CHECK);
	KillTimer(TIMER_AUTO_REFRESH);
	KillTimer(TIMER_BUSY);
	CancelJob();
	JoinFinishedThreads(true);
	CViewBase::OnDestroy();
}

void CTextCompareView::OnActivateView(BOOL bActivate, CView* pActivateView, CView* pDeactiveView)
{
	CViewBase::OnActivateView(bActivate, pActivateView, pDeactiveView);
	if (bActivate && pActivateView == this) CheckSourcesChanged();
}

void CTextCompareView::OnSetFocus(CWnd* pOldWnd)
{
	CViewBase::OnSetFocus(pOldWnd);
	CEditorCtrl* pPane = m_layout == Layout::Unified ? &m_unified : (m_nLastFocusPane == 1 ? &m_right : &m_left);
	if (pPane->GetSafeHwnd()) pPane->SetFocus();
}

BOOL CTextCompareView::OnEraseBkgnd(CDC*) { return TRUE; }

void CTextCompareView::OnPaint()
{
	CPaintDC dc(this);
	PaintChrome(dc);
}

void CTextCompareView::OnSize(UINT nType, int cx, int cy)
{
	CViewBase::OnSize(nType, cx, cy);
	RecalcLayout();
}

// ------------------------------------------------------------------------------------------------ layout

void CTextCompareView::RecalcLayout()
{
	if (!m_toolbar.GetSafeHwnd()) return;
	CRect rc;
	GetClientRect(&rc);
	CClientDC dc(this);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	int y = 0;
	m_toolbar.MoveWindow(0, y, rc.Width(), m_toolbar.m_nHeight);
	y += m_toolbar.m_nHeight;
	if (m_bFindBar)
	{
		const int h = static_cast<int>(34 * k);
		m_findBar.MoveWindow(0, y, rc.Width(), h);
		m_findBar.ShowWindow(SW_SHOW);
		y += h;
	}
	else m_findBar.ShowWindow(SW_HIDE);
	m_rcBanner.SetRectEmpty();
	if (m_nBannerKind)
	{
		m_rcBanner = CRect(0, y, rc.Width(), y + static_cast<int>(26 * k));
		y = m_rcBanner.bottom;
	}
	m_rcHeader = CRect(0, y, rc.Width(), y + static_cast<int>(22 * k));
	y = m_rcHeader.bottom;
	const int overview = m_bOverview ? static_cast<int>(14 * k) : 0;
	const int right = (std::max)(0, static_cast<int>(rc.right) - overview);
	const int h = (std::max)(0, static_cast<int>(rc.bottom) - y);
	m_overview.MoveWindow(right, y, overview, h);
	m_overview.ShowWindow(m_bOverview ? SW_SHOW : SW_HIDE);
	if (m_layout == Layout::Unified)
	{
		m_left.ShowWindow(SW_HIDE);
		m_right.ShowWindow(SW_HIDE);
		m_unified.MoveWindow(0, y, right, h);
		m_unified.ShowWindow(SW_SHOW);
	}
	else
	{
		m_unified.ShowWindow(SW_HIDE);
		const int gap = (std::max)(1, static_cast<int>(2 * k));
		const int w = (right - gap) / 2;
		m_left.MoveWindow(0, y, w, h);
		m_right.MoveWindow(w + gap, y, right - w - gap, h);
		m_left.ShowWindow(SW_SHOW);
		m_right.ShowWindow(SW_SHOW);
	}
	Invalidate(FALSE);
}

COLORREF CTextCompareView::EditorBack() const
{
	CEditorCtrl& pane = const_cast<CTextCompareView*>(this)->m_left;
	return pane.GetSafeHwnd() ? static_cast<COLORREF>(pane.DoCommand(SCI_STYLEGETBACK, STYLE_DEFAULT)) : RGB(255, 255, 255);
}

COLORREF CTextCompareView::EditorFore() const
{
	CEditorCtrl& pane = const_cast<CTextCompareView*>(this)->m_left;
	return pane.GetSafeHwnd() ? static_cast<COLORREF>(pane.DoCommand(SCI_STYLEGETFORE, STYLE_DEFAULT)) : RGB(0, 0, 0);
}

CString CTextCompareView::HeaderText(int nSide) const
{
	const CTextCompareDoc* pDoc = GetCompareDocument();
	if (!pDoc) return CString();
	const TextCompare::Source& src = nSide == 0 ? pDoc->Original() : pDoc->Modified();
	const TextCompare::Snapshot& snap = nSide == 0 ? m_snapA : m_snapB;
	CString s = (nSide == 0 ? Loc::T("compare.original", L"Original: ") : Loc::T("compare.modified", L"Modified: ")) + src.DisplayName();
	if (!src.strLabel.IsEmpty()) s += _T(" ") + src.strLabel;
	if (snap.text)
	{
		CString info;
		info.Format(_T("   \x00B7   %s   \x00B7   %s   \x00B7   %s"), snap.strEncoding.IsEmpty() ? _T("UTF-8") : (LPCTSTR)snap.strEncoding,
			(LPCTSTR)EolName(*snap.text), (LPCTSTR)Loc::F("compare.line_count", L"{1} {1|line|lines}", snap.text->LineCount()));
		s += info;
	}
	if (!src.strPath.IsEmpty())
	{
		CString folder = src.strPath;
		::PathRemoveFileSpec(folder.GetBuffer());
		folder.ReleaseBuffer();
		s += _T("   \x00B7   ") + folder;
	}
	return s;
}

void CTextCompareView::PaintChrome(CDC& paint)
{
	CRect rc;
	GetClientRect(&rc);
	const COLORREF back = EditorBack(), fore = EditorFore();
	CFont* pOld = paint.SelectObject(&m_fontHeader);
	paint.SetBkMode(TRANSPARENT);
	CClientDC dcScale(this);
	const float k = dcScale.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	const int pad = static_cast<int>(8 * k);
	if (!m_rcBanner.IsRectEmpty())
	{
		const bool dark = IsDark();
		COLORREF bb = dark ? RGB(38, 58, 84) : RGB(225, 238, 252), bt = dark ? RGB(220, 232, 245) : RGB(20, 50, 90);
		if (m_nBannerKind == 2) { bb = dark ? RGB(82, 66, 20) : RGB(255, 243, 205); bt = dark ? RGB(250, 230, 170) : RGB(102, 77, 3); }
		if (m_nBannerKind == 3) { bb = dark ? RGB(90, 30, 30) : RGB(253, 226, 226); bt = dark ? RGB(255, 210, 210) : RGB(130, 20, 20); }
		paint.FillSolidRect(&m_rcBanner, bb);
		paint.SetTextColor(bt);
		CRect r = m_rcBanner;
		r.DeflateRect(pad, 0);
		paint.DrawText(m_strBanner, &r, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
	}
	paint.FillSolidRect(&m_rcHeader, Mix(back, fore, 6));
	paint.FillSolidRect(m_rcHeader.left, m_rcHeader.bottom - 1, m_rcHeader.Width(), 1, Mix(back, fore, 14));
	paint.SetTextColor(Mix(fore, back, 15));
	CRect header = m_rcHeader;
	header.DeflateRect(pad, 0);
	if (m_layout == Layout::Unified)
	{
		paint.DrawText(HeaderText(0) + _T("      \x2192      ") + HeaderText(1), &header, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
	}
	else
	{
		CRect l, r;
		m_left.GetWindowRect(&l);
		m_right.GetWindowRect(&r);
		ScreenToClient(&l);
		ScreenToClient(&r);
		CRect a(l.left + pad, header.top, l.right - pad, header.bottom), b(r.left + pad, header.top, r.right - pad, header.bottom);
		paint.DrawText(HeaderText(0), &a, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
		paint.DrawText(HeaderText(1), &b, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
		paint.FillSolidRect(l.right, m_rcHeader.top, r.left - l.right, rc.bottom - m_rcHeader.top, Mix(back, fore, 14));
	}
	paint.SelectObject(pOld);
}

void CTextCompareView::SetBanner(int nKind, const CString& strText)
{
	if (nKind == m_nBannerKind && strText == m_strBanner) return;
	const bool bRelayout = (nKind != 0) != (m_nBannerKind != 0);
	m_nBannerKind = nKind;
	m_strBanner = strText;
	if (bRelayout) RecalcLayout();
	else InvalidateRect(&m_rcBanner, FALSE);
}

// --------------------------------------------------------------------------------------------- comparison

void CTextCompareView::Refresh(bool bReloadSources)
{
	StartJob(bReloadSources);
}

void CTextCompareView::StartJob(bool bReload)
{
	CTextCompareDoc* pDoc = GetCompareDocument();
	if (!pDoc) return;
	CancelJob();
	auto job = std::make_shared<Job>();
	job->hWnd = m_hWnd;
	job->generation = ++m_nGeneration;
	job->srcA = pDoc->Original();
	job->srcB = pDoc->Modified();
	job->options = pDoc->Options();
	job->algorithm = TextCompare::CurrentAlgorithm();
	job->inlineMode = m_inlineMode;
	job->limits = TextCompare::CurrentLimits();
	job->maxBytes = TextCompare::MaxFileBytes();
	auto prepare = [&](TextCompare::Source& src, const TextCompare::Snapshot& old, TextCompare::Snapshot& snap)
	{
		if (!bReload && old.text) { snap = old; return; }
		if (src.kind == TextCompare::Source::Kind::Document)
		{
			if (src.pDoc && TextCompare::IsAliveEditorDocument(src.pDoc)) snap = TextCompare::TakeDocumentSnapshot(src.pDoc);
			else if (old.text) snap = old;                          // an unsaved document that was closed: its last text
			return;
		}
		// a file: read by the worker
	};
	prepare(job->srcA, m_snapA, job->snapA);
	prepare(job->srcB, m_snapB, job->snapB);
	if ((job->srcA.kind == TextCompare::Source::Kind::Document && !job->snapA.text) || (job->srcB.kind == TextCompare::Source::Kind::Document && !job->snapB.text))
	{
		m_strError = Loc::T("compare.a_document_of_this_comparison_is_no_longer", L"A document of this comparison is no longer open and its text is not available.");
		SetBanner(3, m_strError);
		return;
	}
	m_job = job;
	m_bCancelled = false;
	m_threads.emplace_back(RunJob, job);
	m_finished.push_back(job);
	SetTimer(TIMER_BUSY, 250, nullptr);
	RefreshStatus();
	m_toolbar.Invalidate(FALSE);
}

void CTextCompareView::CancelJob()
{
	if (m_job) m_job->cancel = true;
	m_job.reset();
	KillTimer(TIMER_BUSY);
}

void CTextCompareView::JoinFinishedThreads(bool bAll)
{
	for (size_t i = 0; i < m_threads.size();)
	{
		if (bAll || (i < m_finished.size() && m_finished[i]->done))
		{
			if (bAll && i < m_finished.size()) m_finished[i]->cancel = true;
			if (m_threads[i].joinable()) m_threads[i].join();
			m_threads.erase(m_threads.begin() + static_cast<std::ptrdiff_t>(i));
			if (i < m_finished.size()) m_finished.erase(m_finished.begin() + static_cast<std::ptrdiff_t>(i));
		}
		else ++i;
	}
}

LRESULT CTextCompareView::OnCompareDone(WPARAM wParam, LPARAM)
{
	if (m_job && m_job->generation == static_cast<unsigned>(wParam) && m_job->done)
	{
		std::shared_ptr<Job> job = m_job;
		m_job.reset();
		KillTimer(TIMER_BUSY);
		ApplyResult(*job);
	}
	JoinFinishedThreads(false);
	return 0;
}

void CTextCompareView::ApplyResult(Job& job)
{
	const auto t0 = std::chrono::steady_clock::now();
	CTextCompareDoc* pDoc = GetCompareDocument();
	if (!job.error.IsEmpty() || !job.result)
	{
		m_strError = job.error.IsEmpty() ? CString(Loc::T("compare.the_comparison_could_not_be_made", L"The comparison could not be made.")) : job.error;
		m_result.reset();
		m_rows.clear();
		m_display.clear();
		for (CEditorCtrl* p : { &m_left, &m_right, &m_unified })
		{
			p->DoCommand(SCI_SETREADONLY, 0);
			p->DoCommand(SCI_CLEARALL);
			p->DoCommand(SCI_SETREADONLY, 1);
		}
		SetBanner(3, m_strError);
		RefreshStatus();
		m_overview.Invalidate(FALSE);
		Invalidate(FALSE);
		Log::Write(Log::Level::Warning, Log::Component::Editor, _T("Text Compare: ") + m_strError);
		return;
	}
	m_strError.Empty();
	const bool bFirst = !m_result;
	const bool bNewA = job.snapA.text != m_snapA.text, bNewB = job.snapB.text != m_snapB.text;
	const bool bSwapped = !bNewA && !bNewB ? false : (job.snapA.text == m_snapB.text && job.snapB.text == m_snapA.text);
	m_snapA = job.snapA;
	m_snapB = job.snapB;
	m_result = std::move(job.result);
	m_resultOptions = job.options;
	m_dLoadMs = job.loadMs;
	m_dCompareMs = m_result->milliseconds;
	m_bOutdated = false;
	if (pDoc && (bNewA || bNewB || bSwapped || bFirst))
	{
		SetupSourceControl(m_srcA, m_snapA, pDoc->Original());
		SetupSourceControl(m_srcB, m_snapB, pDoc->Modified());
		m_bSameLanguage = m_srcA.GetLexerName() == m_srcB.GetLexerName();
		SetupPaneStyles(m_left, 0);
		SetupPaneStyles(m_right, 1);
		SetupPaneStyles(m_unified, 2);
	}
	m_matches.clear();
	m_nMatch = -1;
	BuildRows();
	m_expanded.clear();
	BuildDisplay();
	if (bFirst && !m_result->changes.empty()) GoToChange(0);
	else if (m_nCurrent >= static_cast<int>(m_result->changes.size())) m_nCurrent = -1;
	if (!m_strFind.IsEmpty() && m_bFindBar) Find(m_strFind, m_bFindCase, m_bFindWord, m_bFindRegex, m_nFindScope, 2);
	m_dDisplayMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

	// what the banner says about the result
	const Stats& st = m_result->stats;
	CString banner;
	int kind = 0;
	auto encodingOnly = [&]() { return m_snapA.strEncoding != m_snapB.strEncoding && !m_snapA.strEncoding.IsEmpty() && !m_snapB.strEncoding.IsEmpty(); };
	if (st.identicalText)
	{
		kind = 1;
		banner = encodingOnly() ? Loc::F("compare.the_texts_are_identical_the_files_differ_only", L"The texts are identical. The files differ only in encoding: {1} and {2}.", m_snapA.strEncoding, m_snapB.strEncoding)
			: CString(Loc::T("compare.the_texts_are_identical", L"The texts are identical."));
	}
	else if (m_result->changes.empty())
	{
		kind = 1;
		banner = Loc::T("compare.no_differences_under_the_current_options_the", L"No differences under the current options: the texts are equivalent, not identical (Options shows what is ignored).");
	}
	else if (st.onlyLineEndings)
	{
		kind = 1;
		if (EolName(*m_snapA.text) == EolName(*m_snapB.text))
			banner = Loc::T("compare.only_the_newline_at_the_end_of_the_file", L"Only the newline at the end of the file differs. Options > Ignore Line Endings hides it.");
		else banner = Loc::F("compare.only_line_endings_differ_and_options_ignore", L"Only line endings differ ({1} and {2}). Options > Ignore Line Endings hides them.", EolName(*m_snapA.text), EolName(*m_snapB.text));
	}
	else if (!m_resultOptions.ignoreLineEndings && EolName(*m_snapA.text) != EolName(*m_snapB.text)
		&& (m_snapA.text->CountCRLF() + m_snapA.text->CountCR()) != (m_snapB.text->CountCRLF() + m_snapB.text->CountCR()))
	{
		kind = 1;
		banner = Loc::F("compare.the_files_use_different_line_endings_and_so", L"The files use different line endings ({1} and {2}), so lines with the same text are shown as changed. Options > Ignore Line Endings compares the text only.", EolName(*m_snapA.text), EolName(*m_snapB.text));
	}
	if (st.simplifiedRegions)
	{
		kind = 2;
		CString s;
		s = Loc::F("compare.simplified", L"{1} {1|region is|regions are} too different to align line by line and {1|is|are} shown as replaced ({2} {2|line|lines}).", st.simplifiedRegions, st.simplifiedLines);
		banner = banner.IsEmpty() ? s : banner + _T("  ") + s;
	}
	if (!m_strSourceNote.IsEmpty()) { kind = (std::max)(kind, 2); banner = banner.IsEmpty() ? m_strSourceNote : m_strSourceNote + _T("  ") + banner; }
	SetBanner(kind, banner);
	RefreshStatus();
	m_toolbar.Relayout();
	Invalidate(FALSE);
	CString log;
	log = Loc::F("compare.text_compare_lines_differences_read_ms", L"Text Compare: {1} + {2} lines, {3} differences, read {4} ms, compared {5} ms, shown {6} ms", st.linesA, st.linesB, st.changes, Loc::Decimal(m_dLoadMs, 0), Loc::Decimal(m_dCompareMs, 0), Loc::Decimal(m_dDisplayMs, 0));
	Log::Write(Log::Level::Debug, Log::Component::Editor, log);
}

// ------------------------------------------------------------------------------------------------ display

void CTextCompareView::SetupSourceControl(CEditorCtrl& ctrl, const TextCompare::Snapshot& snap, const TextCompare::Source& source)
{
	ctrl.DoCommand(SCI_SETREADONLY, 0);
	ctrl.DoCommand(SCI_CLEARALL);
	if (snap.text && !snap.text->Utf8().empty()) ctrl.DoCommand(SCI_APPENDTEXT, snap.text->Utf8().size(), reinterpret_cast<LPARAM>(snap.text->Utf8().data()));
	ctrl.DoCommand(SCI_SETREADONLY, 1);
	const ULONGLONG threshold = static_cast<ULONGLONG>((std::max)(1, AppSettingMgr.m_nLargeFileThresholdMB)) * 1024 * 1024;
	const bool bSyntax = AppSettingMgr.m_bCompareSyntax && snap.text && snap.text->Utf8().size() < threshold;
	ctrl.SetLargeFileMode(!bSyntax);
	if (bSyntax && snap.bUserLexer && !snap.strLexer.IsEmpty()) ctrl.EnableUserLexer(snap.strLexer);
	else
	{
		ctrl.DisableUserLexer();
		ctrl.DetectFileLexer(source.strPath);
	}
	CLanguageDatabase database;
	ctrl.InitilizeSetting(&database);
	ctrl.DoCommand(SCI_SETREADONLY, 1);
	ctrl.DoCommand(SCI_SETUNDOCOLLECTION, 0);
	ctrl.DoCommand(SCI_SETCODEPAGE, SC_CP_UTF8);
}

void CTextCompareView::SetupPaneStyles(CEditorCtrl& pane, int nSide)
{
	CEditorCtrl& src = nSide == 0 ? m_srcA : m_srcB;
	const TextCompare::Snapshot& snap = nSide == 0 ? m_snapA : m_snapB;
	const CTextCompareDoc* pDoc = GetCompareDocument();
	pane.SetLargeFileMode(src.IsLargeFileMode());
	if (src.IsUserLanguageMode()) pane.EnableUserLexer(snap.strLexer);
	else
	{
		pane.DisableUserLexer();
		pane.DetectFileLexer(pDoc ? (nSide == 0 ? pDoc->Original().strPath : pDoc->Modified().strPath) : CString());
	}
	CLanguageDatabase database;
	pane.InitilizeSetting(&database);
	pane.DoCommand(SCI_SETILEXER, 0, 0);   // container lexing: the styles come from the source controls
	pane.DoCommand(SCI_SETCODEPAGE, SC_CP_UTF8);
	pane.DoCommand(SCI_SETREADONLY, 1);
	pane.DoCommand(SCI_SETUNDOCOLLECTION, 0);
	pane.DoCommand(SCI_SETMODEVENTMASK, 0);
	pane.DoCommand(SCI_SETWRAPMODE, SC_WRAP_NONE);   // rows of both sides stay aligned
	pane.DoCommand(SCI_SETSCROLLWIDTHTRACKING, 1);
	pane.DoCommand(SCI_SETSCROLLWIDTH, 1);
	pane.DoCommand(SCI_SETCARETLINEVISIBLE, 1);
	pane.DoCommand(SCI_SETCARETLINEFRAME, 1);         // a frame: the difference colors stay visible
	pane.DoCommand(SCI_SETCARETLINEVISIBLEALWAYS, 1);
	pane.DoCommand(SCI_SETFOLDFLAGS, 0);
	pane.DoCommand(SCI_SETINDENTATIONGUIDES, SC_IV_NONE);
	pane.DoCommand(SCI_EOLANNOTATIONSETVISIBLE, EOLANNOTATION_BOXED);
	for (int m = 0; m < 5; ++m) { pane.DoCommand(SCI_SETMARGINWIDTHN, m, 0); pane.DoCommand(SCI_SETMARGINSENSITIVEN, m, 0); }
	pane.DoCommand(SCI_SETMARGINTYPEN, 0, SC_MARGIN_RTEXT);
	pane.DoCommand(SCI_SETMARGINMASKN, 0, 0);
	pane.DoCommand(SCI_SETMARGINSENSITIVEN, 0, 1);
	pane.DoCommand(SCI_SETMARGINTYPEN, 1, SC_MARGIN_SYMBOL);
	pane.DoCommand(SCI_SETMARGINMASKN, 1, (1 << MK_PLUS) | (1 << MK_MINUS) | (1 << MK_CURRENT));
	pane.DoCommand(SCI_SETMARGINSENSITIVEN, 1, 1);
	CClientDC dc(this);
	const float k = dc.GetDeviceCaps(LOGPIXELSX) / 96.0f;
	pane.DoCommand(SCI_SETMARGINWIDTHN, 1, static_cast<int>(16 * k));
	pane.DoCommand(SCI_SETMARGINLEFT, 0, static_cast<int>(2 * k));
	ApplyThemeColors();
}

void CTextCompareView::ApplyThemeColors()
{
	if (!m_left.GetSafeHwnd()) return;
	const COLORREF back = EditorBack(), fore = EditorFore();
	const bool dark = Luminance(back) < 128;
	const COLORREF green = dark ? RGB(70, 190, 90) : RGB(60, 175, 85), red = dark ? RGB(230, 80, 80) : RGB(225, 75, 75);
	const COLORREF accent = dark ? RGB(90, 150, 230) : RGB(40, 110, 200);
	const COLORREF addLine = Mix(back, green, dark ? 20 : 16), addStrong = Mix(back, green, dark ? 48 : 40);
	const COLORREF delLine = Mix(back, red, dark ? 20 : 14), delStrong = Mix(back, red, dark ? 50 : 36);
	for (CEditorCtrl* p : { &m_left, &m_right, &m_unified })
	{
		CEditorCtrl& pane = *p;
		auto background = [&](int marker, COLORREF c) { pane.DoCommand(SCI_MARKERDEFINE, marker, SC_MARK_BACKGROUND); pane.DoCommand(SCI_MARKERSETBACK, marker, c); };
		background(MK_ADD, addLine);
		background(MK_DEL, delLine);
		background(MK_PLACEHOLDER, Mix(back, fore, dark ? 7 : 5));
		background(MK_GAP, Mix(back, accent, 12));
		background(MK_HUNK, Mix(back, accent, 18));
		pane.DoCommand(SCI_MARKERDEFINE, MK_PLUS, SC_MARK_CHARACTER + '+');
		pane.DoCommand(SCI_MARKERSETFORE, MK_PLUS, dark ? RGB(110, 210, 120) : RGB(20, 130, 50));
		pane.DoCommand(SCI_MARKERSETBACK, MK_PLUS, addLine);
		pane.DoCommand(SCI_MARKERDEFINE, MK_MINUS, SC_MARK_CHARACTER + 0x2212);   // minus sign
		pane.DoCommand(SCI_MARKERSETFORE, MK_MINUS, dark ? RGB(240, 120, 120) : RGB(170, 30, 30));
		pane.DoCommand(SCI_MARKERSETBACK, MK_MINUS, delLine);
		pane.DoCommand(SCI_MARKERDEFINE, MK_CURRENT, SC_MARK_LEFTRECT);
		pane.DoCommand(SCI_MARKERSETBACK, MK_CURRENT, accent);
		pane.DoCommand(SCI_MARKERSETFORE, MK_CURRENT, accent);
		auto indicator = [&](int ind, int style, COLORREF c, int alpha, int outline)
		{
			pane.DoCommand(SCI_INDICSETSTYLE, ind, style);
			pane.DoCommand(SCI_INDICSETFORE, ind, c);
			pane.DoCommand(SCI_INDICSETALPHA, ind, alpha);
			pane.DoCommand(SCI_INDICSETOUTLINEALPHA, ind, outline);
			pane.DoCommand(SCI_INDICSETUNDER, ind, 1);
		};
		indicator(IND_DEL_INLINE, INDIC_FULLBOX, delStrong, 255, 0);
		indicator(IND_ADD_INLINE, INDIC_FULLBOX, addStrong, 255, 0);
		indicator(IND_FIND, INDIC_ROUNDBOX, dark ? RGB(200, 150, 40) : RGB(250, 190, 60), 110, 220);
		indicator(IND_FIND_CURRENT, INDIC_ROUNDBOX, dark ? RGB(255, 170, 30) : RGB(240, 140, 0), 200, 255);
		pane.DoCommand(SCI_STYLESETFORE, STYLE_GAP, Mix(fore, back, 35));
		pane.DoCommand(SCI_STYLESETBACK, STYLE_GAP, Mix(back, accent, 12));
		pane.DoCommand(SCI_STYLESETITALIC, STYLE_GAP, 1);
		pane.DoCommand(SCI_STYLESETEOLFILLED, STYLE_GAP, 1);
		pane.DoCommand(SCI_STYLESETFORE, STYLE_HUNK, Mix(accent, fore, 25));
		pane.DoCommand(SCI_STYLESETBACK, STYLE_HUNK, Mix(back, accent, 18));
		pane.DoCommand(SCI_STYLESETEOLFILLED, STYLE_HUNK, 1);
		pane.DoCommand(SCI_STYLESETFORE, STYLE_EOL_NOTE, Mix(fore, back, 30));
		pane.DoCommand(SCI_STYLESETBACK, STYLE_EOL_NOTE, Mix(back, fore, 8));
		pane.DoCommand(SCI_STYLESETITALIC, STYLE_EOL_NOTE, 1);
	}
	m_overview.Invalidate(FALSE);
	Invalidate(FALSE);
}

void CTextCompareView::BuildRows()
{
	m_rows = m_layout == Layout::Unified ? UnifiedRows(*m_result) : SideBySideRows(*m_result);
	m_changeFirstRow.assign(m_result->changes.size(), 0);
	std::vector<bool> seen(m_result->changes.size(), false);
	m_rowOfA.assign(m_snapA.text ? m_snapA.text->LineCount() : 0, 0);
	m_rowOfB.assign(m_snapB.text ? m_snapB.text->LineCount() : 0, 0);
	for (uint32_t r = 0; r < m_rows.size(); ++r)
	{
		const Row& row = m_rows[r];
		if (row.change != NONE && row.change < seen.size() && !seen[row.change]) { seen[row.change] = true; m_changeFirstRow[row.change] = r; }
		if (row.a != NONE && row.a < m_rowOfA.size()) m_rowOfA[row.a] = r;
		if (row.b != NONE && row.b < m_rowOfB.size()) m_rowOfB[row.b] = r;
	}
}

bool CTextCompareView::SourceLineOf(int nSide, int nLine, int& srcSide, uint32_t& srcLine) const
{
	if (nLine < 0 || static_cast<size_t>(nLine) >= m_display.size()) return false;
	const DisplayRow& d = m_display[nLine];
	if (d.kind != ROW_SOURCE) return false;
	const Row& row = m_rows[d.index];
	if (nSide == 0) { if (row.a == NONE) return false; srcSide = 0; srcLine = row.a; return true; }
	if (nSide == 1) { if (row.b == NONE) return false; srcSide = 1; srcLine = row.b; return true; }
	if (row.b != NONE) { srcSide = 1; srcLine = row.b; return true; }
	if (row.a != NONE) { srcSide = 0; srcLine = row.a; return true; }
	return false;
}

int CTextCompareView::DisplayLineOfRow(uint32_t row) const
{
	return row < m_rowToDisplay.size() ? m_rowToDisplay[row] : -1;
}

int CTextCompareView::DisplayLineOfSource(int srcSide, uint32_t line) const
{
	const std::vector<uint32_t>& map = srcSide == 0 ? m_rowOfA : m_rowOfB;
	return line < map.size() ? DisplayLineOfRow(map[line]) : -1;
}

void CTextCompareView::BuildDisplay(int nKeepRow)
{
	if (!m_result) return;
	const auto tBuild = std::chrono::steady_clock::now();
	// what stays in place: the source line at the top of the pane, and the caret
	const int nPane = FocusedPane();
	CEditorCtrl& active = *Pane(nPane);
	int anchorSide = -1, caretSide = -1;
	uint32_t anchorLine = 0, caretLine = 0;
	int anchorOffset = 0;
	if (!m_display.empty() && active.GetSafeHwnd())
	{
		const int first = static_cast<int>(active.DoCommand(SCI_GETFIRSTVISIBLELINE));
		const int caret = static_cast<int>(active.DoCommand(SCI_LINEFROMPOSITION, active.DoCommand(SCI_GETCURRENTPOS)));
		for (int l = first; l < static_cast<int>(m_display.size()) && l < first + 200; ++l)
		{
			int side; uint32_t line;
			if (SourceLineOf(nPane, l, side, line) || SourceLineOf(nPane == 2 ? 2 : 1 - nPane, l, side, line)) { anchorSide = side; anchorLine = line; anchorOffset = l - first; break; }
		}
		int side; uint32_t line;
		if (SourceLineOf(nPane, caret, side, line) || SourceLineOf(nPane == 2 ? 2 : 1 - nPane, caret, side, line)) { caretSide = side; caretLine = line; }
	}
	if (nKeepRow >= 0 && static_cast<size_t>(nKeepRow) < m_rows.size())
	{
		const Row& row = m_rows[nKeepRow];
		if (row.b != NONE) { caretSide = 1; caretLine = row.b; }
		else if (row.a != NONE) { caretSide = 0; caretLine = row.a; }
	}

	m_display.clear();
	m_gaps.clear();
	m_hunks.clear();
	m_rowToDisplay.assign(m_rows.size(), -1);
	auto addRows = [&](size_t s, size_t e)
	{
		for (size_t r = s; r < e; ++r) { m_rowToDisplay[r] = static_cast<int>(m_display.size()); m_display.push_back({ ROW_SOURCE, static_cast<uint32_t>(r) }); }
	};
	const bool bAll = m_collapse == Collapse::All || m_bExpandAll || m_result->changes.empty();
	if (bAll) addRows(0, m_rows.size());
	else
	{
		const size_t ctx = m_collapse == Collapse::Changes ? 0 : static_cast<size_t>(m_nContext);
		const auto ranges = ContextRanges(m_rows, ctx);
		size_t pos = 0;
		auto gap = [&](size_t s, size_t e)
		{
			if (e <= s) return;
			if (e - s <= 1 || m_expanded.count(static_cast<uint32_t>(s))) { addRows(s, e); return; }
			m_gaps.push_back({ static_cast<uint32_t>(s), static_cast<uint32_t>(e) });
			m_display.push_back({ ROW_GAP, static_cast<uint32_t>(m_gaps.size() - 1) });
		};
		for (const auto& range : ranges)
		{
			gap(pos, range.first);
			addRows(range.first, range.second);
			pos = range.second;
		}
		gap(pos, m_rows.size());
		// unified: a hunk header above each block of lines shown together (between collapsed sections)
		if (m_layout == Layout::Unified)
		{
			std::vector<DisplayRow> withHunks;
			withHunks.reserve(m_display.size() + m_gaps.size() + 2);
			for (size_t i = 0; i < m_display.size(); ++i)
			{
				if (m_display[i].kind == ROW_SOURCE && (i == 0 || m_display[i - 1].kind != ROW_SOURCE))
				{
					size_t j = i;
					while (j < m_display.size() && m_display[j].kind == ROW_SOURCE) ++j;
					m_hunks.push_back({ m_display[i].index, m_display[j - 1].index + 1 });
					withHunks.push_back({ ROW_HUNK, static_cast<uint32_t>(m_hunks.size() - 1) });
				}
				withHunks.push_back(m_display[i]);
			}
			m_display.swap(withHunks);
			for (size_t i = 0; i < m_display.size(); ++i) if (m_display[i].kind == ROW_SOURCE) m_rowToDisplay[m_display[i].index] = static_cast<int>(i);
		}
	}

	if (m_layout == Layout::Unified) FillPane(m_unified, 2);
	else
	{
		FillPane(m_left, 0);
		FillPane(m_right, 1);
	}
	UpdateCurrentMarker();
	ApplyFindIndicators();

	// back to the same place
	auto lineOf = [&](int side, uint32_t line) -> int
	{
		int l = DisplayLineOfSource(side, line);
		if (l >= 0) return l;
		// hidden: the gap that holds it
		const uint32_t row = (side == 0 ? m_rowOfA : m_rowOfB)[line];
		for (size_t i = 0; i < m_display.size(); ++i)
			if (m_display[i].kind == ROW_GAP && m_gaps[m_display[i].index].first <= row && row < m_gaps[m_display[i].index].last) return static_cast<int>(i);
		return 0;
	};
	CEditorCtrl& pane = m_layout == Layout::Unified ? m_unified : (nPane == 1 ? m_right : m_left);
	if (caretSide >= 0 && (caretSide == 0 ? m_rowOfA.size() : m_rowOfB.size()) > caretLine)
	{
		const int l = lineOf(caretSide, caretLine);
		pane.DoCommand(SCI_SETEMPTYSELECTION, pane.DoCommand(SCI_POSITIONFROMLINE, l));
	}
	if (anchorSide >= 0 && (anchorSide == 0 ? m_rowOfA.size() : m_rowOfB.size()) > anchorLine)
	{
		const int l = lineOf(anchorSide, anchorLine);
		pane.DoCommand(SCI_SETFIRSTVISIBLELINE, (std::max)(0, l - anchorOffset));
	}
	SyncScroll(m_layout == Layout::Unified ? 2 : (nPane == 1 ? 1 : 0));
	m_overview.Invalidate(FALSE);
	RefreshStatus();
	m_dBuildMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - tBuild).count();
}

void CTextCompareView::FillPane(CEditorCtrl& pane, int nSide)
{
	if (!pane.GetSafeHwnd()) return;
	const Text* A = m_snapA.text.get();
	const Text* B = m_snapB.text.get();
	std::string text;
	size_t bytes = 0;
	for (const DisplayRow& d : m_display) if (d.kind == ROW_SOURCE)
	{
		const Row& row = m_rows[d.index];
		if (nSide != 1 && row.a != NONE && (nSide == 0 || row.b == NONE)) bytes += A->Line(row.a).n;
		else if (row.b != NONE && nSide != 0) bytes += B->Line(row.b).n;
	}
	text.reserve(bytes + m_display.size() * 2 + 64);
	for (size_t i = 0; i < m_display.size(); ++i)
	{
		if (i) text += '\n';
		const DisplayRow& d = m_display[i];
		if (d.kind == ROW_SOURCE)
		{
			int side; uint32_t line;
			if (SourceLineOf(nSide, static_cast<int>(i), side, line))
			{
				const Span s = (side == 0 ? A : B)->Line(line);
				text.append(s.p, s.n);
			}
		}
		else if (d.kind == ROW_GAP)
		{
			const Gap& g = m_gaps[d.index];
			char buffer[160];
			sprintf_s(buffer, "  \xE2\x8B\xAF  %u unchanged line%s  (double-click or Enter to show)", g.last - g.first, g.last - g.first == 1 ? "" : "s");
			text += buffer;
		}
		else
		{
			const Hunk& h = m_hunks[d.index];
			text += HunkHeader(m_rows, h.first, h.last);
		}
	}
	m_bFilling = true;
	pane.DoCommand(SCI_SETREADONLY, 0);
	pane.DoCommand(SCI_CLEARALL);
	pane.DoCommand(SCI_MARGINTEXTCLEARALL);
	pane.DoCommand(SCI_EOLANNOTATIONCLEARALL);
	if (!text.empty()) pane.DoCommand(SCI_APPENDTEXT, text.size(), reinterpret_cast<LPARAM>(text.data()));
	pane.DoCommand(SCI_EMPTYUNDOBUFFER);
	pane.DoCommand(SCI_SETSAVEPOINT);
	pane.DoCommand(SCI_SETREADONLY, 1);
	m_bFilling = false;
	// line numbers: as wide as the largest
	const size_t maxLine = (std::max)(A ? A->LineCount() : 0, B ? B->LineCount() : 0);
	const int digits = (std::max)(3, Digits(maxLine));
	std::string sample(static_cast<size_t>(digits), '9');
	if (nSide == 2) sample = sample + "  " + sample;
	sample = "_" + sample + "_";
	const int width = static_cast<int>(pane.DoCommand(SCI_TEXTWIDTH, STYLE_LINENUMBER, reinterpret_cast<LPARAM>(sample.c_str())));
	pane.DoCommand(SCI_SETMARGINWIDTHN, 0, width);
	m_marginDone[nSide].assign(m_display.size(), 0);
	m_styled[nSide].assign(m_display.size(), 0);
	ApplyMarkers(pane, nSide);
	ApplyInlineIndicators(pane, nSide);
	UpdateMarginText(pane, nSide);
}

void CTextCompareView::ApplyMarkers(CEditorCtrl& pane, int nSide)
{
	const Text* A = m_snapA.text.get();
	const Text* B = m_snapB.text.get();
	for (size_t i = 0; i < m_display.size(); ++i)
	{
		const DisplayRow& d = m_display[i];
		const WPARAM line = static_cast<WPARAM>(i);
		if (d.kind == ROW_GAP) { pane.DoCommand(SCI_MARKERADD, line, MK_GAP); continue; }
		if (d.kind == ROW_HUNK) { pane.DoCommand(SCI_MARKERADD, line, MK_HUNK); continue; }
		const Row& row = m_rows[d.index];
		bool del = false, add = false, placeholder = false;
		if (nSide == 0) { placeholder = row.a == NONE; del = !placeholder && row.ka == Kind::Delete; }
		else if (nSide == 1) { placeholder = row.b == NONE; add = !placeholder && row.kb == Kind::Insert; }
		else
		{
			del = row.b == NONE && row.a != NONE && row.ka == Kind::Delete;
			add = row.a == NONE && row.b != NONE && row.kb == Kind::Insert;
		}
		if (placeholder) pane.DoCommand(SCI_MARKERADD, line, MK_PLACEHOLDER);
		if (del) { pane.DoCommand(SCI_MARKERADD, line, MK_DEL); pane.DoCommand(SCI_MARKERADD, line, MK_MINUS); }
		if (add) { pane.DoCommand(SCI_MARKERADD, line, MK_ADD); pane.DoCommand(SCI_MARKERADD, line, MK_PLUS); }
		// a modified line whose only change is its line ending: say which ending each side has
		if ((del || add) && A && B)
		{
			const uint32_t pi = del ? m_result->pairOfA[row.a] : m_result->pairOfB[row.b];
			if (pi != NONE)
			{
				const Pair& p = m_result->pairs[pi];
				const Span la = A->Line(p.a), lb = B->Line(p.b);
				const Span ea = A->LineEnding(p.a), eb = B->LineEnding(p.b);
				if (la.n == lb.n && memcmp(la.p, lb.p, la.n) == 0 && (ea.n != eb.n || memcmp(ea.p, eb.p, ea.n) != 0))
				{
					const std::string note = ToUtf8(EndingName(del ? ea : eb));
					pane.DoCommand(SCI_EOLANNOTATIONSETTEXT, line, reinterpret_cast<LPARAM>(note.c_str()));
					pane.DoCommand(SCI_EOLANNOTATIONSETSTYLE, line, STYLE_EOL_NOTE);
				}
			}
		}
	}
}

void CTextCompareView::ApplyInlineIndicators(CEditorCtrl& pane, int nSide)
{
	pane.DoCommand(SCI_SETINDICATORCURRENT, IND_DEL_INLINE);
	pane.DoCommand(SCI_INDICATORCLEARRANGE, 0, pane.DoCommand(SCI_GETLENGTH));
	pane.DoCommand(SCI_SETINDICATORCURRENT, IND_ADD_INLINE);
	pane.DoCommand(SCI_INDICATORCLEARRANGE, 0, pane.DoCommand(SCI_GETLENGTH));
	if (m_result->pairs.empty()) return;
	for (size_t i = 0; i < m_display.size(); ++i)
	{
		const DisplayRow& d = m_display[i];
		if (d.kind != ROW_SOURCE) continue;
		const Row& row = m_rows[d.index];
		bool sideA;
		uint32_t pi;
		if (nSide == 0 && row.a != NONE && row.ka == Kind::Delete) { sideA = true; pi = m_result->pairOfA[row.a]; }
		else if (nSide == 1 && row.b != NONE && row.kb == Kind::Insert) { sideA = false; pi = m_result->pairOfB[row.b]; }
		else if (nSide == 2 && row.b == NONE && row.a != NONE && row.ka == Kind::Delete) { sideA = true; pi = m_result->pairOfA[row.a]; }
		else if (nSide == 2 && row.a == NONE && row.b != NONE && row.kb == Kind::Insert) { sideA = false; pi = m_result->pairOfB[row.b]; }
		else continue;
		if (pi == NONE) continue;
		const Pair& p = m_result->pairs[pi];
		if (!p.inlineDone) continue;
		const Sci_Position start = pane.DoCommand(SCI_POSITIONFROMLINE, i);
		pane.DoCommand(SCI_SETINDICATORCURRENT, sideA ? IND_DEL_INLINE : IND_ADD_INLINE);
		const uint32_t first = sideA ? p.aFirst : p.bFirst, count = sideA ? p.aCount : p.bCount;
		for (uint32_t k = 0; k < count; ++k)
		{
			const Range& g = m_result->ranges[first + k];
			if (g.end > g.start) pane.DoCommand(SCI_INDICATORFILLRANGE, start + g.start, g.end - g.start);
		}
	}
}

void CTextCompareView::UpdateMarginText(CEditorCtrl& pane, int nSide)
{
	if (!pane.GetSafeHwnd() || m_display.empty()) return;
	std::vector<uint8_t>& done = m_marginDone[nSide];
	if (done.size() != m_display.size()) done.assign(m_display.size(), 0);
	const int first = static_cast<int>(pane.DoCommand(SCI_GETFIRSTVISIBLELINE));
	const int lines = static_cast<int>(pane.DoCommand(SCI_LINESONSCREEN));
	const int from = (std::max)(0, first - 20), to = (std::min)(static_cast<int>(m_display.size()), first + lines + 40);
	const size_t maxLine = (std::max)(m_snapA.text ? m_snapA.text->LineCount() : 0, m_snapB.text ? m_snapB.text->LineCount() : 0);
	const int digits = (std::max)(3, Digits(maxLine));
	char buffer[64];
	for (int l = from; l < to; ++l)
	{
		if (done[l]) continue;
		done[l] = 1;
		const DisplayRow& d = m_display[l];
		if (d.kind != ROW_SOURCE) continue;
		const Row& row = m_rows[d.index];
		if (nSide == 0) { if (row.a == NONE) continue; sprintf_s(buffer, "%u ", row.a + 1); }
		else if (nSide == 1) { if (row.b == NONE) continue; sprintf_s(buffer, "%u ", row.b + 1); }
		else
		{
			char a[16] = "", b[16] = "";
			if (row.a != NONE) sprintf_s(a, "%u", row.a + 1);
			if (row.b != NONE) sprintf_s(b, "%u", row.b + 1);
			sprintf_s(buffer, "%*s %*s ", digits, a, digits, b);
		}
		pane.DoCommand(SCI_MARGINSETTEXT, l, reinterpret_cast<LPARAM>(buffer));
		pane.DoCommand(SCI_MARGINSETSTYLE, l, STYLE_LINENUMBER);
	}
}

void CTextCompareView::StyleLine(CEditorCtrl& pane, int nSide, int l, std::vector<char>& styled, std::vector<char>& styles)
{
	// styles one display line (the styling position must be at its start)
	const Sci_Position length = pane.DoCommand(SCI_GETLENGTH);
	const Sci_Position start = pane.DoCommand(SCI_POSITIONFROMLINE, l);
	const Sci_Position end = pane.DoCommand(SCI_GETLINEENDPOSITION, l);
	const Sci_Position next = (std::min)(length, static_cast<Sci_Position>(pane.DoCommand(SCI_POSITIONFROMLINE, l + 1)));
	const Sci_Position whole = (std::max)(Sci_Position(0), (next > start ? next : end) - start);
	if (static_cast<size_t>(l) >= m_display.size()) { pane.DoCommand(SCI_SETSTYLING, whole, STYLE_PLAIN); return; }
	if (static_cast<size_t>(l) < m_styled[nSide].size()) m_styled[nSide][l] = 1;
	const DisplayRow& d = m_display[l];
	if (d.kind != ROW_SOURCE) { pane.DoCommand(SCI_SETSTYLING, whole, d.kind == ROW_GAP ? STYLE_GAP : STYLE_HUNK); return; }
	int srcSide; uint32_t srcLine;
	const bool bSource = SourceLineOf(nSide, l, srcSide, srcLine);
	CEditorCtrl& src = srcSide == 0 ? m_srcA : m_srcB;
	const bool bSyntax = bSource && !src.IsLargeFileMode() && (nSide != 2 || srcSide == 1 || m_bSameLanguage);
	const Sci_Position len = end - start;
	if (!bSyntax || len <= 0) { pane.DoCommand(SCI_SETSTYLING, whole, STYLE_PLAIN); return; }
	const Sci_Position sStart = src.DoCommand(SCI_POSITIONFROMLINE, srcLine);
	const Sci_Position sEnd = sStart + len;
	const Sci_Position styledTo = src.DoCommand(SCI_GETENDSTYLED);
	if (styledTo < sEnd) src.DoCommand(SCI_COLOURISE, styledTo, sEnd);
	styled.resize(static_cast<size_t>(len) * 2 + 2);
	Sci_TextRange tr;
	tr.chrg.cpMin = static_cast<Sci_PositionCR>(sStart);
	tr.chrg.cpMax = static_cast<Sci_PositionCR>(sEnd);
	tr.lpstrText = styled.data();
	src.DoCommand(SCI_GETSTYLEDTEXT, 0, reinterpret_cast<LPARAM>(&tr));
	styles.resize(static_cast<size_t>(len));
	for (Sci_Position k = 0; k < len; ++k) styles[static_cast<size_t>(k)] = styled[static_cast<size_t>(k) * 2 + 1];
	pane.DoCommand(SCI_SETSTYLINGEX, len, reinterpret_cast<LPARAM>(styles.data()));
	if (whole > len) pane.DoCommand(SCI_SETSTYLING, whole - len, STYLE_PLAIN);
}

void CTextCompareView::StyleLines(CEditorCtrl& pane, int nSide, Sci_Position endPos)
{
	const Sci_Position startPos = pane.DoCommand(SCI_GETENDSTYLED);
	int line0 = static_cast<int>(pane.DoCommand(SCI_LINEFROMPOSITION, startPos));
	const int line1 = static_cast<int>(pane.DoCommand(SCI_LINEFROMPOSITION, endPos));
	if (m_styled[nSide].size() != m_display.size()) m_styled[nSide].assign(m_display.size(), 0);
	std::vector<char> styled, styles;
	// far above the request (a jump to the end of a large comparison): plain for now, styled when shown (StyleVisible)
	const int bulkEnd = line1 - 500;
	if (bulkEnd > line0)
	{
		const Sci_Position s = pane.DoCommand(SCI_POSITIONFROMLINE, line0), e = pane.DoCommand(SCI_POSITIONFROMLINE, bulkEnd);
		pane.DoCommand(SCI_STARTSTYLING, s);
		pane.DoCommand(SCI_SETSTYLING, e - s, STYLE_PLAIN);
		for (int l = line0; l < bulkEnd && static_cast<size_t>(l) < m_display.size(); ++l)
		{
			m_styled[nSide][l] = 0;
			if (m_display[l].kind != ROW_SOURCE)
			{
				const Sci_Position ls = pane.DoCommand(SCI_POSITIONFROMLINE, l);
				pane.DoCommand(SCI_STARTSTYLING, ls);
				pane.DoCommand(SCI_SETSTYLING, pane.DoCommand(SCI_POSITIONFROMLINE, l + 1) - ls, m_display[l].kind == ROW_GAP ? STYLE_GAP : STYLE_HUNK);
			}
		}
		line0 = bulkEnd;
	}
	pane.DoCommand(SCI_STARTSTYLING, pane.DoCommand(SCI_POSITIONFROMLINE, line0));
	for (int l = line0; l <= line1 && static_cast<size_t>(l) < (std::max)(m_display.size(), static_cast<size_t>(1)); ++l)
		StyleLine(pane, nSide, l, styled, styles);
	// nothing more to style: the end of the request is reached
	if (pane.DoCommand(SCI_GETENDSTYLED) < endPos)
	{
		pane.DoCommand(SCI_STARTSTYLING, pane.DoCommand(SCI_GETENDSTYLED));
		pane.DoCommand(SCI_SETSTYLING, endPos - pane.DoCommand(SCI_GETENDSTYLED), STYLE_PLAIN);
	}
}

void CTextCompareView::StyleVisible(CEditorCtrl& pane, int nSide)
{
	// lines left plain by StyleLines get their syntax colours when they come into view
	if (!pane.GetSafeHwnd() || m_styled[nSide].size() != m_display.size()) return;
	const int first = static_cast<int>(pane.DoCommand(SCI_DOCLINEFROMVISIBLE, pane.DoCommand(SCI_GETFIRSTVISIBLELINE)));
	const int last = (std::min)(static_cast<int>(m_display.size()), first + static_cast<int>(pane.DoCommand(SCI_LINESONSCREEN)) + 2);
	const Sci_Position endStyled = pane.DoCommand(SCI_GETENDSTYLED);
	std::vector<char> styled, styles;
	for (int l = first; l < last; ++l)
	{
		if (m_styled[nSide][l]) continue;
		const Sci_Position start = pane.DoCommand(SCI_POSITIONFROMLINE, l);
		if (start >= endStyled) break;   // not styled yet at all: SCN_STYLENEEDED does it
		pane.DoCommand(SCI_STARTSTYLING, start);
		StyleLine(pane, nSide, l, styled, styles);
	}
	// styling a line moves the styled end back to it: Scintilla asks again for the lines after it on screen, which are
	// styled from their sources by StyleLines (only as far as the screen, so this stays cheap)
}

BOOL CTextCompareView::OnNotify(WPARAM wParam, LPARAM lParam, LRESULT* pResult)
{
	NMHDR* pHdr = reinterpret_cast<NMHDR*>(lParam);
	const UINT id = static_cast<UINT>(pHdr->idFrom);
	if (id == IDC_PANE_LEFT || id == IDC_PANE_RIGHT || id == IDC_PANE_UNIFIED)
	{
		const int nSide = id == IDC_PANE_LEFT ? 0 : (id == IDC_PANE_RIGHT ? 1 : 2);
		CEditorCtrl& pane = *Pane(nSide);
		const SCNotification* scn = reinterpret_cast<const SCNotification*>(lParam);
		switch (pHdr->code)
		{
		case SCN_STYLENEEDED:
			StyleLines(pane, nSide, scn->position);
			return TRUE;
		case SCN_UPDATEUI:
			if (scn->updated & (SC_UPDATE_V_SCROLL | SC_UPDATE_H_SCROLL))
			{
				UpdateMarginText(pane, nSide);
				StyleVisible(pane, nSide);
				if (!m_bSyncing) SyncScroll(nSide);
				m_overview.Invalidate(FALSE);
			}
			if (scn->updated & SC_UPDATE_SELECTION)
			{
				if (::GetFocus() == pane.GetSafeHwnd())
				{
					m_nLastFocusPane = nSide == 2 ? 0 : nSide;
					// the difference at the caret becomes the current one
					const int r = CaretRow();
					if (r >= 0 && m_rows[r].change != NONE && static_cast<int>(m_rows[r].change) != m_nCurrent)
					{
						m_nCurrent = static_cast<int>(m_rows[r].change);
						UpdateCurrentMarker();
						m_overview.Invalidate(FALSE);
					}
					// the other pane follows the caret line
					if (m_layout == Layout::SideBySide && !m_bSyncing)
					{
						CEditorCtrl& other = nSide == 0 ? m_right : m_left;
						const Sci_Position line = pane.DoCommand(SCI_LINEFROMPOSITION, pane.DoCommand(SCI_GETCURRENTPOS));
						if (other.DoCommand(SCI_LINEFROMPOSITION, other.DoCommand(SCI_GETCURRENTPOS)) != line)
						{
							m_bSyncing = true;
							other.DoCommand(SCI_SETEMPTYSELECTION, other.DoCommand(SCI_POSITIONFROMLINE, line));
							SyncScroll(nSide);
							m_bSyncing = false;
						}
					}
				}
				RefreshStatus();
			}
			return TRUE;
		case SCN_ZOOM:
			if (m_layout == Layout::SideBySide && !m_bSyncing)
			{
				m_bSyncing = true;
				(nSide == 0 ? m_right : m_left).DoCommand(SCI_SETZOOM, pane.DoCommand(SCI_GETZOOM));
				m_bSyncing = false;
			}
			return TRUE;
		case SCN_DOUBLECLICK:
			if (scn->line >= 0 && static_cast<size_t>(scn->line) < m_display.size() && m_display[scn->line].kind == ROW_GAP) ExpandAtLine(nSide, static_cast<int>(scn->line));
			return TRUE;
		case SCN_MARGINCLICK:
		{
			const int line = static_cast<int>(pane.DoCommand(SCI_LINEFROMPOSITION, scn->position));
			if (line >= 0 && static_cast<size_t>(line) < m_display.size() && m_display[line].kind == ROW_GAP) ExpandAtLine(nSide, line);
			return TRUE;
		}
		case SCN_MODIFYATTEMPTRO:
			return TRUE;   // read-only: the change was refused
		}
	}
	return CViewBase::OnNotify(wParam, lParam, pResult);
}

void CTextCompareView::SyncScroll(int nFrom)
{
	if (m_layout != Layout::SideBySide || nFrom == 2) { m_overview.Invalidate(FALSE); return; }
	CEditorCtrl& from = nFrom == 0 ? m_left : m_right;
	CEditorCtrl& to = nFrom == 0 ? m_right : m_left;
	if (!from.GetSafeHwnd() || !to.GetSafeHwnd()) return;
	const bool bWas = m_bSyncing;
	m_bSyncing = true;
	const Sci_Position first = from.DoCommand(SCI_GETFIRSTVISIBLELINE);
	if (to.DoCommand(SCI_GETFIRSTVISIBLELINE) != first) to.DoCommand(SCI_SETFIRSTVISIBLELINE, first);
	const Sci_Position x = from.DoCommand(SCI_GETXOFFSET);
	if (to.DoCommand(SCI_GETXOFFSET) != x) to.DoCommand(SCI_SETXOFFSET, x);
	UpdateMarginText(to, nFrom == 0 ? 1 : 0);
	m_bSyncing = bWas;
}

void CTextCompareView::UpdateCurrentMarker()
{
	for (CEditorCtrl* p : { &m_left, &m_right, &m_unified }) if (p->GetSafeHwnd()) p->DoCommand(SCI_MARKERDELETEALL, MK_CURRENT);
	if (!m_result || m_nCurrent < 0 || static_cast<size_t>(m_nCurrent) >= m_result->changes.size()) return;
	const int first = DisplayLineOfRow(m_changeFirstRow[m_nCurrent]);
	if (first < 0) return;
	for (int l = first; static_cast<size_t>(l) < m_display.size(); ++l)
	{
		const DisplayRow& d = m_display[l];
		if (d.kind != ROW_SOURCE || m_rows[d.index].change != static_cast<uint32_t>(m_nCurrent)) break;
		if (m_layout == Layout::Unified) m_unified.DoCommand(SCI_MARKERADD, l, MK_CURRENT);
		else { m_left.DoCommand(SCI_MARKERADD, l, MK_CURRENT); m_right.DoCommand(SCI_MARKERADD, l, MK_CURRENT); }
	}
}

void CTextCompareView::ExpandGap(uint32_t gap, int nKeepRow)
{
	if (gap >= m_gaps.size()) return;
	m_expanded.insert(m_gaps[gap].first);
	BuildDisplay(nKeepRow);
}

void CTextCompareView::ExpandAtLine(int nPane, int nLine)
{
	(void)nPane;
	if (nLine < 0 || static_cast<size_t>(nLine) >= m_display.size() || m_display[nLine].kind != ROW_GAP) return;
	const Gap g = m_gaps[m_display[nLine].index];
	ExpandGap(m_display[nLine].index, static_cast<int>(g.first));
}

void CTextCompareView::SetCollapse(Collapse mode)
{
	m_collapse = mode;
	m_bExpandAll = false;
	m_expanded.clear();
	BuildDisplay();
	m_toolbar.Invalidate(FALSE);
}

void CTextCompareView::SetLayout(Layout layout)
{
	if (layout == m_layout || !m_result) { m_layout = layout; RecalcLayout(); return; }
	// the caret's source line stays the current place
	const int nPane = FocusedPane();
	CEditorCtrl& active = *Pane(nPane);
	int side = -1; uint32_t line = 0;
	{
		const int caret = static_cast<int>(active.DoCommand(SCI_LINEFROMPOSITION, active.DoCommand(SCI_GETCURRENTPOS)));
		if (!SourceLineOf(nPane, caret, side, line)) SourceLineOf(nPane == 2 ? 2 : 1 - nPane, caret, side, line);
	}
	m_layout = layout;
	m_expanded.clear();
	m_display.clear();
	BuildRows();
	RecalcLayout();
	int keep = -1;
	if (side >= 0) keep = static_cast<int>((side == 0 ? m_rowOfA : m_rowOfB)[line]);
	BuildDisplay(keep);
	CEditorCtrl& pane = layout == Layout::Unified ? m_unified : m_left;
	const Sci_Position caretLine = pane.DoCommand(SCI_LINEFROMPOSITION, pane.DoCommand(SCI_GETCURRENTPOS));
	pane.DoCommand(SCI_SETFIRSTVISIBLELINE, (std::max)(Sci_Position(0), caretLine - pane.DoCommand(SCI_LINESONSCREEN) / 3));
	SyncScroll(layout == Layout::Unified ? 2 : 0);
	pane.SetFocus();
	m_toolbar.Invalidate(FALSE);
}

// ------------------------------------------------------------------------------------------- navigation

int CTextCompareView::FocusedPane() const
{
	if (m_layout == Layout::Unified) return 2;
	const HWND hFocus = ::GetFocus();
	if (hFocus == m_right.GetSafeHwnd()) return 1;
	if (hFocus == m_left.GetSafeHwnd()) return 0;
	return m_nLastFocusPane == 1 ? 1 : 0;
}

int CTextCompareView::CaretRow() const
{
	const int nPane = FocusedPane();
	CEditorCtrl& pane = *const_cast<CTextCompareView*>(this)->Pane(nPane);
	if (!pane.GetSafeHwnd()) return -1;
	const int line = static_cast<int>(pane.DoCommand(SCI_LINEFROMPOSITION, pane.DoCommand(SCI_GETCURRENTPOS)));
	if (line < 0 || static_cast<size_t>(line) >= m_display.size() || m_display[line].kind != ROW_SOURCE) return -1;
	return static_cast<int>(m_display[line].index);
}

void CTextCompareView::GoToChange(int nChange)
{
	if (!m_result || nChange < 0 || static_cast<size_t>(nChange) >= m_result->changes.size()) return;
	m_nCurrent = nChange;
	int line = DisplayLineOfRow(m_changeFirstRow[nChange]);
	if (line < 0) { BuildDisplay(static_cast<int>(m_changeFirstRow[nChange])); line = DisplayLineOfRow(m_changeFirstRow[nChange]); }
	if (line < 0) return;
	m_bSyncing = true;
	for (CEditorCtrl* p : { &m_left, &m_right, &m_unified })
	{
		if ((p == &m_unified) != (m_layout == Layout::Unified)) continue;
		const Sci_Position lines = p->DoCommand(SCI_LINESONSCREEN);
		p->DoCommand(SCI_SETFIRSTVISIBLELINE, (std::max)(Sci_Position(0), static_cast<Sci_Position>(line) - lines / 3));
		p->DoCommand(SCI_SETEMPTYSELECTION, p->DoCommand(SCI_POSITIONFROMLINE, line));
	}
	m_bSyncing = false;
	SyncScroll(m_layout == Layout::Unified ? 2 : 0);
	UpdateCurrentMarker();
	m_overview.Invalidate(FALSE);
	RefreshStatus();
}

bool CTextCompareView::GoToLine(int nLine, int nSide)
{
	const Text* t = nSide == 1 ? m_snapA.text.get() : m_snapB.text.get();
	if (!t || nLine < 1 || static_cast<size_t>(nLine) > t->LineCount()) return false;
	const int srcSide = nSide == 1 ? 0 : 1;
	const uint32_t line = static_cast<uint32_t>(nLine - 1);
	int l = DisplayLineOfSource(srcSide, line);
	if (l < 0)
	{
		BuildDisplay(static_cast<int>((srcSide == 0 ? m_rowOfA : m_rowOfB)[line]));
		l = DisplayLineOfSource(srcSide, line);
		if (l < 0)
		{
			const uint32_t row = (srcSide == 0 ? m_rowOfA : m_rowOfB)[line];
			for (size_t g = 0; g < m_gaps.size(); ++g) if (m_gaps[g].first <= row && row < m_gaps[g].last) { ExpandGap(static_cast<uint32_t>(g), static_cast<int>(row)); break; }
			l = DisplayLineOfSource(srcSide, line);
		}
	}
	if (l < 0) return false;
	CEditorCtrl& pane = m_layout == Layout::Unified ? m_unified : (srcSide == 0 ? m_left : m_right);
	pane.DoCommand(SCI_SETFIRSTVISIBLELINE, (std::max)(0, l - static_cast<int>(pane.DoCommand(SCI_LINESONSCREEN)) / 3));
	pane.DoCommand(SCI_SETEMPTYSELECTION, pane.DoCommand(SCI_POSITIONFROMLINE, l));
	pane.SetFocus();
	SyncScroll(m_layout == Layout::Unified ? 2 : srcSide);
	RefreshStatus();
	return true;
}

// ------------------------------------------------------------------------------------------------- find

void CTextCompareView::ShowFindBar(bool bShow, bool bGoTo)
{
	m_bFindBar = bShow;
	if (bShow)
	{
		if (m_findBar.m_bGoTo != bGoTo || bGoTo) m_findBar.SetMode(bGoTo);
		RecalcLayout();
		m_findBar.m_edit.SetFocus();
		m_findBar.m_edit.SetSel(0, -1);
	}
	else
	{
		m_matches.clear();
		m_nMatch = -1;
		ApplyFindIndicators();
		RecalcLayout();
		CEditorCtrl* pPane = Pane(FocusedPane());
		pPane->SetFocus();
	}
}

bool CTextCompareView::Find(const CString& strText, bool bCase, bool bWord, bool bRegex, int nScope, int nDirection)
{
	const bool bNew = nDirection == 0 || nDirection == 2 || strText != m_strFind || bCase != m_bFindCase || bWord != m_bFindWord || bRegex != m_bFindRegex || nScope != m_nFindScope;
	m_strFind = strText;
	m_bFindCase = bCase;
	m_bFindWord = bWord;
	m_bFindRegex = bRegex;
	m_nFindScope = nScope;
	CString status;
	if (bNew)
	{
		const int keep = m_nMatch;
		m_matches.clear();
		m_nMatch = -1;
		if (!strText.IsEmpty() && m_result)
		{
			const std::string needle = ToUtf8(strText);
			const int flags = (bCase ? SCFIND_MATCHCASE : 0) | (bWord ? SCFIND_WHOLEWORD : 0) | (bRegex ? (SCFIND_REGEXP | SCFIND_CXX11REGEX) : 0);
			bool bInvalid = false;
			for (int side = 0; side < 2 && m_matches.size() < MAX_MATCHES; ++side)
			{
				if ((nScope == 1 && side == 1) || (nScope == 2 && side == 0)) continue;
				CEditorCtrl& src = side == 0 ? m_srcA : m_srcB;
				const Sci_Position length = src.DoCommand(SCI_GETLENGTH);
				src.DoCommand(SCI_SETSEARCHFLAGS, flags);
				Sci_Position pos = 0;
				while (pos <= length && m_matches.size() < MAX_MATCHES)
				{
					src.DoCommand(SCI_SETTARGETRANGE, pos, length);
					const Sci_Position found = src.DoCommand(SCI_SEARCHINTARGET, needle.size(), reinterpret_cast<LPARAM>(needle.c_str()));
					if (found == -2) { bInvalid = true; break; }
					if (found < 0) break;
					const Sci_Position end = src.DoCommand(SCI_GETTARGETEND);
					const Sci_Position line = src.DoCommand(SCI_LINEFROMPOSITION, found);
					const Sci_Position lineStart = src.DoCommand(SCI_POSITIONFROMLINE, line);
					const Sci_Position lineEnd = src.DoCommand(SCI_GETLINEENDPOSITION, line);
					// the unified pane shows the modified text of unchanged rows: the same match of the original is not counted twice
					const bool bDuplicate = m_layout == Layout::Unified && side == 0 && static_cast<size_t>(line) < m_rowOfA.size() && m_rows[m_rowOfA[line]].b != NONE;
					if (!bDuplicate && found < lineEnd + 1)
						m_matches.push_back({ side, static_cast<uint32_t>(line), static_cast<uint32_t>(found - lineStart), static_cast<uint32_t>((std::min)(end, lineEnd) - lineStart) });
					pos = end > found ? end : found + 1;
				}
				if (bInvalid) break;
			}
			if (bInvalid) { m_matches.clear(); status = Loc::T("compare.invalid_regular_expression", L"Invalid regular expression"); }
			// in the order of the rows
			auto rowOf = [this](const Match& m) { return (m.side == 0 ? m_rowOfA : m_rowOfB)[m.line]; };
			std::stable_sort(m_matches.begin(), m_matches.end(), [&](const Match& x, const Match& y)
			{
				const uint32_t rx = rowOf(x), ry = rowOf(y);
				if (rx != ry) return rx < ry;
				if (x.side != y.side) return x.side < y.side;
				return x.start < y.start;
			});
		}
		if (!m_matches.empty())
		{
			if (nDirection == 2 && keep >= 0) m_nMatch = (std::min)(keep, static_cast<int>(m_matches.size()) - 1);
			else
			{
				// the first match at or after the caret
				const int caret = CaretRow();
				m_nMatch = 0;
				if (caret >= 0)
					for (size_t i = 0; i < m_matches.size(); ++i)
						if ((m_matches[i].side == 0 ? m_rowOfA : m_rowOfB)[m_matches[i].line] >= static_cast<uint32_t>(caret)) { m_nMatch = static_cast<int>(i); break; }
			}
		}
	}
	else if (!m_matches.empty())
	{
		const int n = static_cast<int>(m_matches.size());
		m_nMatch = nDirection > 0 ? (m_nMatch + 1) % n : (m_nMatch <= 0 ? n - 1 : m_nMatch - 1);
	}
	if (m_nMatch >= 0 && nDirection != 2)
	{
		const Match& m = m_matches[m_nMatch];
		int l = DisplayLineOfSource(m.side, m.line);
		if (l < 0)
		{
			// in a collapsed section: show it
			const uint32_t row = (m.side == 0 ? m_rowOfA : m_rowOfB)[m.line];
			for (size_t g = 0; g < m_gaps.size(); ++g) if (m_gaps[g].first <= row && row < m_gaps[g].last) { ExpandGap(static_cast<uint32_t>(g), static_cast<int>(row)); break; }
			l = DisplayLineOfSource(m.side, m.line);
		}
		if (l >= 0)
		{
			CEditorCtrl& pane = m_layout == Layout::Unified ? m_unified : (m.side == 0 ? m_left : m_right);
			const Sci_Position start = pane.DoCommand(SCI_POSITIONFROMLINE, l) + m.start;
			const Sci_Position lines = pane.DoCommand(SCI_LINESONSCREEN), first = pane.DoCommand(SCI_GETFIRSTVISIBLELINE);
			if (l < first || l >= first + lines) pane.DoCommand(SCI_SETFIRSTVISIBLELINE, (std::max)(Sci_Position(0), static_cast<Sci_Position>(l) - lines / 2));
			pane.DoCommand(SCI_SETSEL, start, start + (m.end - m.start));
			if (m_layout == Layout::SideBySide) m_nLastFocusPane = m.side;
			SyncScroll(m_layout == Layout::Unified ? 2 : m.side);
		}
	}
	ApplyFindIndicators();
	if (status.IsEmpty())
	{
		if (strText.IsEmpty()) status.Empty();
		else if (m_matches.empty()) status = Loc::T("compare.no_results", L"No results");
		else status = Loc::F("common.of", L"{1} of {2}", m_nMatch + 1, std::to_wstring(m_matches.size()) + (m_matches.size() >= MAX_MATCHES ? L"+" : L""));
	}
	if (m_findBar.GetSafeHwnd() && !m_findBar.m_bGoTo) m_findBar.m_status.SetWindowText(status);
	return !m_matches.empty();
}

void CTextCompareView::ApplyFindIndicators()
{
	for (CEditorCtrl* p : { &m_left, &m_right, &m_unified })
	{
		if (!p->GetSafeHwnd()) continue;
		const Sci_Position length = p->DoCommand(SCI_GETLENGTH);
		p->DoCommand(SCI_SETINDICATORCURRENT, IND_FIND);
		p->DoCommand(SCI_INDICATORCLEARRANGE, 0, length);
		p->DoCommand(SCI_SETINDICATORCURRENT, IND_FIND_CURRENT);
		p->DoCommand(SCI_INDICATORCLEARRANGE, 0, length);
	}
	for (size_t i = 0; i < m_matches.size(); ++i)
	{
		const Match& m = m_matches[i];
		const int l = DisplayLineOfSource(m.side, m.line);
		if (l < 0 || m.end <= m.start) continue;
		CEditorCtrl& pane = m_layout == Layout::Unified ? m_unified : (m.side == 0 ? m_left : m_right);
		pane.DoCommand(SCI_SETINDICATORCURRENT, static_cast<int>(i) == m_nMatch ? IND_FIND_CURRENT : IND_FIND);
		pane.DoCommand(SCI_INDICATORFILLRANGE, pane.DoCommand(SCI_POSITIONFROMLINE, l) + m.start, m.end - m.start);
	}
}

// ------------------------------------------------------------------------------------------------- copy

CString CTextCompareView::SelectedTextForCopy(int nPane)
{
	if (nPane < 0) nPane = FocusedPane();
	CEditorCtrl& pane = *Pane(nPane);
	if (!pane.GetSafeHwnd() || !m_result) return CString();
	Sci_Position s = pane.DoCommand(SCI_GETSELECTIONSTART), e = pane.DoCommand(SCI_GETSELECTIONEND);
	const Text* A = m_snapA.text.get();
	const Text* B = m_snapB.text.get();
	std::string out;
	const int l0 = static_cast<int>(pane.DoCommand(SCI_LINEFROMPOSITION, s));
	if (s == e)
	{
		// no selection: the line at the caret (its source text)
		int side; uint32_t line;
		if (SourceLineOf(nPane, l0, side, line)) { const Span t = (side == 0 ? A : B)->Line(line); out.assign(t.p, t.n); out += "\r\n"; }
		return FromUtf8(out);
	}
	const int l1 = static_cast<int>(pane.DoCommand(SCI_LINEFROMPOSITION, e));
	for (int l = l0; l <= l1 && static_cast<size_t>(l) < m_display.size(); ++l)
	{
		const Sci_Position lineStart = pane.DoCommand(SCI_POSITIONFROMLINE, l);
		const Sci_Position lineEnd = pane.DoCommand(SCI_GETLINEENDPOSITION, l);
		const Sci_Position from = l == l0 ? s - lineStart : 0;
		const Sci_Position to = l == l1 ? (std::min)(e, lineEnd) - lineStart : lineEnd - lineStart;
		const bool bWholeEnd = l < l1;                    // the selection goes on past this line
		const DisplayRow& d = m_display[l];
		if (d.kind == ROW_SOURCE)
		{
			int side; uint32_t line;
			if (!SourceLineOf(nPane, l, side, line)) continue;   // a placeholder row: nothing of the sources
			const Span t = (side == 0 ? A : B)->Line(line);
			if (from < static_cast<Sci_Position>(t.n) && to > from) out.append(t.p + from, static_cast<size_t>((std::min)(to, static_cast<Sci_Position>(t.n)) - from));
			if (bWholeEnd) out += "\r\n";
		}
		else if (d.kind == ROW_GAP && (bWholeEnd || (l > l0 && to >= lineEnd - lineStart)))
		{
			// a collapsed section inside the selection: the hidden lines are copied
			const Gap& g = m_gaps[d.index];
			for (uint32_t r = g.first; r < g.last; ++r)
			{
				const Row& row = m_rows[r];
				const bool bA = nPane == 0 || (nPane == 2 && row.b == NONE);
				const uint32_t line = bA ? row.a : row.b;
				if (line == NONE) continue;
				const Span t = (bA ? A : B)->Line(line);
				out.append(t.p, t.n);
				out += "\r\n";
			}
		}
	}
	return FromUtf8(out);
}

void CTextCompareView::CopyText(const CString& strText)
{
	if (strText.IsEmpty()) return;
	TextCompare::CopyToClipboard(m_hWnd, strText);
}

CString CTextCompareView::CopyDifference(bool bAll)
{
	if (!m_result || m_result->changes.empty()) return CString();
	const CTextCompareDoc* pDoc = GetCompareDocument();
	if (!pDoc) return CString();
	auto name = [](const TextCompare::Source& s) { return ToUtf8(s.strPath.IsEmpty() ? s.DisplayName() : s.strPath); };
	size_t first = 0, last = SIZE_MAX;
	if (!bAll)
	{
		int c = m_nCurrent;
		const int r = CaretRow();
		if (r >= 0 && m_rows[r].change != NONE) c = static_cast<int>(m_rows[r].change);
		if (c < 0) return CString();
		first = static_cast<size_t>(c);
		last = first + 1;
	}
	std::string diff = UnifiedDiffText(*m_snapA.text, *m_snapB.text, *m_result, static_cast<size_t>(m_nContext), name(pDoc->Original()), name(pDoc->Modified()), first, last);
	// CR LF for Windows programs
	std::string crlf;
	crlf.reserve(diff.size() + diff.size() / 20);
	for (char ch : diff) { if (ch == '\n') crlf += '\r'; crlf += ch; }
	return FromUtf8(crlf);
}

// ---------------------------------------------------------------------------------------------- commands

bool CTextCompareView::IsCommandEnabled(UINT nID) const
{
	const bool bResult = m_result != nullptr;
	const size_t changes = bResult ? m_result->changes.size() : 0;
	switch (nID)
	{
	case ID_COMPARE_NEXT:
		return changes > 0 && m_nCurrent < static_cast<int>(changes) - 1;
	case ID_COMPARE_PREVIOUS:
		return changes > 0 && m_nCurrent != 0;
	case ID_COMPARE_FIRST:
	case ID_COMPARE_LAST:
		return changes > 0;   // also back to the current difference when the caret moved away
	case ID_COMPARE_EXPAND_SECTION:
	{
		CEditorCtrl& pane = *const_cast<CTextCompareView*>(this)->Pane(FocusedPane());
		const Sci_Position line = pane.GetSafeHwnd() ? pane.DoCommand(SCI_LINEFROMPOSITION, pane.DoCommand(SCI_GETCURRENTPOS)) : -1;
		return line >= 0 && static_cast<size_t>(line) < m_display.size() && m_display[line].kind == ROW_GAP;
	}
	case ID_COMPARE_EXPAND_ALL: return bResult && !m_gaps.empty();
	case ID_COMPARE_COLLAPSE_ALL: return bResult && m_collapse != Collapse::All && (m_bExpandAll || !m_expanded.empty());
	case ID_COMPARE_COPY_DIFF:
	case ID_COMPARE_COPY_ALL_DIFF: return changes > 0;
	case ID_COMPARE_COPY:
	case ID_COMPARE_COPY_LINE:
	case ID_COMPARE_SELECT_ALL:
	case ID_COMPARE_FIND:
	case ID_COMPARE_FIND_NEXT:
	case ID_COMPARE_FIND_PREVIOUS:
	case ID_COMPARE_GOTO_LINE:
	case ID_COMPARE_SUMMARY:
		return bResult;
	case ID_COMPARE_COPY_PATH_ORIGINAL: { const CTextCompareDoc* p = GetCompareDocument(); return p && !p->Original().strPath.IsEmpty(); }
	case ID_COMPARE_COPY_PATH_MODIFIED: { const CTextCompareDoc* p = GetCompareDocument(); return p && !p->Modified().strPath.IsEmpty(); }
	case ID_COMPARE_OPEN_ORIGINAL: { const CTextCompareDoc* p = GetCompareDocument(); return p && (p->Original().IsOpenDocument() || !p->Original().strPath.IsEmpty()); }
	case ID_COMPARE_OPEN_MODIFIED: { const CTextCompareDoc* p = GetCompareDocument(); return p && (p->Modified().IsOpenDocument() || !p->Modified().strPath.IsEmpty()); }
	case ID_COMPARE_CANCEL: return m_job != nullptr;
	default: return true;
	}
}

bool CTextCompareView::IsCommandChecked(UINT nID) const
{
	const TextDiff::Options& o = m_resultOptions;
	switch (nID)
	{
	case ID_COMPARE_SIDE_BY_SIDE: return m_layout == Layout::SideBySide;
	case ID_COMPARE_UNIFIED: return m_layout == Layout::Unified;
	case ID_COMPARE_SHOW_ALL: return m_collapse == Collapse::All;
	case ID_COMPARE_SHOW_CONTEXT: return m_collapse == Collapse::Context;
	case ID_COMPARE_SHOW_CHANGES: return m_collapse == Collapse::Changes;
	case ID_COMPARE_OVERVIEW: return m_bOverview;
	case ID_COMPARE_IGNORE_LEADING: return o.ignoreLeadingWhitespace;
	case ID_COMPARE_IGNORE_TRAILING: return o.ignoreTrailingWhitespace;
	case ID_COMPARE_IGNORE_WS_CHANGES: return o.ignoreWhitespaceChanges;
	case ID_COMPARE_IGNORE_ALL_WS: return o.ignoreAllWhitespace;
	case ID_COMPARE_IGNORE_BLANK: return o.ignoreBlankLines;
	case ID_COMPARE_IGNORE_CASE: return o.ignoreCase;
	case ID_COMPARE_IGNORE_EOL: return o.ignoreLineEndings;
	case ID_COMPARE_INLINE_WORDS: return m_inlineMode == InlineMode::Words;
	case ID_COMPARE_INLINE_CHARS: return m_inlineMode == InlineMode::Characters;
	case ID_COMPARE_INLINE_NONE: return m_inlineMode == InlineMode::None;
	case ID_COMPARE_OPTIONS: return o.AnyIgnore();
	default: return false;
	}
}

void CTextCompareView::SetOption(UINT nID)
{
	CTextCompareDoc* pDoc = GetCompareDocument();
	if (!pDoc) return;
	TextDiff::Options& o = pDoc->Options();
	switch (nID)
	{
	case ID_COMPARE_IGNORE_LEADING: o.ignoreLeadingWhitespace = !o.ignoreLeadingWhitespace; break;
	case ID_COMPARE_IGNORE_TRAILING: o.ignoreTrailingWhitespace = !o.ignoreTrailingWhitespace; break;
	case ID_COMPARE_IGNORE_WS_CHANGES: o.ignoreWhitespaceChanges = !o.ignoreWhitespaceChanges; break;
	case ID_COMPARE_IGNORE_ALL_WS: o.ignoreAllWhitespace = !o.ignoreAllWhitespace; break;
	case ID_COMPARE_IGNORE_BLANK: o.ignoreBlankLines = !o.ignoreBlankLines; break;
	case ID_COMPARE_IGNORE_CASE: o.ignoreCase = !o.ignoreCase; break;
	case ID_COMPARE_IGNORE_EOL: o.ignoreLineEndings = !o.ignoreLineEndings; break;
	case ID_COMPARE_INLINE_WORDS: m_inlineMode = InlineMode::Words; break;
	case ID_COMPARE_INLINE_CHARS: m_inlineMode = InlineMode::Characters; break;
	case ID_COMPARE_INLINE_NONE: m_inlineMode = InlineMode::None; break;
	default: return;
	}
	m_resultOptions = o;   // shown at once; the result follows
	m_toolbar.Invalidate(FALSE);
	StartJob(false);       // the same snapshots, compared again
}

void CTextCompareView::Execute(UINT nID)
{
	CTextCompareDoc* pDoc = GetCompareDocument();
	if (!IsCommandEnabled(nID)) return;
	switch (nID)
	{
	case ID_COMPARE_REFRESH: m_strSourceNote.Empty(); StartJob(true); break;
	case ID_COMPARE_CANCEL:
		CancelJob();
		m_bCancelled = true;
		SetBanner(2, Loc::T("compare.the_comparison_was_cancelled_refresh_f5", L"The comparison was cancelled. Refresh (F5) compares again."));
		RefreshStatus();
		break;
	case ID_COMPARE_SWAP:
		if (pDoc)
		{
			pDoc->Swap();
			std::swap(m_snapA, m_snapB);
			m_result.reset();   // the panes are rebuilt from the swapped result
			StartJob(false);
			Invalidate(FALSE);
		}
		break;
	case ID_COMPARE_NEXT:
	case ID_COMPARE_PREVIOUS:
	{
		if (!m_result || m_result->changes.empty()) break;
		// relative to the caret
		CEditorCtrl& pane = *Pane(FocusedPane());
		const int caret = static_cast<int>(pane.DoCommand(SCI_LINEFROMPOSITION, pane.DoCommand(SCI_GETCURRENTPOS)));
		const int r = CaretRow();
		const int inChange = r >= 0 && m_rows[r].change != NONE ? static_cast<int>(m_rows[r].change) : -1;
		const int n = static_cast<int>(m_result->changes.size());
		int target = -1;
		if (nID == ID_COMPARE_NEXT)
		{
			for (int c = 0; c < n; ++c) { const int l = DisplayLineOfRow(m_changeFirstRow[c]); if (l > caret && c != inChange) { target = c; break; } }
			if (target < 0 && m_nCurrent < n - 1) target = m_nCurrent + 1;
		}
		else
		{
			const int from = inChange >= 0 ? DisplayLineOfRow(m_changeFirstRow[inChange]) : caret;
			for (int c = n - 1; c >= 0; --c) { const int l = DisplayLineOfRow(m_changeFirstRow[c]); if (l >= 0 && l < from) { target = c; break; } }
		}
		if (target >= 0) GoToChange(target);
		break;
	}
	case ID_COMPARE_FIRST: GoToChange(0); break;
	case ID_COMPARE_LAST: if (m_result) GoToChange(static_cast<int>(m_result->changes.size()) - 1); break;
	case ID_COMPARE_SIDE_BY_SIDE: SetLayout(Layout::SideBySide); break;
	case ID_COMPARE_UNIFIED: SetLayout(Layout::Unified); break;
	case ID_COMPARE_SHOW_ALL: SetCollapse(Collapse::All); break;
	case ID_COMPARE_SHOW_CONTEXT: SetCollapse(Collapse::Context); break;
	case ID_COMPARE_SHOW_CHANGES: SetCollapse(Collapse::Changes); break;
	case ID_COMPARE_EXPAND_SECTION:
	{
		CEditorCtrl& pane = *Pane(FocusedPane());
		ExpandAtLine(FocusedPane(), static_cast<int>(pane.DoCommand(SCI_LINEFROMPOSITION, pane.DoCommand(SCI_GETCURRENTPOS))));
		break;
	}
	case ID_COMPARE_EXPAND_ALL: m_bExpandAll = true; BuildDisplay(); break;
	case ID_COMPARE_COLLAPSE_ALL: m_bExpandAll = false; m_expanded.clear(); BuildDisplay(); break;
	case TB_LINES_MENU: ShowLinesMenu(); break;
	case ID_COMPARE_OPTIONS: ShowOptionsMenu(); break;
	case ID_COMPARE_IGNORE_LEADING:
	case ID_COMPARE_IGNORE_TRAILING:
	case ID_COMPARE_IGNORE_WS_CHANGES:
	case ID_COMPARE_IGNORE_ALL_WS:
	case ID_COMPARE_IGNORE_BLANK:
	case ID_COMPARE_IGNORE_CASE:
	case ID_COMPARE_IGNORE_EOL:
	case ID_COMPARE_INLINE_WORDS:
	case ID_COMPARE_INLINE_CHARS:
	case ID_COMPARE_INLINE_NONE:
		SetOption(nID);
		break;
	case ID_COMPARE_FIND: ShowFindBar(true, false); break;
	case ID_COMPARE_FIND_NEXT:
	case ID_COMPARE_FIND_PREVIOUS:
		if (m_strFind.IsEmpty()) ShowFindBar(true, false);
		else Find(m_strFind, m_bFindCase, m_bFindWord, m_bFindRegex, m_nFindScope, nID == ID_COMPARE_FIND_NEXT ? 1 : -1);
		break;
	case ID_COMPARE_GOTO_LINE: ShowFindBar(true, true); break;
	case ID_COMPARE_COPY: CopyText(SelectedTextForCopy()); break;
	case ID_COMPARE_COPY_LINE:
	{
		CEditorCtrl& pane = *Pane(FocusedPane());
		int side; uint32_t line;
		const int l = static_cast<int>(pane.DoCommand(SCI_LINEFROMPOSITION, pane.DoCommand(SCI_GETCURRENTPOS)));
		if (SourceLineOf(FocusedPane(), l, side, line))
		{
			const Span t = (side == 0 ? m_snapA.text : m_snapB.text)->Line(line);
			CopyText(FromUtf8(t.p, t.n));
		}
		break;
	}
	case ID_COMPARE_SELECT_ALL: Pane(FocusedPane())->DoCommand(SCI_SELECTALL); break;
	case ID_COMPARE_COPY_DIFF: CopyText(CopyDifference(false)); break;
	case ID_COMPARE_COPY_ALL_DIFF: CopyText(CopyDifference(true)); break;
	case ID_COMPARE_COPY_PATH_ORIGINAL: if (pDoc) CopyText(pDoc->Original().strPath); break;
	case ID_COMPARE_COPY_PATH_MODIFIED: if (pDoc) CopyText(pDoc->Modified().strPath); break;
	case ID_COMPARE_SUMMARY: ShowSummary(); break;
	case ID_COMPARE_OPEN_ORIGINAL: OpenSource(0); break;
	case ID_COMPARE_OPEN_MODIFIED: OpenSource(1); break;
	case ID_COMPARE_OVERVIEW: m_bOverview = !m_bOverview; RecalcLayout(); break;
	case ID_COMPARE_SETTINGS:
		if (CMainFrame* pFrame = AppUtils::GetMainFrame()) pFrame->ShowSettingsCenter(L"Text Compare");
		break;
	}
	m_toolbar.Invalidate(FALSE);
}

void CTextCompareView::OnCommandRange(UINT nID) { Execute(nID); }

void CTextCompareView::OnUpdateCommandRange(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(IsCommandEnabled(pCmdUI->m_nID));
	const UINT id = pCmdUI->m_nID;
	if (id == ID_COMPARE_SIDE_BY_SIDE || id == ID_COMPARE_UNIFIED || id == ID_COMPARE_SHOW_ALL || id == ID_COMPARE_SHOW_CONTEXT || id == ID_COMPARE_SHOW_CHANGES
		|| id == ID_COMPARE_INLINE_WORDS || id == ID_COMPARE_INLINE_CHARS || id == ID_COMPARE_INLINE_NONE)
		pCmdUI->SetRadio(IsCommandChecked(id));
	else pCmdUI->SetCheck(IsCommandChecked(id));
}

void CTextCompareView::OnDisableUpdate(CCmdUI* pCmdUI) { pCmdUI->Enable(FALSE); }
void CTextCompareView::OnUpdateEnabled(CCmdUI* pCmdUI) { pCmdUI->Enable(m_result != nullptr); }
void CTextCompareView::OnEditCopy() { Execute(ID_COMPARE_COPY); }
void CTextCompareView::OnEditSelectAll() { Execute(ID_COMPARE_SELECT_ALL); }
void CTextCompareView::OnQuickSearch() { Execute(ID_COMPARE_FIND); }

BOOL CTextCompareView::OnViewZoom(UINT nID)
{
	for (CEditorCtrl* p : { &m_left, &m_right, &m_unified })
	{
		if (nID == ID_VIEW_ZOOM_IN) p->DoCommand(SCI_ZOOMIN);
		else if (nID == ID_VIEW_ZOOM_OUT) p->DoCommand(SCI_ZOOMOUT);
		else p->DoCommand(SCI_SETZOOM, 0);
	}
	return TRUE;
}

void CTextCompareView::ShowOptionsMenu()
{
	CMenu menu;
	menu.CreatePopupMenu();
	auto add = [&](UINT id, LPCTSTR text) { menu.AppendMenu(MF_STRING | (IsCommandChecked(id) ? MF_CHECKED : 0), id, text); };
	add(ID_COMPARE_IGNORE_LEADING, Loc::T("compare.ignore_leading_whitespace", L"Ignore &Leading Whitespace"));
	add(ID_COMPARE_IGNORE_TRAILING, Loc::T("compare.ignore_trailing_whitespace", L"Ignore &Trailing Whitespace"));
	add(ID_COMPARE_IGNORE_WS_CHANGES, Loc::T("compare.ignore_whitespace_changes", L"Ignore &Whitespace Changes"));
	add(ID_COMPARE_IGNORE_ALL_WS, Loc::T("compare.ignore_all_whitespace", L"Ignore &All Whitespace"));
	add(ID_COMPARE_IGNORE_BLANK, Loc::T("compare.ignore_blank_lines", L"Ignore &Blank Lines"));
	add(ID_COMPARE_IGNORE_CASE, Loc::T("compare.ignore_case", L"Ignore &Case"));
	add(ID_COMPARE_IGNORE_EOL, Loc::T("compare.ignore_line_endings", L"Ignore Line &Endings"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (m_inlineMode == InlineMode::Words ? MF_CHECKED : 0), ID_COMPARE_INLINE_WORDS, Loc::T("compare.highlight_changed_words", L"Highlight Changed W&ords"));
	menu.AppendMenu(MF_STRING | (m_inlineMode == InlineMode::Characters ? MF_CHECKED : 0), ID_COMPARE_INLINE_CHARS, Loc::T("compare.highlight_changed_characters", L"Highlight Changed C&haracters"));
	menu.AppendMenu(MF_STRING | (m_inlineMode == InlineMode::None ? MF_CHECKED : 0), ID_COMPARE_INLINE_NONE, Loc::T("compare.whole_lines_only", L"&Whole Lines Only"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ID_COMPARE_SETTINGS, Loc::T("compare.text_compare_settings", L"Text Compare &Settings..."));
	CRect rc = m_toolbar.ItemRect(ID_COMPARE_OPTIONS);
	m_toolbar.ClientToScreen(&rc);
	const UINT cmd = menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY, rc.left, rc.bottom, this);
	if (cmd) Execute(cmd);
}

void CTextCompareView::ShowLinesMenu()
{
	CMenu menu;
	menu.CreatePopupMenu();
	auto radio = [&](UINT id, LPCTSTR text) { menu.AppendMenu(MF_STRING | (IsCommandChecked(id) ? MF_CHECKED : 0), id, text); };
	radio(ID_COMPARE_SHOW_ALL, Loc::T("compare.show_all_lines", L"Show &All Lines"));
	CString context;
	context = Loc::F("compare.show_changes_with_context_lines", L"Show Changes with &Context ({1} lines)", m_nContext);
	radio(ID_COMPARE_SHOW_CONTEXT, context);
	radio(ID_COMPARE_SHOW_CHANGES, Loc::T("compare.show_changes_only", L"Show Changes &Only"));
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING | (IsCommandEnabled(ID_COMPARE_EXPAND_ALL) ? 0 : MF_GRAYED), ID_COMPARE_EXPAND_ALL, Loc::T("compare.expand_all_sections", L"E&xpand All Sections"));
	menu.AppendMenu(MF_STRING | (IsCommandEnabled(ID_COMPARE_COLLAPSE_ALL) ? 0 : MF_GRAYED), ID_COMPARE_COLLAPSE_ALL, Loc::T("compare.collapse_all_sections", L"Co&llapse All Sections"));
	CRect rc = m_toolbar.ItemRect(TB_LINES_MENU);
	m_toolbar.ClientToScreen(&rc);
	const UINT cmd = menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY, rc.left, rc.bottom, this);
	if (cmd) Execute(cmd);
}

void CTextCompareView::OnContextMenu(CWnd* pWnd, CPoint pt)
{
	(void)pWnd;
	ShowContextMenu(pt);
}

void CTextCompareView::ShowContextMenu(CPoint pt)
{
	if (pt.x == -1 && pt.y == -1)
	{
		CEditorCtrl& pane = *Pane(FocusedPane());
		const Sci_Position pos = pane.DoCommand(SCI_GETCURRENTPOS);
		pt = CPoint(static_cast<int>(pane.DoCommand(SCI_POINTXFROMPOSITION, 0, pos)), static_cast<int>(pane.DoCommand(SCI_POINTYFROMPOSITION, 0, pos)));
		pane.ClientToScreen(&pt);
	}
	CMenu menu;
	menu.CreatePopupMenu();
	auto item = [&](UINT id, LPCTSTR text) { menu.AppendMenu(MF_STRING | (IsCommandEnabled(id) ? 0 : MF_GRAYED) | (IsCommandChecked(id) ? MF_CHECKED : 0), id, text); };
	item(ID_COMPARE_COPY, Loc::T("compare.copy", L"&Copy\tCtrl+C"));
	item(ID_COMPARE_COPY_LINE, Loc::T("compare.copy_line", L"Copy &Line"));
	item(ID_COMPARE_SELECT_ALL, Loc::T("compare.select_all", L"Select &All\tCtrl+A"));
	item(ID_COMPARE_COPY_DIFF, Loc::T("compare.copy_difference_as_unified_diff", L"Copy &Difference as Unified Diff"));
	item(ID_COMPARE_COPY_ALL_DIFF, Loc::T("compare.copy_all_differences_as_unified_diff", L"Copy All Differences as &Unified Diff"));
	menu.AppendMenu(MF_SEPARATOR);
	item(ID_COMPARE_NEXT, Loc::T("compare.next_difference", L"&Next Difference\tF7"));
	item(ID_COMPARE_PREVIOUS, Loc::T("compare.previous_difference", L"&Previous Difference\tShift+F7"));
	if (IsCommandEnabled(ID_COMPARE_EXPAND_SECTION)) item(ID_COMPARE_EXPAND_SECTION, Loc::T("compare.expand_section", L"&Expand Section\tEnter"));
	item(ID_COMPARE_EXPAND_ALL, Loc::T("compare.expand_all_sections", L"E&xpand All Sections"));
	item(ID_COMPARE_COLLAPSE_ALL, Loc::T("compare.collapse_all_sections_2", L"C&ollapse All Sections"));
	menu.AppendMenu(MF_SEPARATOR);
	item(ID_COMPARE_OPEN_ORIGINAL, Loc::T("compare.open_original_at_this_line", L"Open &Original at This Line"));
	item(ID_COMPARE_OPEN_MODIFIED, Loc::T("compare.open_modified_at_this_line", L"Open &Modified at This Line"));
	item(ID_COMPARE_COPY_PATH_ORIGINAL, Loc::T("compare.copy_original_path", L"Copy Original Pat&h"));
	item(ID_COMPARE_COPY_PATH_MODIFIED, Loc::T("compare.copy_modified_path", L"Copy Modified Pa&th"));
	menu.AppendMenu(MF_SEPARATOR);
	item(ID_COMPARE_FIND, Loc::T("compare.find_2", L"&Find...\tCtrl+F"));
	item(ID_COMPARE_GOTO_LINE, Loc::T("compare.go_to_line_2", L"&Go to Line...\tCtrl+G"));
	item(ID_COMPARE_REFRESH, Loc::T("compare.refresh", L"&Refresh\tF5"));
	item(ID_COMPARE_SUMMARY, Loc::T("compare.summary", L"S&ummary..."));
	const UINT cmd = menu.TrackPopupMenu(TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, this);
	if (cmd) Execute(cmd);
}

void CTextCompareView::OnLButtonUp(UINT nFlags, CPoint pt)
{
	CViewBase::OnLButtonUp(nFlags, pt);
}

void CTextCompareView::OpenSource(int nSide)
{
	CTextCompareDoc* pDoc = GetCompareDocument();
	if (!pDoc) return;
	const TextCompare::Source& src = nSide == 0 ? pDoc->Original() : pDoc->Modified();
	// the line at the caret, on that side
	uint32_t target = NONE;
	const int r = CaretRow();
	if (r >= 0)
	{
		const Row& row = m_rows[r];
		target = nSide == 0 ? row.a : row.b;
		if (target == NONE) target = nSide == 0 ? row.posA : row.posB;
	}
	CDocument* pOpen = nullptr;
	if (src.IsOpenDocument() && TextCompare::IsAliveEditorDocument(src.pDoc)) { pOpen = src.pDoc; AppUtils::SetActiveDocument(pOpen); }
	else if (!src.strPath.IsEmpty()) pOpen = AppUtils::CreateDocumentFromFile(src.strPath);
	CEditorDoc* pEditorDoc = dynamic_cast<CEditorDoc*>(pOpen);
	if (pEditorDoc && target != NONE)
	{
		CEditorView* pView = pEditorDoc->GetEditorView();
		CEditorCtrl* pEditor = pView ? pView->GetEditorCtrl() : nullptr;
		if (pEditor && pEditor->GetSafeHwnd()) pEditor->DoCommand(SCI_GOTOLINE, target);
	}
}

void CTextCompareView::ShowSummary()
{
	if (!m_result) return;
	const CTextCompareDoc* pDoc = GetCompareDocument();
	const Stats& st = m_result->stats;
	const TextDiff::Options& o = m_resultOptions;
	CString details, line;
	auto side = [&](LPCTSTR label, const TextCompare::Source& src, const TextCompare::Snapshot& snap)
	{
		CString s;
		s = Loc::F("compare.lines", L"{1}: {2}\n    {3}, {4}, {5} lines\n", label, src.strPath.IsEmpty() ? (LPCTSTR)src.DisplayName() : (LPCTSTR)src.strPath, snap.strEncoding.IsEmpty() ? _T("UTF-8") : (LPCTSTR)snap.strEncoding, (LPCTSTR)EolName(*snap.text), snap.text->LineCount());
		return s;
	};
	if (pDoc) details += side(Loc::T("common.original", L"Original"), pDoc->Original(), m_snapA) + side(Loc::T("compare.modified_side", L"Modified"), pDoc->Modified(), m_snapB) + _T("\n");
	line = Loc::F("compare.differences_deleted_lines_inserted_lines", L"Differences: {1}\nDeleted lines: {2}\nInserted lines: {3}\nModified lines shown side by side: {4} pairs\nUnchanged lines: {5}\n", st.changes, st.deleted, st.inserted, st.modifiedPairs, st.unchanged);
	details += line;
	if (o.ignoreBlankLines) { line = Loc::F("compare.blank_lines_not_compared_original_modified", L"Blank lines not compared: {1} original, {2} modified\n", st.ignoredA, st.ignoredB); details += line; }
	details += Loc::T("compare.a_modified_line_counts_as_one_deleted_and_one", L"\nA modified line counts as one deleted and one inserted line (as git counts them); each modified pair is also counted once.\n\n");
	CString options;
	auto opt = [&](bool b, LPCTSTR s) { if (b) options += options.IsEmpty() ? CString(s) : CString(_T(", ")) + s; };
	opt(o.ignoreLeadingWhitespace, Loc::T("compare.leading_whitespace", L"leading whitespace"));
	opt(o.ignoreTrailingWhitespace, Loc::T("compare.trailing_whitespace", L"trailing whitespace"));
	opt(o.ignoreWhitespaceChanges, Loc::T("compare.whitespace_changes", L"whitespace changes"));
	opt(o.ignoreAllWhitespace, Loc::T("compare.all_whitespace", L"all whitespace"));
	opt(o.ignoreBlankLines, Loc::T("compare.blank_lines", L"blank lines"));
	opt(o.ignoreCase, _T("case"));
	opt(o.ignoreLineEndings, Loc::T("compare.line_endings", L"line endings"));
	details += options.IsEmpty() ? CString(Loc::T("compare.options_exact_comparison", L"Options: exact comparison\n")) : Loc::F("compare.ignored", L"Ignored: {1}\n", options);
	if (st.simplifiedRegions) { line = Loc::F("compare.regions_shown_as_replaced_too_different_to", L"Regions shown as replaced (too different to align): {1} ({2} lines)\n", st.simplifiedRegions, st.simplifiedLines); details += line; }
	if (st.inlineLimited) details += Loc::T("compare.some_modified_lines_are_too_long_or_too", L"Some modified lines are too long or too different for word highlighting.\n");
	line = Loc::F("compare.time_reading_ms_comparing_ms_display_ms", L"Time: reading {1} ms, comparing {2} ms, display {3} ms", Loc::Decimal(m_dLoadMs, 0), Loc::Decimal(m_dCompareMs, 0), Loc::Decimal(m_dDisplayMs, 0));
	details += line;
	CString title;
	if (st.identicalText) title = Loc::T("compare.the_texts_are_identical_2", L"The texts are identical");
	else if (m_result->changes.empty()) title = Loc::T("compare.the_texts_are_equivalent_under_the_current", L"The texts are equivalent under the current options");
	else if (st.onlyLineEndings) title = Loc::T("compare.only_line_endings_differ", L"Only line endings differ");
	else title = Loc::F("compare.difference_count", L"{1} {1|difference|differences}", st.changes);
	Msg::Show("Compare.Summary", { { L"title", std::wstring(title.GetString()) }, { L"details", std::wstring(details.GetString()) } });
}

// ------------------------------------------------------------------------------------------- status, keys

CString CTextCompareView::StatusText() const
{
	if (m_job) return Loc::T("compare.comparing", L"Comparing\x2026");
	if (!m_result) return CString();
	const Stats& st = m_result->stats;
	CString s;
	const size_t n = m_result->changes.size();
	if (n == 0) s = st.identicalText ? Loc::T("compare.identical", L"Identical") : Loc::T("compare.no_differences_options", L"No differences (options)");
	else if (m_nCurrent >= 0) s = Loc::F("compare.difference_of", L"Difference {1} of {2}", m_nCurrent + 1, n);
	else s = Loc::F("compare.difference_count", L"{1} {1|difference|differences}", n);
	if (n)
	{
		CString counts;
		counts.Format(_T("   \x2212%Iu  +%Iu"), st.deleted, st.inserted);
		s += counts;
	}
	if (m_bOutdated) s = Loc::F("compare.outdated", L"Outdated   \x00B7   {1}", s);
	return s;
}

void CTextCompareView::RefreshStatus()
{
	m_toolbar.SetStatus(StatusText());
	if (m_job == nullptr && m_bOutdated)
	{
		// keep the outdated warning visible
	}
}

void CTextCompareView::OnTimer(UINT_PTR nIDEvent)
{
	if (nIDEvent == TIMER_CHECK) CheckSourcesChanged();
	else if (nIDEvent == TIMER_AUTO_REFRESH) { KillTimer(TIMER_AUTO_REFRESH); if (!m_job) StartJob(true); }
	else if (nIDEvent == TIMER_BUSY)
	{
		KillTimer(TIMER_BUSY);
		if (m_job) SetBanner(1, Loc::T("compare.comparing_esc_cancels", L"Comparing\x2026   Esc cancels."));
	}
	CViewBase::OnTimer(nIDEvent);
}

void CTextCompareView::CheckSourcesChanged()
{
	CTextCompareDoc* pDoc = GetCompareDocument();
	if (!pDoc || !m_result || m_job) return;
	CString note;
	bool bChanged = false;
	for (int side = 0; side < 2; ++side)
	{
		const TextCompare::Source& src = side == 0 ? pDoc->Original() : pDoc->Modified();
		const TextCompare::Snapshot& snap = side == 0 ? m_snapA : m_snapB;
		LPCTSTR name = side == 0 ? _T("original") : _T("modified");
		if (src.kind == TextCompare::Source::Kind::Document)
		{
			if (src.pDoc && TextCompare::IsAliveEditorDocument(src.pDoc) && TextCompare::DocumentVersion(src.pDoc) != snap.nDocVersion) bChanged = true;
			continue;
		}
		if (!snap.bFileStamp || src.strPath.IsEmpty()) continue;
		WIN32_FILE_ATTRIBUTE_DATA data = {};
		if (!::GetFileAttributesEx(src.strPath, GetFileExInfoStandard, &data))
		{
			note = Loc::F("compare.the_file_no_longer_exists_deleted_renamed_or", L"The {1} file no longer exists (deleted, renamed or moved). The comparison shows the text it had.", name);
			continue;
		}
		const ULONGLONG size = (static_cast<ULONGLONG>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
		if (size != snap.nFileSize || ::CompareFileTime(&data.ftLastWriteTime, &snap.ftWrite) != 0) bChanged = true;
	}
	if (bChanged && !m_bOutdated)
	{
		m_bOutdated = true;
		if (AppSettingMgr.m_bCompareAutoRefresh) SetTimer(TIMER_AUTO_REFRESH, 700, nullptr);
	}
	if (!note.IsEmpty()) SetBanner(2, note);
	else if (m_bOutdated && !AppSettingMgr.m_bCompareAutoRefresh) SetBanner(2, Loc::T("compare.a_source_changed_after_this_comparison_was", L"A source changed after this comparison was made. Refresh (F5) compares again."));
	RefreshStatus();
}

void CTextCompareView::OnSourceModified(CEditorDoc* pDoc)
{
	CTextCompareDoc* pCompare = GetCompareDocument();
	if (!pCompare || !pCompare->UsesDocument(pDoc) || !m_result) return;
	if (!m_bOutdated) CheckSourcesChanged();
}

void CTextCompareView::OnSourceClosing(CEditorDoc* pDoc)
{
	CTextCompareDoc* pCompare = GetCompareDocument();
	if (!pCompare || !pCompare->UsesDocument(pDoc)) return;
	for (TextCompare::Source* src : { &pCompare->Original(), &pCompare->Modified() })
	{
		if (src->pDoc != pDoc) continue;
		src->pDoc = nullptr;
		if (!src->strPath.IsEmpty() && !src->bSavedVersion)
		{
			// the file stays: Refresh reads it
			src->kind = TextCompare::Source::Kind::File;
			src->strLabel.Empty();
			m_strSourceNote = Loc::T("compare.a_document_of_this_comparison_was_closed_the", L"A document of this comparison was closed: the comparison shows its last text, and Refresh reads its saved file.");
		}
		else m_strSourceNote = Loc::T("compare.a_document_of_this_comparison_was_closed_the_2", L"A document of this comparison was closed: the comparison keeps its last text.");
	}
	pCompare->UpdateTitle();
	SetBanner(2, m_strSourceNote);
	Invalidate(FALSE);
}

void CTextCompareView::OnSourcePathChanged(CEditorDoc* pDoc)
{
	CTextCompareDoc* pCompare = GetCompareDocument();
	if (!pCompare || !pCompare->UsesDocument(pDoc)) return;
	for (TextCompare::Source* src : { &pCompare->Original(), &pCompare->Modified() })
	{
		if (src->pDoc != pDoc) continue;
		src->strPath = pDoc->GetPathName();
		src->strTitle = pDoc->GetTitle();
	}
	pCompare->UpdateTitle();
	Invalidate(FALSE);
}

void CTextCompareView::OnSettingsChanged()
{
	if (!m_left.GetSafeHwnd()) return;
	const bool bOverview = AppSettingMgr.m_bCompareOverview != FALSE;
	m_bOverview = bOverview;
	const int context = (std::max)(0, (std::min)(99, AppSettingMgr.m_nCompareContextLines));
	const bool bContext = context != m_nContext;
	m_nContext = context;
	if (m_result)
	{
		SetupPaneStyles(m_left, 0);
		SetupPaneStyles(m_right, 1);
		SetupPaneStyles(m_unified, 2);
		BuildDisplay();
	}
	else ApplyThemeColors();
	(void)bContext;
	RecalcLayout();
	m_toolbar.Relayout();
}

int CTextCompareView::TestHashCheck()
{
	// every source row of every pane holds exactly the bytes of its source line
	if (!m_result) return 0;
	const int panes[2][2] = { { 0, 1 }, { 2, 2 } };
	const int count = m_layout == Layout::Unified ? 1 : 2;
	for (int i = 0; i < count; ++i)
	{
		const int nSide = m_layout == Layout::Unified ? 2 : panes[0][i];
		CEditorCtrl& pane = *Pane(nSide);
		if (static_cast<size_t>(pane.DoCommand(SCI_GETLINECOUNT)) != (std::max)(m_display.size(), static_cast<size_t>(1))) return 0;
		std::string buffer;
		for (size_t l = 0; l < m_display.size(); ++l)
		{
			const Sci_Position start = pane.DoCommand(SCI_POSITIONFROMLINE, l), end = pane.DoCommand(SCI_GETLINEENDPOSITION, l);
			buffer.resize(static_cast<size_t>(end - start) + 1);
			Sci_TextRange tr;
			tr.chrg.cpMin = static_cast<Sci_PositionCR>(start);
			tr.chrg.cpMax = static_cast<Sci_PositionCR>(end);
			tr.lpstrText = &buffer[0];
			pane.DoCommand(SCI_GETTEXTRANGE, 0, reinterpret_cast<LPARAM>(&tr));
			buffer.resize(static_cast<size_t>(end - start));
			int side; uint32_t line;
			if (SourceLineOf(nSide, static_cast<int>(l), side, line))
			{
				const Span s = (side == 0 ? m_snapA.text : m_snapB.text)->Line(line);
				if (buffer.size() != s.n || memcmp(buffer.data(), s.p, s.n) != 0) return 0;
			}
			else if (m_display[l].kind == ROW_SOURCE && !buffer.empty()) return 0;   // placeholders are empty
		}
	}
	(void)panes;
	return 1;
}

CString CTextCompareView::DescribeState()
{
	CString s, line;
	const CTextCompareDoc* pDoc = GetCompareDocument();
	auto add = [&](LPCTSTR key, const CString& value) { s += key; s += _T("="); s += value; s += _T("\n"); };
	auto num = [](size_t n) { CString v; v.Format(_T("%Iu"), n); return v; };
	add(_T("busy"), m_job ? _T("1") : _T("0"));
	add(_T("error"), m_strError);
	add(_T("title"), pDoc ? pDoc->GetTitle() : CString());
	add(_T("layout"), m_layout == Layout::Unified ? _T("unified") : _T("side"));
	add(_T("collapse"), m_collapse == Collapse::All ? _T("all") : (m_collapse == Collapse::Changes ? _T("changes") : _T("context")));
	add(_T("outdated"), m_bOutdated ? _T("1") : _T("0"));
	add(_T("banner"), m_strBanner);
	add(_T("status"), StatusText());
	if (m_result)
	{
		const Stats& st = m_result->stats;
		add(_T("changes"), num(m_result->changes.size()));
		add(_T("deleted"), num(st.deleted));
		add(_T("inserted"), num(st.inserted));
		add(_T("modifiedPairs"), num(st.modifiedPairs));
		add(_T("unchanged"), num(st.unchanged));
		add(_T("identical"), st.identicalText ? _T("1") : _T("0"));
		add(_T("onlyLineEndings"), st.onlyLineEndings ? _T("1") : _T("0"));
		add(_T("current"), num(static_cast<size_t>(m_nCurrent + 1)));
		add(_T("rows"), num(m_rows.size()));
		add(_T("displayLines"), num(m_display.size()));
		add(_T("gaps"), num(m_gaps.size()));
		add(_T("hunks"), num(m_hunks.size()));
		add(_T("matches"), num(m_matches.size()));
		add(_T("match"), num(static_cast<size_t>(m_nMatch + 1)));
		add(_T("hashCheck"), TestHashCheck() ? _T("1") : _T("0"));
		add(_T("readOnly"), (m_left.DoCommand(SCI_GETREADONLY) && m_right.DoCommand(SCI_GETREADONLY) && m_unified.DoCommand(SCI_GETREADONLY)) ? _T("1") : _T("0"));
		add(_T("undo"), (m_left.DoCommand(SCI_CANUNDO) || m_right.DoCommand(SCI_CANUNDO) || m_unified.DoCommand(SCI_CANUNDO)) ? _T("1") : _T("0"));
		add(_T("lexerA"), m_srcA.GetLexerName());
		add(_T("lexerB"), m_srcB.GetLexerName());
		CEditorCtrl& pane = *Pane(FocusedPane());
		add(_T("focusPane"), num(static_cast<size_t>(FocusedPane())));
		add(_T("caretLine"), num(static_cast<size_t>(pane.DoCommand(SCI_LINEFROMPOSITION, pane.DoCommand(SCI_GETCURRENTPOS)))));
		add(_T("firstVisible"), num(static_cast<size_t>(pane.DoCommand(SCI_GETFIRSTVISIBLELINE))));
		add(_T("firstVisibleRight"), num(static_cast<size_t>(m_right.DoCommand(SCI_GETFIRSTVISIBLELINE))));
		add(_T("encodingA"), m_snapA.strEncoding);
		add(_T("encodingB"), m_snapB.strEncoding);
		add(_T("timeCompare"), num(static_cast<size_t>(m_dCompareMs)));
		add(_T("timeLoad"), num(static_cast<size_t>(m_dLoadMs)));
		add(_T("timeDisplay"), num(static_cast<size_t>(m_dDisplayMs)));
		add(_T("timeBuild"), num(static_cast<size_t>(m_dBuildMs)));
		add(_T("styleSample"), num(static_cast<size_t>(Pane(m_layout == Layout::Unified ? 2 : 1)->DoCommand(SCI_GETSTYLEAT, 0))));
		add(_T("modified"), pDoc && const_cast<CTextCompareDoc*>(pDoc)->IsModified() ? _T("1") : _T("0"));
	}
	return s;
}

BOOL CTextCompareView::PreTranslateMessage(MSG* pMsg)
{
	// typed text and IME input in a pane: the comparison is read-only, say so
	if (pMsg->message == WM_CHAR || pMsg->message == WM_IME_STARTCOMPOSITION)
	{
		const HWND h = pMsg->hwnd;
		if (h == m_left.GetSafeHwnd() || h == m_right.GetSafeHwnd() || h == m_unified.GetSafeHwnd())
		{
			const UINT ch = static_cast<UINT>(pMsg->wParam);
			if (pMsg->message == WM_IME_STARTCOMPOSITION || (ch >= 0x20 && ch != 0x7F))
			{
				ReportEditAttempt(h);
				return TRUE;
			}
			if (ch == VK_BACK || ch == VK_TAB || ch == 0x7F) return TRUE;   // reported at WM_KEYDOWN
		}
	}
	if (pMsg->message == WM_KEYDOWN || pMsg->message == WM_SYSKEYDOWN)
	{
		const HWND hFocus = ::GetFocus();
		const bool bInPane = hFocus == m_left.GetSafeHwnd() || hFocus == m_right.GetSafeHwnd() || hFocus == m_unified.GetSafeHwnd();
		const bool bInView = bInPane || hFocus == m_hWnd || ::IsChild(m_findBar.GetSafeHwnd(), hFocus);
		if (bInView)
		{
			const bool bCtrl = ::GetKeyState(VK_CONTROL) < 0, bShift = ::GetKeyState(VK_SHIFT) < 0, bAlt = ::GetKeyState(VK_MENU) < 0;
			const UINT vk = static_cast<UINT>(pMsg->wParam);
			UINT cmd = 0;
			if (vk == VK_F7 && !bCtrl && !bAlt) cmd = bShift ? ID_COMPARE_PREVIOUS : ID_COMPARE_NEXT;
			else if (vk == VK_F5 && bAlt && !bCtrl) cmd = bShift ? ID_COMPARE_PREVIOUS : ID_COMPARE_NEXT;
			else if ((vk == VK_DOWN || vk == VK_UP) && bAlt && !bCtrl && !bShift) cmd = vk == VK_DOWN ? ID_COMPARE_NEXT : ID_COMPARE_PREVIOUS;
			else if (vk == VK_F5 && !bCtrl && !bAlt && !bShift) cmd = ID_COMPARE_REFRESH;
			else if (vk == 'F' && bCtrl && !bAlt && !bShift) cmd = ID_COMPARE_FIND;
			else if (vk == 'G' && bCtrl && !bAlt && !bShift) cmd = ID_COMPARE_GOTO_LINE;
			else if (vk == VK_F3 && !bCtrl && !bAlt) cmd = bShift ? ID_COMPARE_FIND_PREVIOUS : ID_COMPARE_FIND_NEXT;
			else if (bInPane && ((vk == 'C' && bCtrl && !bAlt && !bShift) || (vk == VK_INSERT && bCtrl && !bShift))) cmd = ID_COMPARE_COPY;
			else if (bInPane && vk == 'A' && bCtrl && !bAlt && !bShift) cmd = ID_COMPARE_SELECT_ALL;
			else if (bInPane && vk == VK_RETURN && !bCtrl && !bAlt && IsCommandEnabled(ID_COMPARE_EXPAND_SECTION)) cmd = ID_COMPARE_EXPAND_SECTION;
			else if (vk == VK_ESCAPE && !bCtrl && !bAlt)
			{
				if (m_job) cmd = ID_COMPARE_CANCEL;
				else if (m_bFindBar) { ShowFindBar(false); return TRUE; }
			}
			if (cmd)
			{
				if (IsCommandEnabled(cmd)) Execute(cmd);
				return TRUE;
			}
			// the panes are read-only: keys that would change text are not passed on, and the user is told why
			const bool bEdit = bInPane && !bAlt && (((vk == 'V' || vk == 'X' || vk == 'Z' || vk == 'Y') && bCtrl && !bShift)
				|| (vk == 'Z' && bCtrl && bShift) || (vk == VK_INSERT && bShift && !bCtrl) || vk == VK_DELETE || vk == VK_BACK
				|| (vk == VK_TAB && !bCtrl) || (vk == VK_RETURN && !bCtrl));
			if (bEdit)
			{
				ReportEditAttempt(hFocus);
				return TRUE;
			}
		}
	}
	return CViewBase::PreTranslateMessage(pMsg);
}

void CTextCompareView::ReportEditAttempt(HWND hPane)
{
	// shown after the key is handled (not inside PreTranslateMessage); held keys add no further messages
	if (m_bReadOnlyPrompt) return;
	m_bReadOnlyPrompt = true;
	const int nPane = hPane == m_right.GetSafeHwnd() ? 1 : (hPane == m_unified.GetSafeHwnd() ? 2 : 0);
	PostMessage(TextCompare::WM_COMPARE_READONLY, static_cast<WPARAM>(nPane));
}

LRESULT CTextCompareView::OnReadOnlyAttempt(WPARAM wParam, LPARAM)
{
	CTextCompareDoc* pDoc = GetCompareDocument();
	if (!pDoc) { m_bReadOnlyPrompt = false; return 0; }
	// the side to edit: the pane's side; in the unified view the side of the line at the caret
	int nSide = static_cast<int>(wParam) == 1 ? 1 : 0;
	if (static_cast<int>(wParam) == 2)
	{
		nSide = 1;
		const int r = CaretRow();
		if (r >= 0 && m_rows[r].b == NONE && m_rows[r].a != NONE) nSide = 0;
	}
	const TextCompare::Source& src = nSide == 0 ? pDoc->Original() : pDoc->Modified();
	const int answer = Msg::Show("Compare.ReadOnly", { { L"name", src.DisplayName() } });
	// keys typed while the message was up are not edits of the comparison either
	MSG msg;
	for (CEditorCtrl* p : { &m_left, &m_right, &m_unified })
		if (p->GetSafeHwnd()) while (::PeekMessage(&msg, p->GetSafeHwnd(), WM_KEYFIRST, WM_KEYLAST, PM_REMOVE)) {}
	m_bReadOnlyPrompt = false;
	if (answer == IDYES) OpenSource(nSide);
	return 0;
}

// --------------------------------------------------------------------------------------- status indicators

void CTextCompareView::OnUpdateIndicatorEncoding(CCmdUI* pCmdUI)
{
	CString a = m_snapA.strEncoding.IsEmpty() ? CString(_T("UTF-8")) : m_snapA.strEncoding;
	CString b = m_snapB.strEncoding.IsEmpty() ? CString(_T("UTF-8")) : m_snapB.strEncoding;
	pCmdUI->Enable(TRUE);
	pCmdUI->SetText(!m_result ? CString() : (a == b ? a : a + _T(" \x2194 ") + b));
}

void CTextCompareView::OnUpdateIndicatorEol(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(TRUE);
	if (!m_result || !m_snapA.text || !m_snapB.text) { pCmdUI->SetText(_T("")); return; }
	const CString a = EolName(*m_snapA.text), b = EolName(*m_snapB.text);
	pCmdUI->SetText(a == b ? a : a + _T(" \x2194 ") + b);
}

void CTextCompareView::OnUpdateIndicatorLanguage(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(TRUE);
	if (!m_result) { pCmdUI->SetText(_T("")); return; }
	const CString a = m_srcA.GetLexerName(), b = m_srcB.GetLexerName();
	pCmdUI->SetText(a.CompareNoCase(b) == 0 ? a : a + _T(" \x2194 ") + b);
}

void CTextCompareView::OnUpdateIndicatorCaret(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(TRUE);
	if (!m_result) { pCmdUI->SetText(_T("")); return; }
	const int nPane = FocusedPane();
	CEditorCtrl& pane = *Pane(nPane);
	const Sci_Position pos = pane.DoCommand(SCI_GETCURRENTPOS);
	const int l = static_cast<int>(pane.DoCommand(SCI_LINEFROMPOSITION, pos));
	int side; uint32_t line;
	CString s;
	if (SourceLineOf(nPane, l, side, line))
		s = Loc::F("compare.ln_col", L"{1}  Ln {2}, Col {3}", side == 0 ? Loc::T("common.original", L"Original") : Loc::T("compare.modified_side", L"Modified"), line + 1, pane.DoCommand(SCI_GETCOLUMN, pos) + 1);
	else s = nPane == 0 ? Loc::T("common.original", L"Original") : (nPane == 1 ? Loc::T("compare.modified_side", L"Modified") : Loc::T("compare.unified", L"Unified"));
	pCmdUI->SetText(s);
}

void CTextCompareView::OnUpdateIndicatorMode(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(TRUE);
	pCmdUI->SetText(Loc::T("compare.compare_read_only", L"Compare  |  Read Only"));
}

void CTextCompareView::OnUpdateIndicatorEmpty(CCmdUI* pCmdUI)
{
	pCmdUI->Enable(TRUE);
	pCmdUI->SetText(_T(""));
}
